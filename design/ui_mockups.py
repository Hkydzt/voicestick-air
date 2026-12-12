
from PIL import Image, ImageDraw, ImageFont
import os, math

SCALE=3
LW,LH=135,240
W,H=LW*SCALE,LH*SCALE
C={
 'canvas':'#050706','surface1':'#101510','surface2':'#141B13','surface3':'#1A2318',
 'hair':'#26331F','hair2':'#36452C','ink':'#EFF5E6','muted':'#C9D3BB','subtle':'#7F8A75','tertiary':'#6D7865',
 'accent':'#D3FF70','accent_hover':'#E2FF9A','success':'#D3FF70','error':'#FF6A4D','charge':'#FFC742'
}
FONT='C:/Windows/Fonts/msyh.ttc'; FONTB='C:/Windows/Fonts/msyhbd.ttc'
def S(v): return int(round(v*SCALE))
def fnt(size,bold=False): return ImageFont.truetype(FONTB if bold else FONT, S(size))
def rr(d,box,r,fill=None,outline=None,width=1):
    d.rounded_rectangle([S(box[0]),S(box[1]),S(box[2]),S(box[3])], radius=S(r), fill=fill, outline=outline, width=max(1,S(width)))
def text(d,xy,s,size=10,color=None,bold=False,anchor='la',spacing=2):
    d.multiline_text((S(xy[0]),S(xy[1])),s,font=fnt(size,bold),fill=color or C['ink'],anchor=anchor,spacing=S(spacing),align='center')
FONTC={}
def _font(size,bold=False):
    key=(size,bold)
    if key not in FONTC: FONTC[key]=ImageFont.truetype(FONTB if bold else FONT, S(size))
    return FONTC[key]
def textw(d,xy,s,size=10,color=None,bold=False,maxw=120,lineh=None,anchor='la',align='center'):
    color=color or C['ink']; lines=[]
    for para in s.split('\n'):
        cur=''
        for ch in para:
            test=cur+ch
            if cur and d.textlength(test,font=_font(size,bold))>S(maxw):
                lines.append(cur); cur=ch
            else: cur=test
        lines.append(cur)
    y=xy[1]; lh=lineh if lineh else size+3.2
    for line in lines:
        d.text((S(xy[0]),S(y)),line,font=_font(size,bold),fill=color,anchor=anchor,align=align)
        y+=lh
    return y

def frame(title,index):
    img=Image.new('RGB',(W,H),C['canvas']); d=ImageDraw.Draw(img)
    # top bar
    d.rectangle([0,0,W,S(16)],fill=C['canvas'])
    d.ellipse([S(7),S(6),S(11),S(10)],fill=C['success'])
    text(d,(16,3.5),'VoiceStick Air',9,C['ink'],bold=True)
    # battery
    bx,by,bw,bh=W-S(47),S(5),S(16),S(8)
    d.rounded_rectangle([bx,by,bx+bw,by+bh],radius=S(1),outline=C['hair2'],width=S(1))
    d.rectangle([bx+bw+S(1),by+S(2),bx+bw+S(2),by+S(6)],fill=C['hair2'])
    d.rounded_rectangle([bx+S(1),by+S(1),bx+S(1)+S(12),by+bh-S(1)],radius=S(0.5),fill=C['success'])
    text(d,(W-S(29),S(3.5)),'86%',8,C['subtle'],anchor='la')
    d.line([0,S(15.5),W,S(15.5)],fill=C['hair'],width=S(0.6))
    return img,d

def footer(d,s):
    text(d,(LW/2,231),s,8.5,C['subtle'],anchor='ma')

def idle():
    img,d=frame('Idle',1)
    text(d,(4,20),'~37mA',8,C['tertiary'])
    cx,cy=LW/2,102
    d.ellipse([S(cx-33),S(cy-33),S(cx+33),S(cy+33)],outline=C['hair2'],width=S(1.2))
    d.ellipse([S(cx-24),S(cy-24),S(cx+24),S(cy+24)],outline=C['hair'],width=S(0.8))
    d.ellipse([S(cx-3),S(cy-3),S(cx+3),S(cy+3)],fill=C['accent'])
    text(d,(LW/2,152),'待命',20,C['ink'],bold=True,anchor='ma')
    text(d,(LW/2,179),'随时可以说话',9,C['subtle'],anchor='ma')
    footer(d,'单击主键 · 开始说话')
    return img

