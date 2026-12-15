import math
from PIL import Image, ImageDraw, ImageFont
GREEN=(0xd3,0xff,0x70,255); TEXT=(0xef,0xf5,0xe6,255); BG=(0x05,0x07,0x06,255); MUTE=(0x7f,0x8a,0x75,255)
SS=4; S=128
def F(n,sz): return ImageFont.truetype('C:/Windows/Fonts/'+n,int(sz*SS))
def new(): return Image.new('RGBA',(S*SS,S*SS),(0,0,0,0))
def done(im): return im.resize((S,S),Image.LANCZOS)
def sc(v): return int(v*SS)
def text_c(d,box,text,font,color):
    b=d.textbbox((0,0),text,font=font); w=b[2]-b[0]; h=b[3]-b[1]
    x=(box[0]+box[2])/2 - w/2 - b[0]; y=(box[1]+box[3])/2 - h/2 - b[1]
    d.text((x,y),text,font=font,fill=color)
def text_spaced(d,cx,cy,text,font,color,spacing):
    ws=[d.textlength(ch,font=font) for ch in text]; total=sum(ws)+spacing*(len(text)-1)
    x=cx-total/2
    asc,desc=font.getmetrics()
    for ch,w in zip(text,ws):
        d.text((x, cy-(asc+desc)/2), ch, font=font, fill=color); x+=w+spacing

def dial(extra_vs=False, wordmark=False):
    im=new(); d=ImageDraw.Draw(im)
    if wordmark:
        f1=F('ARIALN.TTF',17); f2=F('ARIALNB.TTF',30)
        text_spaced(d,64,44,'VOICE',f1,TEXT,6)
        text_spaced(d,64,66,'STICK',f2,GREEN,2)
        # small waveform underline
        pts=[]
        for i in range(0,61):
            x=33+i; y=90+7*math.sin(i/60*2*math.pi*1.5)
            pts.append((sc(x),sc(y)))
        d.line(pts,fill=GREEN,width=sc(2.5),joint='curve')
        return done(im)
    # ring
    r=50; d.ellipse([sc(64-r),sc(64-r),sc(64+r),sc(64+r)],outline=GREEN,width=sc(2))
    # 12 ticks (inside)
    for i in range(12):
        a=math.radians(i*30-90)
        r1,r2=(40,47) if i==0 else (42,47)
        x1=64+r1*math.cos(a); y1=64+r1*math.sin(a)
        x2=64+r2*math.cos(a); y2=64+r2*math.sin(a)
        d.line([sc(x1),sc(y1),sc(x2),sc(y2)],fill=GREEN if i==0 else MUTE,width=sc(3))
    if extra_vs:
        text_c(d,(0,0,S,S),'VS',F('ARIALNB.TTF',38),GREEN)
    else:
        d.ellipse([sc(64-6),sc(64-6),sc(64+6),sc(64+6)],fill=GREEN)
    return done(im)

def badge():
    im=new(); d=ImageDraw.Draw(im)
    d.rounded_rectangle([sc(12),sc(12),sc(116),sc(116)],radius=sc(24),outline=GREEN,width=sc(4))
    text_c(d,(12,12,116,116),'VS',F('ARIALNB.TTF',46),GREEN)
    return done(im)

def spectrumV():
    im=new(); d=ImageDraw.Draw(im)
    hs=[84,64,46,30,46,64,84]; bw=9; gap=7
    total=len(hs)*bw+(len(hs)-1)*gap; x=(S-total)/2; by=104
    for i,h in enumerate(hs):
        x0=x+i*(bw+gap); d.rounded_rectangle([sc(x0),sc(by-h),sc(x0+bw),sc(by)],radius=sc(4.5),fill=GREEN)
    return done(im)

def capsule():
    im=new(); d=ImageDraw.Draw(im)
    d.rounded_rectangle([sc(44),sc(12),sc(84),sc(116)],radius=sc(20),outline=GREEN,width=sc(4))
    hs=[16,34,52,34,16]; bw=6; gap=5; total=len(hs)*bw+(len(hs)-1)*gap; x=(S-total)/2; cy=64
    for i,h in enumerate(hs):
        x0=x+i*(bw+gap); d.rounded_rectangle([sc(x0),sc(cy-h/2),sc(x0+bw),sc(cy+h/2)],radius=sc(3),fill=GREEN)
    return done(im)

variants=[('1',dial(False,False),'刻度盘'),('2',dial(True,False),'盘+VS'),('3',dial(False,True),'字标 VOICESTICK'),('4',badge(),'方形VS徽章'),('5',spectrumV(),'频谱V'),('6',capsule(),'胶囊声波')]
for n,im,_ in variants: im.save(f'D:/ESP_Project/voicestick_repo/docs/logo_{n}.png')
tile=180; sheet=Image.new('RGB',(tile*3,tile*2+8),(10,13,12)); d=ImageDraw.Draw(sheet)
lab=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',16)
for idx,(n,im,name) in enumerate(variants):
    bg=Image.new('RGBA',(S,S),BG); comp=Image.alpha_composite(bg,im).resize((150,150),Image.LANCZOS)
    r=idx//3; c=idx%3; ox=c*tile+(tile-150)//2; oy=r*tile+14
    sheet.paste(comp,(ox,oy)); lb=f'{n}  {name}'
    tb=d.textbbox((0,0),lb,font=lab); w=tb[2]-tb[0]
    d.text((c*tile+(tile-w)//2, oy+152),lb,font=lab,fill=(211,255,112))
sheet=sheet.resize((sheet.width*2,sheet.height*2),Image.LANCZOS)
sheet.save('D:/ESP_Project/voicestick_repo/docs/logo_sheet3.png')
print('ok')
