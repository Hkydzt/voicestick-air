import math
from PIL import Image, ImageDraw, ImageFont
SS=4
def sc(v): return int(round(v*SS))
def new(): return Image.new('RGBA',(sc(256),sc(256)),(0,0,0,0))
def down(im): return im.resize((256,256),Image.LANCZOS)
def font(name,size): return ImageFont.truetype('C:/Windows/Fonts/'+name,int(size*SS))
def build(shield_col,mic_col,ribbon_col,text_col,name):
    im=new(); d=ImageDraw.Draw(im)
    x0,x1,y0,y1=46,210,26,234; r=32
    # rounded (NOT pointed) badge bottom
    d.rounded_rectangle([sc(x0),sc(y0),sc(x1),sc(y1)],radius=sc(r),fill=shield_col+(255,))
    d.rounded_rectangle([sc(x0+7),sc(y0+7),sc(x1-7),sc(y1-7)],radius=sc(r-7),outline=(mic_col+(60,)),width=sc(1.1))
    cx=128; cw=56; my0=54; my1=138
    d.rounded_rectangle([sc(cx-cw/2),sc(my0),sc(cx+cw/2),sc(my1)],radius=sc(cw/2),fill=mic_col+(255,))
    d.rounded_rectangle([sc(cx-5),sc(my1-4),sc(cx+5),sc(150)],radius=sc(5),fill=mic_col+(255,))
    d.rounded_rectangle([sc(cx-52),sc(148),sc(cx+52),sc(168)],radius=sc(10),fill=mic_col+(255,))
    W,H=198,46
    rb=Image.new('RGBA',(sc(W+40),sc(H+40)),(0,0,0,0)); rd=ImageDraw.Draw(rb)
    ox=sc(20); oy=sc(20); skew=sc(9)
    rd.polygon([(ox+skew,oy),(ox+sc(W),oy),(ox+sc(W)-skew,oy+sc(H)),(ox,oy+sc(H))],fill=ribbon_col+(255,))
    f=font('ARIALBD.TTF',29); txt='voicestick'; sp=sc(1.2)
    ws=[rd.textlength(ch,font=f) for ch in txt]; tot=sum(ws)+sp*(len(txt)-1)
    tx=ox+sc(W)/2-tot/2; asc,desc=f.getmetrics(); cy=oy+sc(H)/2
    for ch,w in zip(txt,ws): rd.text((tx,cy-(asc+desc)/2),ch,font=f,fill=text_col+(255,)); tx+=w+sp
    rb=rb.rotate(7,expand=True,resample=Image.BICUBIC)   # right high, left low
    im.alpha_composite(rb,(sc(128)-rb.width//2, sc(200)-rb.height//2))
    out=down(im); out.save(f'D:/ESP_Project/voicestick_repo/docs/logo_{name}.png'); return out
A=build((0x17,0x30,0x1f),(0xd3,0xff,0x70),(0xd3,0xff,0x70),(0x0a,0x0d,0x0c),'shieldA')
B=build((0x0b,0x3b,0x1e),(0x4c,0xaf,0x50),(0x2e,0x7d,0x32),(0xff,0xff,0xff),'shieldB')
tile=300; sheet=Image.new('RGB',(tile*2,tile),(8,10,9)); d=ImageDraw.Draw(sheet)
for i,im in enumerate([A,B]):
    bg=Image.new('RGBA',(256,256),(5,7,6,255)); comp=Image.alpha_composite(bg,im).resize((250,250),Image.LANCZOS)
    sheet.paste(comp,(i*tile+25,20))
lab=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',20)
d.text((tile//2-70,272),'A fluorescent',font=lab,fill=(211,255,112)); d.text((tile+tile//2-55,272),'B reference',font=lab,fill=(120,200,140))
sheet=sheet.resize((sheet.width*2,sheet.height*2),Image.LANCZOS); sheet.save('D:/ESP_Project/voicestick_repo/docs/logo_shield_sheet.png')
print('ok')