def listening():
    img,d=frame('Listening',2)
    text(d,(LW/2,24),'正在聆听',14,C['ink'],bold=True,anchor='ma')
    text(d,(LW/2,44),'00:12',9.5,C['subtle'],anchor='ma')
    # waveform
    bars=[7,14,22,30,38,28,18,32,24,14,8]
    cx=LW/2; bw=3; gap=4.2; total=(len(bars)-1)*gap
    for i,h in enumerate(bars):
        x=cx-total/2+i*gap
        col=C['accent'] if i in (3,4,5,7) else C['hair2']
        rr(d,(x-bw/2,108-h/2,x+bw/2,108+h/2),1.5,col)
    textw(d,(LW/2,160),'语音内容会显示在这里',9,C['muted'],maxw=116,lineh=13,anchor='ma')
    footer(d,'单击主键 · 停止录音')
    return img

def thinking():
    img,d=frame('Thinking',3)
    text(d,(LW/2,26),'正在识别',16,C['ink'],bold=True,anchor='ma')
    text(d,(LW/2,47),'请稍候',9,C['subtle'],anchor='ma')
    cx,cy=LW/2,110
    for i,dx in enumerate([-12,0,12]):
        col=C['accent'] if i==1 else C['hair2']
        d.ellipse([S(cx+dx-3),S(cy-3),S(cx+dx+3),S(cy+3)],fill=col)
    text(d,(LW/2,150),'润色中 · 会保留你的原文',9,C['subtle'],anchor='ma')
    footer(d,'摇一摇 · 删除最后一句')
    return img

def confirm():
    img,d=frame('Confirm',4)
    text(d,(LW/2,21),'确认发送',10.5,C['ink'],bold=True,anchor='ma')
    d.rectangle([0,S(31),W,S(31.8)],fill=C['accent'])
    rr(d,(8,39,127,181),6,C['surface1'],C['hair'],0.8)
    draft='今天下午三点开会，讨论下一版 VoiceStick Air 的交互与功耗优化方案。'
    textw(d,(65,47),draft,9.5,C['ink'],maxw=105,lineh=14.5,anchor='ma')
    # buttons
    rr(d,(12,190,64,214),4,C['surface2'],C['hair2'],0.8)
    text(d,(38,196),'取消',10,C['muted'],anchor='ma')
    rr(d,(71,190,123,214),4,C['accent'])
    text(d,(97,196),'发送',10,C['canvas'],bold=True,anchor='ma')
    footer(d,'主键粘贴 · 侧键取消')
    return img

def mouse():
    img,d=frame('Mouse',5)
    text(d,(LW/2,25),'鼠标模式',14,C['ink'],bold=True,anchor='ma')
    cx,cy=LW/2,106
    d.ellipse([S(cx-30),S(cy-30),S(cx+30),S(cy+30)],outline=C['hair2'],width=S(0.8))
    d.line([S(cx-20),S(cy),S(cx-6),S(cy)],fill=C['muted'],width=S(1.2))
    d.line([S(cx+6),S(cy),S(cx+20),S(cy)],fill=C['muted'],width=S(1.2))
    d.line([S(cx),S(cy-20),S(cx),S(cy-6)],fill=C['muted'],width=S(1.2))
    d.line([S(cx),S(cy+6),S(cx),S(cy+20)],fill=C['muted'],width=S(1.2))
    d.ellipse([S(cx-2.5),S(cy-2.5),S(cx+2.5),S(cy+2.5)],fill=C['accent'])
    text(d,(26,146),'单击',8.5,C['subtle'],anchor='ma'); text(d,(26,156),'左键',8,C['tertiary'],anchor='ma')
    text(d,(109,146),'侧键',8.5,C['subtle'],anchor='ma'); text(d,(109,156),'右键',8,C['tertiary'],anchor='ma')
    footer(d,'三击退出 · 长按拖拽')
    return img

