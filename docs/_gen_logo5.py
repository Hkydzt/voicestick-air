import math
from PIL import Image, ImageDraw, ImageFilter, ImageFont
TOP=(236,255,184); BOT=(150,196,70); BG=(5,7,6,255); TEXT=(239,245,230)
SS=4; S=128
def sc(v): return int(round(v*SS))
def lerp(a,b,t): return tuple(int(a[i]+(b[i]-a[i])*t) for i in range(3))
def cubic(p0,c1,c2,p3,t):
    mt=1-t
    x=mt**3*p0[0]+3*mt*mt*t*c1[0]+3*mt*t*t*c2[0]+t**3*p3[0]
    y=mt**3*p0[1]+3*mt*mt*t*c1[1]+3*mt*t*t*c2[1]+t**3*p3[1]
    return (x,y)
def bez_path(segs,n=260):
    pts=[]
    for si,(p0,c1,c2,p3) in enumerate(segs):
        for i in range(n+1):
            if si>0 and i==0: continue
            pts.append(cubic(p0,c1,c2,p3,i/n))
    return pts
def resample(pts,step=0.6):
    out=[pts[0]]; acc=0
    for i in range(1,len(pts)):
        ax,ay=pts[i-1]; bx,by=pts[i]; d=math.hypot(bx-ax,by-ay)
        if d==0: continue
        n=max(1,int(d/step))
        for k in range(1,n+1):
            out.append((ax+(bx-ax)*k/n, ay+(by-ay)*k/n))
    return out
def draw_taper(d,pts,wmax,grad=True,wiggle=0.0,wfreq=3.0):
    pts=resample(pts,0.5)
    # arclength
    L=[0]
    for i in range(1,len(pts)):
        L.append(L[-1]+math.hypot(pts[i][0]-pts[i-1][0],pts[i][1]-pts[i-1][1]))
    total=L[-1] if L[-1]>0 else 1
    for i,p in enumerate(pts):
        t=L[i]/total
        w=wmax*(math.sin(math.pi*t)**0.55)
        w=max(0.6,w)
        x,y=p
        if wiggle and 0<t<1:
            # normal offset wiggle for signal look
            if i+1<len(pts):
                dx=pts[i+1][0]-p[0]; dy=pts[i+1][1]-p[1]; dl=math.hypot(dx,dy) or 1
                nx,ny=-dy/dl,dx/dl
            else: nx,ny=0,0
            off=wiggle*math.sin(wfreq*math.pi*t)
            x+=nx*off; y+=ny*off
        col=lerp(TOP,BOT,t) if grad else TOP
        r=w/2
        d.ellipse([sc(x-r),sc(y-r),sc(x+r),sc(y+r)],fill=col+(255,))
def compose(mark):
    # glow
    glow=mark.filter(ImageFilter.GaussianBlur(7))
    base=Image.new('RGBA',mark.size,(0,0,0,0))
    base=Image.alpha_composite(base,glow)
    base=Image.alpha_composite(base,glow)
    base=Image.alpha_composite(base,mark)
    return base
def canvas(): return Image.new('RGBA',(S*SS,S*SS),(0,0,0,0))
def finish(mark): return compose(mark).resize((S,S),Image.LANCZOS)

# 1 calligraphic V
def v_V():
    mark=canvas(); d=ImageDraw.Draw(mark)
    segs=[((36,26),(46,62),(56,90),(64,100)), ((64,100),(72,90),(82,62),(92,26))]
    pts=bez_path(segs); draw_taper(d,pts,17,True); 
    return finish(mark)
# 2 signal S (calligraphic)
def v_S():
    mark=canvas(); d=ImageDraw.Draw(mark)
    segs=[((86,26),(48,20),(46,58),(64,62)), ((64,62),(84,66),(84,102),(46,100))]
    pts=bez_path(segs); draw_taper(d,pts,16,True)
    return finish(mark)
# 3 wavy signal V
def v_waveV():
    mark=canvas(); d=ImageDraw.Draw(mark)
    segs=[((34,28),(46,62),(56,88),(64,100)), ((64,100),(72,88),(82,62),(94,28))]
    pts=bez_path(segs); draw_taper(d,pts,13,True,wiggle=1.7,wfreq=7.0)
    return finish(mark)
# 4 VS ligature: V then right stroke continues into S
def v_lig():
    mark=canvas(); d=ImageDraw.Draw(mark)
    segs=[((30,26),(42,60),(52,90),(62,100)),      # V left
          ((62,100),(72,90),(80,66),(86,40)),      # V right up
          ((86,40),(74,30),(58,40),(64,58)),       # into S top
          ((64,58),(72,76),(84,86),(70,100))]      # S bottom
    pts=bez_path(segs); draw_taper(d,pts,13,True)
    return finish(mark)
# 5 wordmark refined (text with gradient tint + wave)  -- use text fill solid for crispness
def v_word():
    mark=canvas(); d=ImageDraw.Draw(mark)
    f1=ImageFont.truetype('C:/Windows/Fonts/ARIALN.TTF',int(18*SS))
    f2=ImageFont.truetype('C:/Windows/Fonts/ARIALNB.TTF',int(34*SS))
    def spaced(cx,cy,text,font,color,spacing):
        sp=spacing*SS; ws=[d.textlength(ch,font=font) for ch in text]; tot=sum(ws)+sp*(len(text)-1); x=cx*SS-tot/2; asc,desc=font.getmetrics()
        for ch,w in zip(text,ws): d.text((x,cy*SS-(asc+desc)/2),ch,font=font,fill=color+(255,)); x+=w+sp
    spaced(64,40,'VOICE',f1,TEXT,6)
    spaced(64,66,'STICK',f2,(211,255,112),2)
    segs=[((34,90),(54,84),(74,96),(94,90))]
    pts=bez_path(segs); draw_taper(d,pts,3,False,wiggle=0.0)
    return finish(mark)

variants=[('1',v_V(),'笔锋V'),('2',v_S(),'笔锋S'),('3',v_waveV(),'信号波V'),('4',v_lig(),'VS连字'),('5',v_word(),'字标')]
for n,im,_ in variants: im.save(f'D:/ESP_Project/voicestick_repo/docs/logo_{n}.png')
# sheet
cols=3; rows=2; tile=180
sheet=Image.new('RGB',(tile*cols,tile*rows+8),(10,13,12)); d=ImageDraw.Draw(sheet)
lab=ImageFont.truetype('C:/Windows/Fonts/arialbd.ttf',16)
for idx,(n,im,name) in enumerate(variants):
    bg=Image.new('RGBA',(S,S),BG); comp=Image.alpha_composite(bg,im).resize((150,150),Image.LANCZOS)
    r=idx//cols; c=idx%cols; ox=c*tile+(tile-150)//2; oy=r*tile+14; sheet.paste(comp,(ox,oy))
    lb=f'{n}  {name}'; tb=d.textbbox((0,0),lb,font=lab); w=tb[2]-tb[0]
    d.text((c*tile+(tile-w)//2, oy+152),lb,font=lab,fill=(211,255,112))
sheet=sheet.resize((sheet.width*2,sheet.height*2),Image.LANCZOS); sheet.save('D:/ESP_Project/voicestick_repo/docs/logo_sheet5.png')
print('ok')
