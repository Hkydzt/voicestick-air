
import math
from PIL import Image, ImageDraw, ImageFont

FONT = r"D:\ESP_Project\voicestick_repo\firmware\managed_components\lvgl__lvgl\tests\src\test_files\fonts\noto\NotoSansSC-Regular.ttf"
def f(sz): return ImageFont.truetype(FONT, sz)

W,H=1240,900
img=Image.new("RGB",(W,H),(250,251,252))
d=ImageDraw.Draw(img)

BG=(250,251,252); PANEL=(240,244,248); INK=(35,40,48); MUT=(110,120,132)
BODY=(43,47,54); SCREEN=(111,209,255); ACC=(231,76,60); ACC2=(47,125,209); GREEN=(34,160,90)

def text(x,y,s,font,fill=INK,anchor="la"):
    d.text((x,y),s,font=font,fill=fill,anchor=anchor)

def device(cx,cy,w,h,angle,body=BODY,screen=SCREEN):
    th=math.radians(angle)
    ca,sa=math.cos(th),math.sin(th)
    def rot(dx,dy):
        return (cx+dx*ca-dy*sa, cy+dx*sa+dy*ca)
    pts=[rot(-w/2,-h/2),rot(w/2,-h/2),rot(w/2,h/2),rot(-w/2,h/2)]
    d.polygon(pts, fill=body)
    # screen near top
    scx,scy=rot(0,-h*0.30)
    r=w*0.28
    d.ellipse([scx-r,scy-r,scx+r,scy+r], fill=screen)
    # bottom speaker line
    lx1,ly1=rot(-w*0.18,h*0.38); lx2,ly2=rot(w*0.18,h*0.38)
    d.line([lx1,ly1,lx2,ly2], fill=(150,156,164), width=max(2,int(w*0.05)))

def arrow(p0,p1,color,width=5,head=14):
    d.line([p0,p1], fill=color, width=width)
    ang=math.atan2(p1[1]-p0[1], p1[0]-p0[0])
    for s in (+1,-1):
        a=ang+math.pi+s*0.5
        x=p1[0]+head*math.cos(a); y=p1[1]+head*math.sin(a)
        d.line([p1,(x,y)], fill=color, width=width)

def panel(x1,y1,x2,y2):
    d.rounded_rectangle([x1,y1,x2,y2], radius=16, fill=PANEL, outline=(214,220,228), width=2)

def arrowhead(cx,cy,angle_deg,color,size=16):
    a=math.radians(angle_deg)
    p0=(cx,cy)
    p1=(cx+size*math.cos(a), cy+size*math.sin(a))
    p2=(cx+size*math.cos(a+0.6), cy+size*math.sin(a+0.6))
    p3=(cx+size*math.cos(a-0.6), cy+size*math.sin(a-0.6))
    d.polygon([p1,p2,p3], fill=color)

# Title
text(40,26,"VoiceStick 姿态手势示意图", f(38))
text(42,78,"把设备当成“顶在上、底在下”的小棒；加速度计感知它相对重力的倾斜方向", f(21), MUT)

# Panel A: left/right (roll)
panel(40,120,600,470)
text(64,138,"① 左右侧歪  →  左倾 / 右倾（滚转 Roll）", f(24))
device(170,320,66,160,-22)
device(330,315,66,160,0)
device(490,320,66,160,22)
text(170,410,"左倾（顶端向左倒）", f(21), INK, "mm")
text(330,412,"直立", f(21), MUT, "mm")
text(490,410,"右倾（顶端向右倒）", f(21), INK, "mm")
# curved arrows
arrow((150,235),(105,300),ACC,6); arrow((510,235),(555,300),ACC,6)
text(330,445,"像“歪头”：往左肩倒=左倾，往右肩倒=右倾", f(19), MUT, "ms")

# Panel B: forward/back (pitch)
panel(640,120,1200,470)
text(664,138,"② 前后点头  →  前倾 / 后倾（俯仰 Pitch）", f(24))
# side views: user at left
text(664,190,"（侧视图：你站在设备左侧看它）", f(19), MUT)
device(770,320,28,160,-22)
device(920,315,28,160,0)
device(1070,320,28,160,22)
text(770,410,"后倾（顶朝向你≈左）", f(20), INK, "mm")
text(920,412,"直立", f(21), MUT, "mm")
text(1070,410,"前倾（顶远离你≈右）", f(20), INK, "mm")
arrow((800,235),(745,300),ACC2,6); arrow((1040,235),(1095,300),ACC2,6)
text(920,445,"像“点头”：顶朝远离你=前倾，顶朝向你=后倾", f(19), MUT, "ms")

# Bottom explanation
d.rounded_rectangle([40,500,1200,860], radius=16, fill=(255,255,255), outline=(214,220,228), width=2)
text(64,518,"怎么才能“稳定触发”？（客户端判定规则）", f(24))
lines=[
 ("• 倾角够大：左右或前后分量 ≥ 0.45g（大约 27°）——要明显歪过去，不是轻轻一晃", INK),
 ("• 保持够久：连续稳定保持约 0.35 秒才触发（防止拿设备、按按键时的抖动误触）", INK),
 ("• 回正才复位：触发一次后，要基本恢复到水平，下一次才会再触发", INK),
 ("• 按键后静默：按/松按键后约 0.9 秒内忽略倾斜，避免“取消后又被倾斜恢复”", INK),
]
yy=560
for s,c in lines:
    text(72,yy,s,f(21),c); yy+=40
text(64,yy+6,"内部量：左右倾斜 → ax，前后倾斜 → ay。若你实测方向和上面反了（左右↔前后 或 正负颠倒），告诉我，我立刻对调。", f(21), ACC)
yy+=52
text(64,yy,"小技巧：先做一次“先把设备明显歪到一个方向并保持半秒、再放平”，最容易命中；轻晃/短促动作不会触发。", f(20), GREEN)

img.save(r"D:\ESP_Project\voicestick_repo\docs\tilt-diagram.png")
print("saved docs/tilt-diagram.png", img.size)
