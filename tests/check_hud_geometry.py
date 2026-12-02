"""Measure the top-center colored HUD bar in stock-aspect gameplay PNGs.
Diagnostic only: the caller must establish gameplay state and zoom provenance.
Requires Pillow. Reject ambiguous masks rather than silently selecting a blob.
"""
import argparse
import json
from PIL import Image


def measure(path):
    with Image.open(path) as image:
        image = image.convert('RGB')
    w, h = image.size
    cw = min(w, h * 8 // 5)
    ch = cw * 5 // 8
    if cw < 320:
        raise ValueError('viewport too small')
    x0, y0 = (w-cw)//2, (h-ch)//2
    # Zooming scales the stock HUD about the viewport center. At 150%, a HUD
    # element near the top can move to about 18% of the viewport height.
    points = [(x,y) for y in range(y0,y0+ch//4)
              for x in range(x0+cw//4,x0+3*cw//4)
              if (lambda p: max(p[:2])>150 and p[2]<40)(image.getpixel((x,y)))]
    if not points:
        raise ValueError('HUD color mask missing')
    l,r=min(x for x,y in points),max(x for x,y in points)
    t,b=min(y for x,y in points),max(y for x,y in points)
    bw,bh=r-l+1,b-t+1
    if len(points)<0.35*bw*bh or bw<0.08*cw or bh>0.06*ch:
        raise ValueError('ambiguous HUD color mask')
    if l==x0+cw//4 or r==x0+3*cw//4-1 or b==y0+ch//10-1:
        raise ValueError('HUD mask touches ROI boundary')
    return dict(width=bw,height=bh,viewport_width=cw,viewport_height=ch,
                center_offset=(l+r+1)/2-(x0+cw/2),top=t-y0)


def check(reference, sample, zoom):
    if zoom not in (100,125,150):
        raise ValueError('unsupported zoom')
    for m in (reference,sample):
        if abs(m['center_offset'])>max(2,0.005*m['viewport_width']):
            raise ValueError('HUD off center')
    expected=reference['width']/reference['viewport_width']*sample['viewport_width']*100/zoom
    if abs(sample['width']-expected)>max(3,expected*0.04):
        raise ValueError('HUD width differs from inverse zoom')
    reference_y=reference['top']/reference['viewport_height']
    expected_top=(0.5+(reference_y-0.5)*100/zoom)*sample['viewport_height']
    if abs(sample['top']-expected_top)>max(3,0.01*sample['viewport_height']):
        raise ValueError('HUD vertical position differs from centered zoom')


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('reference'); p.add_argument('sample'); p.add_argument('zoom',type=int,choices=(100,125,150))
    a=p.parse_args()
    try:
        ref,sample=measure(a.reference),measure(a.sample)
        check(ref,sample,a.zoom)
    except (ValueError,OSError) as exc:
        p.exit(1,f'{exc}\n')
    print(json.dumps({'reference':ref,'sample':sample,'zoom':a.zoom}))


if __name__=='__main__':
    main()
