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


def utility_masks():
    def blank(w,h):
        nonlocal im,d
        im=Image.new('1',(w,h))
        d=ImageDraw.Draw(im)

    def polar(c,r,a):
        return round(c+r*cos(radians(a))),round(c+r*sin(radians(a)))

    im=d=None
    blank(69,69)
    for a in range(0,360,15):
        d.line([polar(34,33,a),polar(34,26 if a%90==0 else 30,a)],1,2)
    yield 'DIAL',im
    for i in range(60):
        blank(51,51)
        d.line([(25,25),polar(25,24,i*6-90)],1,2)
        d.ellipse((23,23,27,27),1)
        yield 'MIN'+str(i),im
    for i in range(12):
        blank(39,39)
        d.line([(19,19),polar(19,17,i*30-83)],1,3)
        yield 'HOUR'+str(i),im
    blank(181,157)
    for u in (-1,1):
        for v in (-1,1):
            x,y=90+88*u,78+76*v
            d.line([(x-19*u,y),(x,y),(x,y-19*v)],1,2)
    for a in range(0,360,6):
        d.line([(x+12,y) for x,y in (polar(78,68,a),polar(78,60 if a%30==0 else 65,a))],1,2)
    for a in range(0,360,60):
        d.polygon([(polar(78,r,a+b)[0]+12,polar(78,r,a+b)[1]) for r,b in [(49,2),(49,57),(23,3),(23,-53)]],1)
    d.ellipse((40,28,140,128),outline=1,width=2)
    yield 'IRIS',im
    blank(83,83)
    d.ellipse((1,1,81,81),outline=1,width=3)
    yield 'SHUTTER',im
    blank(35,35)
    d.ellipse((5,6,29,30),outline=1,width=2)
    d.line([(17,10),(17,19),(23,19)],1,2)
    d.line((13,2,21,2),1,2)
    yield 'DELAY',im
    blank(35,35)
    for a in (30,210):
        d.arc((4,4,30,30),a,a+127,1,2)
        x,y=polar(17,13,a+127)
        v=1 if a==30 else -1
        d.line([(x-v*2,y+v*7),(x,y),(x+v*7,y+2*v)],1,2)
    yield 'RECONNECT',im
    blank(22,28)
    for x,y in [(6,14),(16,7)]:
        d.ellipse((x-4,y-5,x+3,y+5),1)
        d.rectangle((x-3,y+3,x+2,y+6),1)
        d.rounded_rectangle((x-3,y+9,x+2,y+12),1,1)
    yield 'SHOES',im
    blank(232,48)
    for y in (0,23,46):
        for x in range(0,231,5):
            d.line((x,y,x+1,y),1)
    yield 'HGRID',im
    blank(28,20)
    d.line([(1,10),(8,1),(26,1),(26,19),(8,19),(1,10)],1,2)
    d.line((12,6,20,14),1,2)
    d.line((12,14,20,6),1,2)
    yield 'ERASE',im
    for i in range(8):
        blank(27,27)
        def line(*pts):
            d.line([(13+x,13+y) for x,y in pts],1,2)
        if i==0:
            d.ellipse((3,3,23,23),outline=1,width=2)
            d.ellipse((10,0,26,16),0)
        elif i==1:
            d.arc((6,4,20,19),180,360,1,2)
            line((-7,-2),(-7,3),(-10,6),(10,6),(7,3),(7,-2))
            d.ellipse((12,21,14,23),1)
        elif i==2:
            d.rounded_rectangle((8,4,18,22),2,outline=1,width=2)
            for v in (-1,1):line((9*v,-6),(11*v,0),(9*v,6))
        elif i==3:
            d.ellipse((8,8,18,18),outline=1,width=2)
            for a in range(0,360,45):d.line([polar(13,8,a),polar(13,11,a)],1,2)
        elif i==4:
            for x in (9,17):d.ellipse((x-5,5,x+5,15),1)
            d.polygon([(4,12),(22,12),(13,22)],1)
        elif i==5:
            for v in (-6,0,6):
                line((-10,v),(10,v))
                d.ellipse((10+v,10+v,16+v,16+v),0,1,2)
        elif i==6:line((-11,2),(-7,2),(-4,-5),(0,7),(4,-8),(7,2),(11,2))
        else:line((-10,8),(-2,-8),(3,1),(7,-4),(12,8),(-10,8))
        yield 'OPTION'+str(i),im