def wheel():
    img,d=frame('Wheel',6)
    text(d,(LW/2,24),'滚轮模式',14,C['ink'],bold=True,anchor='ma')
    text(d,(LW/2,44),'倾斜滚动',9,C['subtle'],anchor='ma')
    x=LW/2
    d.line([S(x),S(66),S(x),S(170)],fill=C['hair'],width=S(1.2))
    for y in range(70,171,10): d.line([S(x-3),S(y),S(x+3),S(y)],fill=C['hair2'],width=S(0.6))
    rr(d,(x-4,98,x+4,126),4,C['accent'])
    # chevrons
    d.line([S(x-5),S(78),S(x),S(72),S(x+5),S(78)],fill=C['muted'],width=S(1.2))
    d.line([S(x-5),S(158),S(x),S(164),S(x+5),S(158)],fill=C['muted'],width=S(1.2))
    text(d,(LW/2,181),'松开主键 · 退出',9,C['subtle'],anchor='ma')
    footer(d,'前后倾斜 · 滚动当前输入框')
    return img

def error():
    img,d=frame('Error',7)
    text(d,(LW/2,28),'连接中断',16,C['error'],bold=True,anchor='ma')
    cx,cy=LW/2,108
    d.polygon([(S(cx),S(cy-24)),(S(cx+24),S(cy+16)),(S(cx-24),S(cy+16))],outline=C['error'],width=S(1.5))
    d.line([S(cx),S(cy-10),S(cx),S(cy+4)],fill=C['error'],width=S(1.5))
    d.ellipse([S(cx-1.5),S(cy+9),S(cx+1.5),S(cy+12)],fill=C['error'])
    text(d,(LW/2,152),'请检查设备或重新连接',9,C['subtle'],anchor='ma')
    footer(d,'主键 · 重试')
    return img

def battery():
    img,d=frame('Battery',8)
    text(d,(LW/2,28),'电量不足',15,C['charge'],bold=True,anchor='ma')
    bx,by,bx2,by2=LW/2-30,80,LW/2+30,108
    d.rounded_rectangle([S(bx),S(by),S(bx2),S(by2)],radius=S(4),outline=C['hair2'],width=S(1.2))
    d.rectangle([S(bx2+1),S(by+10),S(bx2+3),S(by2-10)],fill=C['hair2'])
    d.rounded_rectangle([S(bx+2),S(by+2),S(bx+2+8),S(by2-2)],radius=S(2),fill=C['charge'])
    text(d,(LW/2,120),'9% · 充电中',10.5,C['ink'],bold=True,anchor='ma')
    text(d,(LW/2,137),'建议立即充电',8.5,C['subtle'],anchor='ma')
    footer(d,'USB 接入后继续使用')
    return img

screens=[('01  IDLE / 待机',idle),('02  LISTENING / 聆听',listening),('03  THINKING / 识别',thinking),('04  CONFIRM / 确认',confirm),('05  MOUSE / 鼠标',mouse),('06  WHEEL / 滚轮',wheel),('07  ERROR / 错误',error),('08  BATTERY / 电量',battery)]
imgs=[]
for label,fn in screens:
    im=fn(); imgs.append((label,im))

# contact sheet
pad=22; labelh=34
SW=4*W+5*pad; SH=2*(H+labelh)+3*pad+72
sheet=Image.new('RGB',(SW,SH),'#050506'); sd=ImageDraw.Draw(sheet)
sd.text((pad, 10), 'VOICESTICK AIR — OBSIDIAN UI SYSTEM / 135×240', font=fnt(10,True), fill=C['ink'])
sd.text((pad, 42), 'Dark · single accent · low-refresh design language', font=fnt(7.5), fill=C['subtle'])
for i,(label,im) in enumerate(imgs):
    r=i//4; c=i%4
    x=pad+c*(W+pad); y=68+r*(H+labelh+pad)
    sheet.paste(im,(x,y))
    sd.rectangle([x,y,x+W,y+H],outline=C['hair2'],width=2)
    sd.text((x+2,y+H+5), label, font=fnt(10,True), fill=C['muted'])
os.makedirs('design/ui-mockups',exist_ok=True)
os.makedirs('design/ui-mockups/screens',exist_ok=True)
names=['01-idle','02-listening','03-thinking','04-confirm','05-mouse','06-wheel','07-error','08-battery']
for (label,im),name in zip(imgs,names):
    im.resize((LW,LH),Image.LANCZOS).save(f'design/ui-mockups/screens/{name}.png')
out='design/ui-mockups/obsidian-ui-sheet.png'
sheet.save(out)
print(out, sheet.size)
