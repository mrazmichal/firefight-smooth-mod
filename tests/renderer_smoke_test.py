import unittest
import tempfile
from pathlib import Path
from unittest.mock import patch
import renderer_smoke
from types import SimpleNamespace
from renderer_smoke import record_http_failure, restart_completed, restart_renderer_verified, runtime_verified

class BrowserResponseTest(unittest.TestCase):
    def test_http_errors(self):
        failed = []
        for status in (200, 206, 304, 399, 400, 404, 500):
            record_http_failure(SimpleNamespace(status=status, url="/asset"), failed)
        self.assertEqual(failed, ["400 /asset", "404 /asset", "500 /asset"])

class RuntimeSelectionTest(unittest.TestCase):
    def test_requested_bundle(self):
        for asyncify in (False, True):
            with self.subTest(asyncify=asyncify):
                name = "firefight-asyncify" if asyncify else "firefight"
                other = "firefight" if asyncify else "firefight-asyncify"
                urls = ["http://localhost/" + name + ext + "?v=1"
                        for ext in (".js", ".wasm")]
                self.assertTrue(runtime_verified(urls, asyncify))
                self.assertFalse(runtime_verified(urls[:1], asyncify))
                self.assertFalse(runtime_verified(urls[1:], asyncify))
                self.assertFalse(runtime_verified(urls, not asyncify))
                self.assertFalse(runtime_verified(urls + ["http://localhost/" + other + ".js"], asyncify))
                self.assertFalse(runtime_verified(urls + ["http://localhost/" + other + ".wasm"], asyncify))


class RestartTraceTest(unittest.TestCase):
    def trace(self, death=False):
        return ["RESTARTTRACE " + x for x in [
            "autostart", "test-death 120" if death else "test-request 120",
            "reason 2" if death else "reason 1", "begin 121",
            "restored 0", "gameplay-present 30"]]

    def test_success(self):
        for death in (False, True):
            self.assertTrue(restart_completed(self.trace(death), death))
            self.assertFalse(restart_completed(self.trace(death), not death))

    def test_missing(self):
        for i in range(6):
            logs = self.trace()
            del logs[i]
            self.assertFalse(restart_completed(logs, False))

    def test_wrong_order(self):
        logs = self.trace()
        logs[4], logs[5] = logs[5], logs[4]
        self.assertFalse(restart_completed(logs, False))
        logs = self.trace()
        logs.insert(4, "RESTARTTRACE gameplay-present 2")
        self.assertFalse(restart_completed(logs, False))

    def test_wrong_reason(self):
        logs = self.trace(True)
        logs[2] = "RESTARTTRACE reason 1"
        self.assertFalse(restart_completed(logs, True))

    def test_noise(self):
        self.assertTrue(restart_completed(["unrelated"] + self.trace() + ["other"], False))

class RestartRendererTest(unittest.TestCase):
    def trace(self, backend):
        return ["RESTARTTRACE gameplay-present 30 backend=" + backend]

    def test_live_submissions_without_sysinfo(self):
        gpu = ["experimental native indexed GPU scene active",
               "strict indexed GPU scene active"] + self.trace("gpu-gl")
        for renderer, gl, logs in (("gpu", 1, gpu),
                                   ("cpu", 1, self.trace("cpu-gl")),
                                   ("cpu", 0, self.trace("cpu-sdl"))):
            self.assertTrue(restart_renderer_verified(logs, renderer, gl))
            self.assertTrue(restart_completed(
                RestartTraceTest().trace()[:-1] + logs, False))
        self.assertFalse(restart_renderer_verified(gpu, "cpu", 1))
        self.assertFalse(restart_renderer_verified(gpu, "gpu", 0))

    def test_missing_wrong_or_mixed_backend(self):
        for logs in ([], ["RESTARTTRACE gameplay-present 30"],
                     ["video: OpenGL driver"], self.trace("cpu-sdl"),
                     self.trace("cpu-gl") + self.trace("cpu-sdl"),
                     self.trace("cpu-gl") + ["RESTARTTRACE gameplay-present 31"]):
            self.assertFalse(restart_renderer_verified(logs, "cpu", 1))

    def test_gpu_activation_and_fallback(self):
        self.assertFalse(restart_renderer_verified(self.trace("gpu-gl"), "gpu", 1))
        gpu = ["experimental native indexed GPU scene active",
               "strict indexed GPU scene active"] + self.trace("gpu-gl")
        self.assertFalse(restart_renderer_verified(gpu + ["video: SDL renderer software"], "gpu", 1))
        self.assertFalse(restart_renderer_verified(
            self.trace("cpu-gl") + ["using the SDL renderer"], "cpu", 1))
        self.assertFalse(restart_renderer_verified(
            self.trace("cpu-gl") + ["strict indexed GPU scene active"], "cpu", 1))

