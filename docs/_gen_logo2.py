import math
from PIL import Image, ImageDraw, ImageFont
GREEN=(0xd3,0xff,0x70,255); TEXT=(0xef,0xf5,0xe6,255); BG=(0x05,0x07,0x06,255)
SS=4; S=128
def F(name,size): return ImageFont.truetype('C:/Windows/Fonts/'+name,size*SS)
def new(): return Image.new('RGBA',(S*SS,S*SS),(0,0,0,0))
def done(im): return im.resize((S,S),Image.LANCZOS)
def ctext(d,box,text,fill):
    b=d.textbbox((0,0),text,font=fill[1]); f=fill[1]
    w=b[2]-b[0]; h=b[3]-b[1]
    x=(box[0]+box[2])/2 - w/2 - b[0]; y=(box[1]+box[3])/2 - h/2 - b[1]
    d.text((x,y),text,font=f,fill=fill[0])
def sc(v): return int(v*SS)

def v1_bars():
    im=new(); d=ImageDraw.Draw(im)
    hs=[84,64,46,30,46,64,84]; bw=9; gap=7
    total=len(hs)*bw+(len(hs)-1)*gap; x=(S-total)/2; by=104
    for i,h in enumerate(hs):
        x0=x+i*(bw+gap); y0=by-h
        d.rounded_rectangle([sc(x0),sc(y0),sc(x0+bw),sc(by)],radius=sc(4.5),fill=GREEN)
    return done(im)
def v2_strokeV():
    im=new(); d=ImageDraw.Draw(im)
    pts=[(sc(34),sc(38)),(sc(64),sc(94)),(sc(94),sc(38))]
    d.line(pts,fill=GREEN,width=sc(13),joint='curve')
    for p in [(34,38),(94,38)]:
        d.ellipse([sc(p[0]-6.5),sc(p[1]-6.5),sc(p[0]+6.5),sc(p[1]+6.5)],fill=GREEN)
    d.ellipse([sc(64-6.5),sc(94-6.5),sc(64+6.5),sc(94+6.5)],fill=GREEN)
    return done(im)
def v3_knockout():
    im=new(); d=ImageDraw.Draw(im)
    d.rounded_rectangle([sc(14),sc(14),sc(114),sc(114)],radius=sc(20),fill=GREEN)
    ctext(d,(14,14,114,114),'VS',(BG,F('ARIALNB.TTF',44)))
    return done(im)
def v4_capsule():
    im=new(); d=ImageDraw.Draw(im)
    d.rounded_rectangle([sc(44),sc(12),sc(84),sc(116)],radius=sc(20),outline=GREEN,width=sc(4))
    hs=[16,34,52,34,16]; bw=6; gap=5
    total=len(hs)*bw+(len(hs)-1)*gap; x=(S-total)/2; cy=64
    for i,h in enumerate(hs):
        x0=x+i*(bw+gap); d.rounded_rectangle([sc(x0),sc(cy-h/2),sc(x0+bw),sc(cy+h/2)],radius=sc(3),fill=GREEN)
    return done(im)
def v5_bracket():
    im=new(); d=ImageDraw.Draw(im)
    d.line([(sc(26),sc(30)),(sc(26),sc(98))],fill=GREEN,width=sc(5))
    d.line([(sc(102),sc(30)),(sc(102),sc(98))],fill=GREEN,width=sc(5))
    pts=[]
    for i in range(0,77):
        x=30+i; y=64+20*math.sin(i/76.0*2*math.pi)
        pts.append((sc(x),sc(y)))
    d.line(pts,fill=GREEN,width=sc(5),joint='curve')
    return done(im)
def v6_monogram():
    im=new(); d=ImageDraw.Draw(im)
    d.line([(sc(24),sc(30)),(sc(52),sc(100))],fill=GREEN,width=sc(12))
    d.line([(sc(80),sc(30)),(sc(52),sc(100))],fill=GREEN,width=sc(12))
    # S as two arcs to the right
    d.arc([sc(62),sc(30),sc(104),sc(66)],200,360,fill=GREEN,width=sc(10))
    d.arc([sc(62),sc(62),sc(104),sc(98)],20,180,fill=GREEN,width=sc(10))
    return done(im)

variants=[('1',v1_bars(),'频谱V'),('2',v2_strokeV(),'笔画V'),('3',v3_knockout(),'反白VS'),('4',v4_capsule(),'胶囊声波'),('5',v5_bracket(),'信号括弧'),('6',v6_monogram(),'V+S连字')]
for n,im,_ in variants: im.save(f'D:/ESP_Project/voicestick_repo/docs/logo_{n}.png')
# sheet 3x2
tile=180; sheet=Image.new('RGB',(tile*3,tile*2+10),(10,13,12)); d=ImageDraw.Draw(sheet)
lab=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',16)
for idx,(n,im,name) in enumerate(variants):
    bg=Image.new('RGBA',(S,S),BG); comp=Image.alpha_composite(bg,im).resize((150,150),Image.LANCZOS)
    r=idx//3; c=idx%3; ox=c*tile+(tile-150)//2; oy=r*tile+15
    sheet.paste(comp,(ox,oy))
    lb=f'{n}  {name}'; tb=d.textbbox((0,0),lb,font=lab); w=tb[2]-tb[0]
    d.text((c*tile+(tile-w)//2, oy+152),lb,font=lab,fill=(211,255,112))
sheet=sheet.resize((sheet.width*2,sheet.height*2),Image.LANCZOS)
sheet.save('D:/ESP_Project/voicestick_repo/docs/logo_sheet2.png')
print('ok')
