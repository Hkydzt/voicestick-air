
import math
from PIL import Image, ImageDraw, ImageFont
FONT=r"D:\ESP_Project\voicestick_repo\firmware\managed_components\lvgl__lvgl\tests\src\test_files\fonts\noto\NotoSansSC-Regular.ttf"
def f(s): return ImageFont.truetype(FONT,s)
W,H=1240,880
img=Image.new("RGB",(W,H),(250,251,252)); d=ImageDraw.Draw(img)
INK=(35,40,48); MUT=(110,120,132); ACC=(231,76,60); GRN=(34,160,90); BLU=(47,125,209); PANEL=(240,244,248)
def text(x,y,s,font,fill=INK,anchor="la"): d.text((x,y),s,font=font,fill=fill,anchor=anchor)
def panel(a,b,c,e): d.rounded_rectangle([a,b,c,e],radius=16,fill=PANEL,outline=(214,220,228),width=2)
def device(cx,cy,w,h,angle=0):
    th=math.radians(angle); ca,sa=math.cos(th),math.sin(th)
    def rot(dx,dy): return (cx+dx*ca-dy*sa, cy+dx*sa+dy*ca)
    pts=[rot(-w/2,-h/2),rot(w/2,-h/2),rot(w/2,h/2),rot(-w/2,h/2)]
    d.polygon(pts,fill=(43,47,54))
    scx,scy=rot(0,-h*0.30); r=w*0.28
    d.ellipse([scx-r,scy-r,scx+r,scy+r],fill=(111,209,255))
def arrow(p0,p1,color,width=5,head=13):
    d.line([p0,p1],fill=color,width=width)
    ang=math.atan2(p1[1]-p0[1],p1[0]-p0[0])
    for s in (1,-1):
        a=ang+math.pi+s*0.5
        d.line([p1,(p1[0]+head*math.cos(a),p1[1]+head*math.sin(a))],fill=color,width=width)

text(40,24,"这组读数 ax≈0, ay≈+0.99, az≈0 对应什么姿态？",f(36))
text(42,72,"加速度计静止时，会在“朝上的那根轴”读到 +1g。所以 ay≈+1 → 设备 +Y 轴竖直朝上 = 正立握持。",f(20),MUT)

# Panel A: device axes
panel(40,110,610,500)
text(64,128,"① 设备坐标轴（三轴方向）",f(24))
device(300,330,70,190,0)
# X right, Y up, Z out
arrow((300,330),(440,330),ACC,6); text(446,322,"+X（左右）",f(20),ACC)
arrow((300,330),(300,180),GRN,6); text(250,170,"+Y（长轴/上下）",f(20),GRN)
arrow((300,330),(360,395),BLU,6); text(366,398,"+Z（垂直屏幕向外/前后）",f(20),BLU)
text(300,470,"屏幕面朝你时：X=横、Y=竖、Z=朝你",f(18),MUT,"ms")

# Panel B: reading meaning
panel(630,110,1200,500)
text(654,128,"② 这组读数的含义",f(24))
text(660,178,"ax = +0.01   ≈ 0",f(22)); text(660,214,"ay = +0.99   ≈ +1g  ← 重力几乎全在这",f(22),GRN)
text(660,250,"az = +0.02   ≈ 0",f(22))
text(660,300,"结论：+Y 轴竖直朝上，",f(22))
text(660,332,"设备处于“正立”姿态（长轴竖向）。",f(22))
# small upright device (bottom-right), gravity along -Y
device(1085,405,42,115,0)
arrow((1085,338),(1085,286),ACC,5); text(1096,282,"重力 -Y",f(17),ACC)
text(930,455,"读数 +Y ≈ +1g",f(18),MUT)

# Bottom: direction -> which value changes
panel(40,520,1200,840)
text(64,536,"③ 倾斜时哪个数值会变（正立为基准）",f(24))
rows=[
 ("左倾 / 右倾", "ax 明显变化（往一侧变负、另一侧变正），ay 略降", ACC),
 ("前倾 / 后倾", "az 明显变化（顶朝远离你/朝向你），ay 略降", BLU),
 ("正立（不动）", "ay≈+1，ax≈0，az≈0", GRN),
]
yy=590
for name,desc,col in rows:
    text(80,yy,name,f(23),col); text(320,yy,desc,f(21),INK); yy+=52
text(64,yy+6,"提示：你现在看到的 dX=+0.56 dY=+0.94 dZ=-0.62 很大，是因为程序的“静止基线”是在另一个姿态（约 bx≈-0.55,bz≈+0.64）下采的。",f(19),MUT)
text(64,yy+38,"判断姿态请看 ax/ay/az。想看准 dX/dY/dZ：把设备摆成正立，重新启动监视器，让它在正立时重新采基线。",f(19),MUT)
img.save(r"D:\ESP_Project\voicestick_repo\docs\tilt-reading.png")
print("saved docs/tilt-reading.png",img.size)
