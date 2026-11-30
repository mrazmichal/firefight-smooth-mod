"""Independent regression cases for stock-aspect lifecycle geometry."""
import unittest
from fractions import Fraction
from check_window_geometry import check, check_input, check_paired


def trace(ow, oh, ww, wh, z=100):
    scale = min(Fraction(ow, 320), Fraction(oh, 200))
    dw, dh = int(320 * scale), int(200 * scale)
    x, y = (ow - dw) // 2, (oh - dh) // 2
    ex, ey = (320 * z + 50) // 100, (200 * z + 50) // 100
    def axis(offset, extent, expanded, stock, output, window):
        center = Fraction(offset) + Fraction(extent, 2)
        half = Fraction(extent * stock, 2 * expanded)
        return tuple(int(v * window / output) for v in (center-half, center+half))
    l, r = axis(x, dw, ex, 320, ow, ww)
    t, b = axis(y, dh, ey, 200, oh, wh)
    return (f"INPUTVIEWTRACE zoom={z} rect={l},{t},{r},{b} "
            f"dst={x},{y},{dw},{dh} drawable={ow},{oh} window={ww},{wh}")


class GeometryTest(unittest.TestCase):
    def test_scale_matrix(self):
        for ow, oh, ww, wh in ((800,640,800,640), (1600,1280,800,640),
                               (1001,801,800,640), (1280,720,853,480),
                               (1921,1081,960,540), (801,1001,640,800)):
            for zoom in range(100, 151):
                with self.subTest(size=(ow,oh,ww,wh), zoom=zoom):
                    self.assertEqual(check_input(trace(ow,oh,ww,wh,zoom)),
                                     (1, int((ow,oh)!=(ww,wh))))

    def test_hidpi_required(self):
        with self.assertRaisesRegex(ValueError, "no non-1x"):
            check_input(trace(800,640,800,640), True)
        self.assertEqual(check_input(trace(1001,801,800,640), True), (1,1))

    def test_invalid_input(self):
        good = trace(1600,1280,800,640)
        for bad in ("", good.replace("zoom=100","zoom=99"),
                    good.replace("rect=0,70,800,570","rect=0,71,800,570"),
                    good.replace("dst=0,140,1600,1000","dst=0,139,1600,1000"),
                    good.replace("window=800,640","window=0,640"),
                    good.replace("drawable=1600,1280","drawable=1599,1280"),
                    good+" garbage"):
            with self.subTest(bad=bad):
                with self.assertRaises(ValueError):
                    check_input(bad)

    def test_resize_regression(self):
        a = ("RESIZETRACE drawable=800x640 target=800x500 generation=1 "
             "legacy=0 seed=0 readback=0 uploaded=0 readpixels=0")
        b = a.replace("800x640","1600x1280").replace("800x500","1600x1000").replace("generation=1","generation=2")
        self.assertEqual(len(check(a+"\n"+b)),2)
        for bad in (b.replace("generation=2","generation=1"),
                    b.replace("uploaded=0","uploaded=1"),
                    b.replace("1600x1000","1600x900")):
            with self.assertRaises(ValueError):
                check(a+"\n"+bad)



    def test_paired_resize(self):
        a = trace(800, 640, 800, 640)
        b = trace(1600, 1280, 800, 640)
        r = ("RESIZETRACE drawable=800x640 target=800x500 generation=1 "
             "legacy=0 seed=0 readback=0 uploaded=0 readpixels=0")
        s = r.replace("800x640", "1600x1280").replace("800x500", "1600x1000").replace("generation=1", "generation=2")
        good = "\n".join((a, r, a, b, s, b))
        self.assertEqual(check_paired(good), 2)
        self.assertEqual(check_input(good, True), (4, 2))
        self.assertEqual(len(check(good)), 2)
        for bad, diagnostic in (
            (a + "\n" + s, "geometry mismatch"),
            (b + "\n" + s.replace("1600x1000", "1600x999"), "geometry mismatch"),
            (r + "\n" + a, "without preceding input"),
            (a + "\n" + r + "\n" + r, "without preceding input"),
            (a + "\n" + b + "\n" + r, "geometry mismatch"),
            (a, "no paired resize"),
        ):
            with self.subTest(bad=bad):
                with self.assertRaisesRegex(ValueError, diagnostic):
                    check_paired(bad)


if __name__ == "__main__":
    unittest.main()