class BrowserZoomTest(unittest.TestCase):
    def test_exact_submitted_extent(self):
        verify = renderer_smoke.restart_zoom_verified
        for zoom, extent in ((125, "400x250"), (150, "480x300")):
            with self.subTest(zoom=zoom):
                valid = f"RESTARTTRACE gameplay-present 30 backend=gpu-gl base=320x200 world={extent}"
                self.assertTrue(verify(["unrelated", valid], zoom))
                self.assertTrue(restart_renderer_verified([
                    "experimental native indexed GPU scene active",
                    "strict indexed GPU scene active", valid], "gpu", 1))
                self.assertFalse(verify([valid], 275 - zoom))
                for invalid in (valid.replace(extent, "320x200"),
                                valid.replace("base=320x200", "base=400x200"),
                                valid.replace("gpu-gl", "cpu-gl"),
                                valid.rsplit(" world=", 1)[0],
                                valid + "x", "zoom requested", ""):
                    with self.subTest(invalid=invalid):
                        self.assertFalse(verify([invalid], zoom))
                        if "RESTARTTRACE" in invalid:
                            self.assertFalse(verify([valid, invalid], zoom))
        self.assertFalse(verify([], 125))
        self.assertFalse(verify([valid], 100))

    def test_runtime_url(self):
        from urllib.parse import parse_qs, urlsplit
        for asyncify in (False, True):
            for zoom in (None, 125, 150):
                with self.subTest(asyncify=asyncify, zoom=zoom):
                    url = renderer_smoke.browser_restart_url(
                        "http://localhost/", "gpu", 1, False, asyncify, zoom)
                    query = parse_qs(urlsplit(url).query, keep_blank_values=True)
                    self.assertEqual("asyncify" in query, asyncify)
                    self.assertEqual(query["renderer"], ["gpu"])
                    self.assertEqual(query["gl"], ["1"])
                    self.assertEqual(query["restart_test_tick"], ["120"])
                    self.assertNotIn("gpu_zoom_replay_test", query)
                    self.assertNotIn("demo", query)
                    if zoom is None:
                        self.assertNotIn("zoom", query)
                        self.assertNotIn("widescreen", query)
                    else:
                        self.assertEqual(query["zoom"], [str(zoom)])
                        self.assertEqual(query["widescreen"], ["0"])

    def test_cli_scope(self):
        from contextlib import redirect_stderr
        from io import StringIO
        for asyncify in (False, True):
            for zoom in (125, 150):
                args = ["renderer_smoke.py", "browser", "--url", "http://localhost",
                        "--automatic-restart", "--zoom", str(zoom)]
                if asyncify:
                    args.append("--asyncify")
                with patch("sys.argv", args), patch.object(renderer_smoke, "mission_restart", return_value=0) as run:
                    self.assertEqual(renderer_smoke.main(), 0)
                    self.assertEqual(run.call_args.args[2], asyncify)
                    self.assertEqual(run.call_args.args[-1], zoom)
        for args in (["desktop", "--automatic-restart"],
                     ["browser", "--automatic-death"], ["browser", "--restart"],
                     ["browser", "--automatic-restart", "--renderer", "cpu"],
                     ["browser", "--automatic-restart", "--gl", "0"],
                     ["browser", "--automatic-restart", "--context-recovery"]):
            with self.subTest(args=args), patch("sys.argv", ["renderer_smoke.py", "--zoom", "125"] + args), redirect_stderr(StringIO()):
                with self.assertRaises(SystemExit) as failure:
                    renderer_smoke.main()
                self.assertEqual(failure.exception.code, 2)


