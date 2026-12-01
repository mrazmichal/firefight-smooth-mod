import unittest

from check_hidpi_lifecycle import check


def trace(stage, win, drawable, target, generation):
    return (f"HIDPITRACE stage={stage} window={win[0]}x{win[1]} "
            f"drawable={drawable[0]}x{drawable[1]} target={target[0]}x{target[1]} "
            f"generation={generation} legacy=0 seed=0 readback=0 uploaded=0 readpixels=0")


def sample():
    return "\n".join((
        trace("initial", (640, 400), (1280, 800), (1280, 800), 1),
        trace("fullscreen", (640, 400), (1280, 800), (1280, 800), 1),
        trace("resized", (480, 300), (960, 600), (960, 600), 2),
        trace("minimized", (480, 300), (0, 0), (960, 600), 2),
        trace("restored", (480, 300), (960, 600), (960, 600), 2),
        trace("letterboxed", (400, 300), (800, 600), (800, 500), 3),
        "HIDPITRACE stage=complete",
    ))


class HidpiLifecycleValidationTest(unittest.TestCase):
    def test_accepts_real_two_x_resize_minimize_restore_and_letterbox(self):
        rows = check(sample())
        self.assertEqual(rows["resized"][6], 2)
        self.assertEqual(rows["letterboxed"][4:6], (800, 500))

    def test_rejects_one_x_xvfb_geometry(self):
        text = sample().replace("stage=initial window=640x400 drawable=1280x800",
                                "stage=initial window=640x400 drawable=640x400")
        with self.assertRaisesRegex(ValueError, "authentic 2x"):
            check(text)

    def test_rejects_wrong_letterbox_target(self):
        text = sample().replace("stage=letterboxed window=400x300 drawable=800x600 target=800x500",
                                "stage=letterboxed window=400x300 drawable=800x600 target=800x600")
        with self.assertRaisesRegex(ValueError, "wrong 8:5 target"):
            check(text)

    def test_requires_minimize_restore_events(self):
        text = "\n".join(line for line in sample().splitlines() if "stage=minimized" not in line)
        with self.assertRaisesRegex(ValueError, "missing lifecycle stages"):
            check(text)

    def test_rejects_framebuffer_transfers(self):
        text = sample().replace("stage=restored window=480x300 drawable=960x600 target=960x600 "
                                "generation=2 legacy=0", "stage=restored window=480x300 drawable=960x600 "
                                "target=960x600 generation=2 legacy=1")
        with self.assertRaisesRegex(ValueError, "transfers"):
            check(text)


if __name__ == "__main__":
    unittest.main()
