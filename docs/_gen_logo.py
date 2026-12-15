import math
from PIL import Image, ImageDraw, ImageFont
GREEN=(0xd3,0xff,0x70,255); TEXT=(0xef,0xf5,0xe6,255); BG=(0x05,0x07,0x06,255); MUTE=(0x7f,0x8a,0x75,255)
S=128
def font(name,size):
    return ImageFont.truetype('C:/Windows/Fonts/'+name,size)
def centered_text(d,box,text,f,fill):
    b=d.textbbox((0,0),text,font=f); w=b[2]-b[0]; h=b[3]-b[1]
    x=box[0]+(box[2]-box[0]-w)/2 - b[0]; y=box[1]+(box[3]-box[1]-h)/2 - b[1]
    d.text((x,y),text,font=f,fill=fill)
def canvas(): return Image.new('RGBA',(S,S),(0,0,0,0))

# A: ring + signal sine + dot
def varA():
    im=canvas(); d=ImageDraw.Draw(im)
    d.ellipse([10,10,S-10,S-10],outline=GREEN,width=3)
    pts=[]
    for i in range(0,93):
        x=18+i
        y=64+15*math.sin(i/92.0*2*math.pi)
        pts.append((x,y))
    d.line(pts,fill=GREEN,width=3,joint='curve')
    d.ellipse([64-5,64-5,64+5,64+5],fill=GREEN)
    return im
# B: ring + serif monogram VS
def varB():
    im=canvas(); d=ImageDraw.Draw(im)
    d.ellipse([10,10,S-10,S-10],outline=GREEN,width=3)
    f=font('georgiab.ttf',58)
    centered_text(d,(0,0,S,S-6),'VS',f,GREEN)
    return im
# C: signal arcs + dot + tiny V
def varC():
    im=canvas(); d=ImageDraw.Draw(im)
    cx,cy=44,64
    for r in (16,28,40):
        d.arc([cx-r,cy-r,cx+r,cy+r],-48,48,fill=GREEN,width=3)
    d.ellipse([cx-6,cy-6,cx+6,cy+6],fill=GREEN)
    f=font('georgiab.ttf',30)
    centered_text(d,(78,30,S-6,S-30),'VS',f,TEXT)
    return im

variants=[('A',varA()),('B',varB()),('C',varC())]
# save logos
for name,im in variants: im.save(f'D:/ESP_Project/voicestick_repo/docs/logo_{name}.png')
# contact sheet
tile=170; sheet=Image.new('RGB',(tile*3, tile+30), (10,13,12))
d=ImageDraw.Draw(sheet)
lab=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',18)
for i,(name,im) in enumerate(variants):
    bg=Image.new('RGBA',(S,S),BG)
    comp=Image.alpha_composite(bg,im)
    comp=comp.resize((140,140),Image.LANCZOS)
    ox=i*tile+(tile-140)//2; oy=20
    sheet.paste(comp,(ox,oy))
    tb=d.textbbox((0,0),'Variant '+name,font=lab); w=tb[2]-tb[0]
    d.text((i*tile+(tile-w)//2, oy+146),'Variant '+name,font=lab,fill=(211,255,112))
sheet=sheet.resize((sheet.width*2,sheet.height*2),Image.LANCZOS)
sheet.save('D:/ESP_Project/voicestick_repo/docs/logo_sheet.png')
print('done')