class ContextRecoveryTest(unittest.TestCase):
    def test_requires_ordered_recovery_and_zero_transfer_deltas(self):
        trace = ["CONTEXTTRACE lost", "CONTEXTTRACE restored",
                 "CONTEXTTRACE transfers-unchanged legacy=0 seed=0 readback=0 uploaded=0 readpixels=0",
                 "CONTEXTTRACE gameplay-present"]
        verify = renderer_smoke.context_recovery_completed
        self.assertTrue(verify(["unrelated"] + trace + ["other"]))
        for index in range(len(trace)):
            with self.subTest(missing=index):
                self.assertFalse(verify(trace[:index] + trace[index+1:]))
        for key in ("legacy", "seed", "readback", "uploaded", "readpixels"):
            with self.subTest(nonzero=key):
                self.assertFalse(verify(trace[:2] + [trace[2].replace(key + "=0", key + "=1")] + trace[3:]))
        self.assertFalse(verify(trace[:2] + trace[3:] + trace[2:3]))
        self.assertFalse(verify(trace + trace))


class TransferReportTest(unittest.TestCase):
    def test_require_complete_zero_reports(self):
        zero = "GPU frame transfers: legacy=0 seed=0 readback=0 uploaded=0 readpixels=0"
        self.assertTrue(renderer_smoke.zero_gpu_transfers([zero, "unrelated", zero]))
        self.assertFalse(renderer_smoke.zero_gpu_transfers([]))
        self.assertFalse(renderer_smoke.zero_gpu_transfers([zero, zero[:-1]]))
        for key in ("legacy", "seed", "readback", "uploaded", "readpixels"):
            with self.subTest(key=key):
                self.assertFalse(renderer_smoke.zero_gpu_transfers(
                    [zero, zero.replace(key + "=0", key + "=1")]))


class DesktopRestartTest(unittest.TestCase):
    def test_requested_backend_and_rejection(self):
        for renderer, gl, backend in (("gpu", 1, "gpu-gl"),
                                      ("cpu", 1, "cpu-gl"),
                                      ("cpu", 0, "cpu-sdl")):
            for correct in (True, False):
                with self.subTest(renderer=renderer, gl=gl, correct=correct):
                    def run(args, stdout, **kwargs):
                        self.assertIn("renderer=" + renderer, args)
                        self.assertIn("gl=" + str(gl), args)
                        logs = RestartTraceTest().trace()[:-1]
                        if renderer == "gpu":
                            logs += ["experimental native indexed GPU scene active",
                                     "strict indexed GPU scene active"]
                        logs += ["RESTARTTRACE gameplay-present 30 backend=" +
                                 (backend if correct else "unexpected")]
                        stdout.write("\n".join(logs))
                        return SimpleNamespace(returncode=0)
                    with tempfile.TemporaryDirectory() as output:
                        with patch("renderer_smoke.subprocess.run", side_effect=run):
                            args = (Path("firefight"), False, Path(output), 300, renderer, gl)
                            if correct:
                                self.assertEqual(renderer_smoke.desktop_restart(*args), 0)
                            else:
                                with self.assertRaises(RuntimeError):
                                    renderer_smoke.desktop_restart(*args)


class NativeDrawableTest(unittest.TestCase):
    def test_drawable_and_transfer_contract(self):
        for width, height in ((1920, 1080), (2560, 1440)):
            for transfer in (0, 1):
                with self.subTest(width=width, height=height, transfer=transfer):
                    def run(args, stdout, **kwargs):
                        for flag in (f"gpu_test_window_w={width}", f"gpu_test_window_h={height}",
                                     "gpu_transfer_stats=1", "frame_trace=1", "fill=1"):
                            self.assertIn(flag, args)
                        pref = Path(args[args.index("--pref") + 1])
                        self.assertEqual((pref / "settings.ini").read_text(),
                                         "[Mods]\nfullscreen=dword:0\n")
                        logs = RestartTraceTest().trace()[:-1] + [
                            "experimental native indexed GPU scene active",
                            "strict indexed GPU scene active",
                            "RESTARTTRACE gameplay-present 30 backend=gpu-gl",
                            f"GPU frame transfers: legacy=0 seed=0 readback={transfer} uploaded=0 readpixels=0"]
                        stdout.write("\n".join(logs))
                        return SimpleNamespace(returncode=0)
                    with tempfile.TemporaryDirectory() as output:
                        with patch("renderer_smoke.subprocess.run", side_effect=run):
                            args = (Path("firefight"), False, Path(output), 300, "gpu", 1, (width, height))
                            if transfer:
                                with self.assertRaises(RuntimeError):
                                    renderer_smoke.desktop_restart(*args)
                            else:
                                self.assertEqual(renderer_smoke.desktop_restart(*args), 0)


if __name__ == "__main__":
    unittest.main()
