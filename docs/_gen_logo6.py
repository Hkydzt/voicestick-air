import math
from PIL import Image, ImageDraw, ImageFilter, ImageFont
TOP=(236,255,184); BOT=(150,196,70); BG=(5,7,6,255)
SS=4; S=128
def sc(v): return int(round(v*SS))
def lerp(a,b,t): return tuple(int(a[i]+(b[i]-a[i])*t) for i in range(3))
def cubic(p0,c1,c2,p3,t):
    mt=1-t
    return (mt**3*p0[0]+3*mt*mt*t*c1[0]+3*mt*t*t*c2[0]+t**3*p3[0],
            mt**3*p0[1]+3*mt*mt*t*c1[1]+3*mt*t*t*c2[1]+t**3*p3[1])
def bez(segs,n=300):
    pts=[]
    for si,seg in enumerate(segs):
        for i in range(n+1):
            if si>0 and i==0: continue
            pts.append(cubic(*seg,i/n))
    return pts
def xf(segs,sx,sy,tx,ty): return [tuple((p[0]*sx+tx,p[1]*sy+ty) for p in seg) for seg in segs]
def resample(pts,step=0.5):
    out=[pts[0]]
    for i in range(1,len(pts)):
        ax,ay=pts[i-1]; bx,by=pts[i]; d=math.hypot(bx-ax,by-ay)
        if d==0: continue
        n=max(1,int(d/step))
        for k in range(1,n+1): out.append((ax+(bx-ax)*k/n,ay+(by-ay)*k/n))
    return out
def taper(d,segs,wmax):
    pts=resample(bez(segs)); L=[0]
    for i in range(1,len(pts)): L.append(L[-1]+math.hypot(pts[i][0]-pts[i-1][0],pts[i][1]-pts[i-1][1]))
    total=L[-1] or 1
    for i,p in enumerate(pts):
        t=L[i]/total; w=max(0.6,wmax*(math.sin(math.pi*t)**0.55)); r=w/2
        col=lerp(TOP,BOT,t); d.ellipse([sc(p[0]-r),sc(p[1]-r),sc(p[0]+r),sc(p[1]+r)],fill=col+(255,))
def canvas(): return Image.new('RGBA',(S*SS,S*SS),(0,0,0,0))
def finish(mark):
    g=mark.filter(ImageFilter.GaussianBlur(7)); b=Image.new('RGBA',mark.size,(0,0,0,0))
    b=Image.alpha_composite(b,g); b=Image.alpha_composite(b,g); b=Image.alpha_composite(b,mark)
    return b.resize((S,S),Image.LANCZOS)
V=[((36,26),(46,62),(56,90),(64,100)),((64,100),(72,90),(82,62),(92,26))]
Sg=[((86,26),(48,20),(46,58),(64,62)),((64,62),(84,66),(84,102),(46,100))]
def vs_mono():
    mark=canvas(); d=ImageDraw.Draw(mark)
    taper(d, xf(V,0.66,0.66,-7,34), 13)
    taper(d, xf(Sg,0.62,0.62,32,36), 12)
    return finish(mark)
def v_only():
    mark=canvas(); d=ImageDraw.Draw(mark); taper(d, V, 17); return finish(mark)
def s_only():
    mark=canvas(); d=ImageDraw.Draw(mark); taper(d, Sg, 16); return finish(mark)
variants=[('6',vs_mono(),'笔锋VS连字'),('1',v_only(),'笔锋V'),('2',s_only(),'笔锋S')]
for n,im,_ in variants: im.save(f'D:/ESP_Project/voicestick_repo/docs/logo_{n}.png')
# big preview of VS mono on boot bg
big=Image.new('RGBA',(300,300),BG); vs=vs_mono().resize((240,240),Image.LANCZOS)
big.alpha_composite(vs,(30,30)); big.convert('RGB').save('D:/ESP_Project/voicestick_repo/docs/logo_vs_preview.png')
# sheet
tile=200; sheet=Image.new('RGB',(tile*3,tile+8),(10,13,12)); d=ImageDraw.Draw(sheet); lab=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',16)
for idx,(n,im,name) in enumerate(variants):
    bg=Image.new('RGBA',(S,S),BG); comp=Image.alpha_composite(bg,im).resize((160,160),Image.LANCZOS)
    ox=idx*tile+(tile-160)//2; oy=14; sheet.paste(comp,(ox,oy)); lb=f'{n} {name}'; tb=d.textbbox((0,0),lb,font=lab); w=tb[2]-tb[0]
    d.text((idx*tile+(tile-w)//2, oy+162),lb,font=lab,fill=(211,255,112))
sheet=sheet.resize((sheet.width*2,sheet.height*2),Image.LANCZOS); sheet.save('D:/ESP_Project/voicestick_repo/docs/logo_sheet6.png')
print('ok')
