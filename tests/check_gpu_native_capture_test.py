"""Exercise the capture-only path without launching a game or changing artifacts."""
import pathlib
import struct
import subprocess
import tempfile
import unittest

SCRIPT = pathlib.Path(__file__).with_name("check_gpu_native.cmake")


class NativeCaptureTest(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.pref = pathlib.Path(self.temp.name)
        for backend in ("cpu", "native"):
            (self.pref / backend).mkdir()
        for frame in (60, 120):
            self.capture(frame, 16, 10)
        self.report()
        (self.pref / "native/stderr.log").write_text("")

    def capture(self, frame, w, h):
        name = f"frame_{frame}"
        (self.pref / "cpu" / (name + ".idx")).write_bytes(b"x")
        (self.pref / "native" / (name + ".idx")).write_bytes(bytes(w*h))
        stride = (w*3+3)//4*4
        size = stride*h
        header = struct.pack("<2sIHHI", b"BM", 54+size, 0, 0, 54)
        header += struct.pack("<IiiHHIIiiII", 40, w, h, 1, 24, 0, size, 0, 0, 0, 0)
        (self.pref / "native" / (name + ".bmp")).write_bytes(header+bytes(size))

    def report(self, legacy=0, readback=2, pixels=320):
        (self.pref / "native/stdout.log").write_text(
            "video: OpenGL test\nexperimental native indexed GPU scene active\n"
            f"GPU frame transfers: legacy={legacy} seed=0 readback={readback} uploaded=0 readpixels={pixels}\n")

    def check(self, expected=None):
        result = subprocess.run(
            ["cmake", "-DCAPTURE_ONLY=ON", f"-DPREF={self.pref}",
             "-DDRAWABLE_W=20", "-DDRAWABLE_H=10", "-P", str(SCRIPT)],
            capture_output=True, text=True, timeout=15)
        log = result.stdout + result.stderr
        if expected is None:
            self.assertEqual(result.returncode, 0, log)
            self.assertIn("2 captures, 320 pixels", log)
        else:
            self.assertNotEqual(result.returncode, 0, log)
            self.assertIn(expected, log)

    def test_valid(self):
        self.check()

    def test_sdl_argb8888_bitfields(self):
        # SDL's ARGB8888 SaveBMP output uses a 108-byte V4 DIB and BI_BITFIELDS.
        w, h = 16, 10
        size = w*h*4
        header = struct.pack("<2sIHHI", b"BM", 122+size, 0, 0, 122)
        header += struct.pack("<IiiHHIIiiII", 108, w, h, 1, 32, 3, size, 0, 0, 0, 0)
        header += struct.pack("<IIII", 0xff0000, 0xff00, 0xff, 0xff000000)
        header += bytes(52)
        self.assertEqual(len(header), 122)
        (self.pref / "native/frame_60.bmp").write_bytes(header+bytes(size))
        self.check()

    def test_stretched(self):
        self.capture(60, 20, 10)
        self.report(pixels=360)
        self.check("incorrect letterbox geometry")

    def test_undersized(self):
        self.capture(60, 8, 5)
        self.report(pixels=200)
        self.check("incorrect letterbox geometry")

    def test_truncated_bmp(self):
        (self.pref / "native/frame_60.bmp").write_bytes(bytes(20))
        self.check("Truncated BMP header")

    def test_invalid_signature(self):
        path = self.pref / "native/frame_60.bmp"
        path.write_bytes(b"XX" + path.read_bytes()[2:])
        self.check("Invalid BMP signature")

    def test_truncated_pixels(self):
        path = self.pref / "native/frame_60.bmp"
        path.write_bytes(path.read_bytes()[:-1])
        self.check("Truncated BMP pixels")

    def test_invalid_layout(self):
        path = self.pref / "native/frame_60.bmp"
        data = bytearray(path.read_bytes())
        struct.pack_into("<H", data, 26, 0)
        path.write_bytes(data)
        self.check("Invalid BMP layout")

    def test_missing_activation(self):
        path = self.pref / "native/stdout.log"
        path.write_text(path.read_text().replace("experimental native indexed GPU scene active\n", ""))
        self.check("does not establish strict native GPU activation")

    def test_fallback(self):
        (self.pref / "native/stderr.log").write_text("using the SDL renderer\n")
        self.check("does not establish strict native GPU activation")

    def test_index_size(self):
        (self.pref / "native/frame_60.idx").write_bytes(b"x")
        self.check("IDX/BMP dimensions disagree")

    def test_legacy_upload(self):
        self.report(legacy=1)
        self.check("Unexpected full-frame transfer")

    def test_readback_count(self):
        self.report(readback=3)
        self.check("Unexpected native capture transfers")

    def test_readback_pixels(self):
        self.report(pixels=321)
        self.check("Unexpected native capture transfers")


if __name__ == "__main__":
    unittest.main()
