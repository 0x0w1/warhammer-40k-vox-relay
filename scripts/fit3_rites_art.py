# SPDX-License-Identifier: GPL-3.0-or-later
"""One-bit UI masks. Each mask is tinted by the active helmet at runtime."""
from math import sin, cos, radians
from PIL import Image, ImageDraw


def masks():
    def canvas(w, h):
        nonlocal im, d
        im = Image.new('1', (w, h))
        d = ImageDraw.Draw(im)

    def polar(r, a):
        return round(96+r*cos(radians(a))), round(96+r*sin(radians(a)))

    im = d = None
    canvas(193, 193)
    for r in (32, 58, 84):
        d.ellipse((96-r, 96-r, 96+r, 96+r), outline=1)
    d.line((0, 96, 192, 96), 1)
    d.line((96, 0, 96, 192), 1)
    for a in range(0, 360, 15):
        d.line([polar(88, a), polar(93, a)], 1, 2)
    d.rectangle((77, 63, 115, 129), 0)
    yield 'GRID', im
    canvas(193, 193)
    for a in range(-88, -31, 2):
        d.line([(96, 96), polar(83, a)], 1)
    d.rectangle((77, 63, 115, 129), 0)
    yield 'SWEEP', im
    for ringing in (False, True):
        canvas(193, 193)
        d.rounded_rectangle((77, 63, 115, 129), 5, outline=1, width=3)
        d.line((90, 122, 102, 122), 1, 2)
        for a in range(0, 360, 90):
            d.line([polar(88, a), polar(93, a)], 1, 2)
        if ringing:
            d.line((116, 83, 166, 52), 1, 2)
            for r in (30, 37):
                for a in (-24, 156):
                    d.arc((96-r, 96-r, 96+r, 96+r), a, a+48, 1, 2)
        yield 'RING' if ringing else 'PHONE', im
    for kind in ('PREV', 'PLAY', 'PAUSE', 'NEXT'):
        canvas(25, 25)
        if kind == 'PAUSE':
            for x in (3, 15):
                d.rectangle((x, 1, x+5, 23), 1)
        else:
            v = -1 if kind == 'PREV' else 1
            d.polygon([(12-7*v, 2), (12-7*v, 22), (12+8*v, 12)], 1)
            if kind != 'PLAY':
                d.line((12+9*v, 2, 12+9*v, 22), 1, 3)
        yield kind, im
    for scale, prefix in [(1.5, 'BIG'), (.56, 'MINI')]:
        for kind in ['CLOUD', 'SUN', 'RAIN', 'SNOW', 'HAIL', 'PARTLY', 'NIGHT', 'PARTLY_NIGHT']:
            canvas(round(54*scale), round(54*scale))
            def p(*args):
                return tuple(round((27+a)*scale) for a in args)
            stroke = max(1, round(2*scale))
            if kind == 'SUN':
                # Match the pixel grid separately at 81px and 30px.
                big = prefix == 'BIG'
                c,outer,inner,start,end,width = ((40,22,16,29,37,6) if big
                                                else (14.5,8.5,5.5,11.5,13.5,2.5))
                for r,fill in [(outer,1),(inner,0)]:
                    d.ellipse((c-r,c-r,c+r,c+r), fill)
                # Rounded ray ends with identical coverage in all octants.
                for y in range(im.height):
                    for x in range(im.width):
                        u,v=sorted((abs(x-c),abs(y-c)),reverse=True)
                        for along,across in ((u,v),((u+v)/2**.5,(u-v)/2**.5)):
                            if max(start-along,along-end,0)**2 + across**2 <= (width/2)**2:
                                d.point((x,y),1)
            if kind == 'PARTLY':
                cx,cy,r = 8,-11,9
                d.ellipse(p(cx-r,cy-r,cx+r,cy+r),1)
                for a in range(0,360,45):
                    d.line([p(cx+t*cos(radians(a)),cy+t*sin(radians(a))) for t in (12,15)],1,stroke)
            if kind in ('NIGHT','PARTLY_NIGHT'):
                cx,cy,r = (0,0,22) if kind=='NIGHT' else (8,-11,15)
                d.ellipse(p(cx-r,cy-r,cx+r,cy+r),1)
                d.ellipse(p(cx-r+9,cy-r-5,cx+r+9,cy+r-5),0)
            if kind not in ('SUN','NIGHT'):
                partial = kind.startswith('PARTLY')
                for margin,fill in ([(3,0),(0,1)] if partial else [(0,1)]):
                    for x,y,r in [(-16,2,10),(-4,-5,14),(10,0,12),(19,5,7)]:
                        if partial:
                            x,y,r=round(x*.8)-4,round(y*.8)+10,round(r*.8)
                        r+=margin
                        d.ellipse(p(x-r,y-r,x+r,y+r),fill)
                    if partial: d.rectangle(p(-17,12,11,19),1)
                    else: d.rectangle(p(-16,3,19,12),1)
                for x in (-14,0,14):
                    if kind=='RAIN':
                        d.line(p(x+2,16,x-3,24),1,stroke)
                    if kind=='SNOW':
                        for a in range(0,180,60):
                            dx,dy=5*cos(radians(a)),5*sin(radians(a))
                            d.line(p(x-dx,20-dy,x+dx,20+dy),1,max(1,round(scale)))
                    if kind=='HAIL':
                        d.ellipse(p(x-3,17,x+3,23),1)
            yield prefix+'_'+kind, im
    for k in range(61):
        canvas(17,17)
        a = 120+k*5
        x,y = polar(96,a)
        d.line([(u-x+8,v-y+8) for u,v in (polar(102,a),polar(90 if k%5==0 else 96,a))],1,3 if k%5==0 else 2)
        yield 'TICK'+str(k), im
