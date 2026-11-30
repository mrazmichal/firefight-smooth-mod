import tempfile
import unittest
from pathlib import Path
from PIL import Image, ImageDraw
from check_hud_geometry import measure, check


class GeometryTest(unittest.TestCase):
    def test_matrix(self):
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp)/'frame.png'
            def frame(width, offset=0, extra=False):
                im = Image.new('RGB',(800,640),(30,40,60))
                d = ImageDraw.Draw(im)
                x = 400-width//2+offset
                d.rectangle((x,82,x+width-1,96),fill=(255,0,0))
                if extra:
                    d.rectangle((205,115,220,118),fill=(255,0,0))
                im.save(path)
                return measure(path)
            ref = frame(178)
            for z,w in [(100,178),(125,142),(150,119)]:
                with self.subTest(zoom=z):
                    check(ref,frame(w),z)
            with self.assertRaisesRegex(ValueError,'off center'):
                check(ref,frame(119,15),150)
            with self.assertRaisesRegex(ValueError,'inverse zoom'):
                check(ref,frame(178),150)
            with self.assertRaisesRegex(ValueError,'ambiguous'):
                frame(119,extra=True)
            Image.new('RGB',(800,640)).save(path)
            with self.assertRaisesRegex(ValueError,'missing'):
                measure(path)


if __name__=='__main__':
    unittest.main()
