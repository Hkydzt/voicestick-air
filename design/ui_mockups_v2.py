
from PIL import Image, ImageDraw, ImageFont
import os
SCALE=3; LW,LH=135,240; W,H=LW*SCALE,LH*SCALE
C={'bg_top':'#0A0F0B','bg_bottom':'#040605','panel':'#0D120D','panel2':'#121A11',
   'line':'#1E2A1B','line2':'#2C3A25','text':'#EFF5E6','muted':'#A8B49D','dim':'#7F8A75','faint':'#5E6B54',
   'accent':'#D3FF70','accent_dim':'#6F8B3A','error':'#FF6A4D','charge':'#FFC742'}
FONT='C:/Windows/Fonts/msyh.ttc'; FONTB='C:/Windows/Fonts/msyhbd.ttc'
FC={}
def S(v): return int(round(v*SCALE))
def font(size,bold=False):
 k=(size,bold)
 if k not in FC: FC[k]=ImageFont.truetype(FONTB if bold else FONT,S(size))
 return FC[k]
def text(d,xy,s,size=10,color=None,bold=False,anchor='la'):
 d.text((S(xy[0]),S(xy[1])),s,font=font(size,bold),fill=color or C['text'],anchor=anchor)
def tw(d,xy,s,size=9,color=None,bold=False,maxw=105,lineh=None,anchor='ma'):
 color=color or C['muted']; lines=[]
 for para in s.split('\n'):
  cur=''
  for ch in para:
   test=cur+ch
   if cur and d.textlength(test,font=font(size,bold))>S(maxw): lines.append(cur);cur=ch
   else: cur=test
  lines.append(cur)
 y=xy[1]; lh=lineh or size+3
 for ln in lines: d.text((S(xy[0]),S(y)),ln,font=font(size,bold),fill=color,anchor=anchor); y+=lh
def bg():
 img=Image.new('RGB',(W,H),C['bg_bottom']); d=ImageDraw.Draw(img)
 for y in range(H):
  t=y/max(1,H-1)
  # interpolate top->bottom
  c0=tuple(int(C['bg_top'][i:i+2],16) for i in (1,3,5)); c1=tuple(int(C['bg_bottom'][i:i+2],16) for i in (1,3,5))
  col=tuple(int(c0[j]+(c1[j]-c0[j])*t) for j in range(3))
  d.line([0,y,W,y],fill=col)
 return img,d
def shell(title,index,eyebrow,eyecolor=None):
 img,d=bg()
 # subtle inner frame
 d.rounded_rectangle([S(2),S(2),W-S(2),H-S(2)],radius=S(6),outline=C['line'],width=S(0.6))
 # top bar
 d.ellipse([S(8),S(10),S(11),S(13)],fill=C['accent'])
 text(d,(15,7.5),'VS AIR',7.5,C['text'],bold=True)
 # battery right
 bx,by=W-S(38),S(9); bw,bh=S(12),S(6)
 d.rounded_rectangle([bx,by,bx+bw,by+bh],radius=S(1),outline=C['line2'],width=S(0.6))
 d.rectangle([bx+bw+S(1),by+S(2),bx+bw+S(2),by+S(4)],fill=C['line2'])
 d.rectangle([bx+S(1),by+S(1),bx+bw-S(4),by+bh-S(1)],fill=C['accent'])
 text(d,(W-S(23),S(7.5)),'86%',7,C['dim'])
 # WiFi group at the same optical centre as battery/BLE dot
 for i,h in enumerate([3,5,7]):
  wx=LW-58+i*3; wy=7+7-h
  d.rectangle([S(wx),S(wy),S(wx+2),S(wy+h)],fill=C['dim'])
 d.line([S(4),S(21),W-S(4),S(21)],fill=C['line'],width=S(0.6))
 # eyebrow
 text(d,(9,28),eyebrow,7,eyecolor or C['dim'],bold=True)
 return img,d
def footer(d,s):
 d.line([S(4),S(219),W-S(4),S(219)],fill=C['line'],width=S(0.6))
 text(d,(LW/2,226),s,7.5,C['dim'],anchor='ma')
def idle():
 img,d=shell('Idle',1,'READY')
 # vertical accent bar next to title
 d.rectangle([S(9),S(40),S(11),S(64)],fill=C['accent'])
 text(d,(16,39),'待命',19,C['text'],bold=True)
 text(d,(16,64),'VoiceStick Air',8,C['dim'])
 # instrument ring with tick marks
 cx,cy=LW/2,118
 d.ellipse([S(cx-27),S(cy-27),S(cx+27),S(cy+27)],outline=C['line2'],width=S(0.9))
 for ang in range(0,360,45):
  import math
  a=math.radians(ang); r1=30; r2=33
  d.line([S(cx+math.cos(a)*r1),S(cy+math.sin(a)*r1),S(cx+math.cos(a)*r2),S(cy+math.sin(a)*r2)],fill=C['line2'],width=S(0.6))
 d.ellipse([S(cx-2),S(cy-2),S(cx+2),S(cy+2)],fill=C['accent'])
 # power small bottom right above footer
 text(d,(W-S(9),S(201)),'~37mA',7,C['faint'],anchor='ra')
 footer(d,'单击主键 · 开始说话')
 return img
def listening():
 img,d=shell('Listening',2,'LISTENING')
 text(d,(9,39),'正在聆听',16,C['text'],bold=True)
 text(d,(W-S(9),40),'00:12',10,C['muted'],anchor='ra')
 # capsule waveform
 d.rounded_rectangle([S(14),S(82),W-S(14),S(130)],radius=S(8),outline=C['line2'],width=S(0.7))
 bars=[5,9,14,20,27,22,15,24,18,12,7]
 cx=LW/2; gap=4.0; bw=2.2
 for i,h in enumerate(bars):
  x=cx-(len(bars)-1)*gap/2+i*gap
  col=C['accent'] if i in (3,4,5,7) else C['accent_dim']
  d.rounded_rectangle([S(x-bw/2),S(106-h/2),S(x+bw/2),S(106+h/2)],radius=S(1),fill=col)
 text(d,(9,146),'语音内容会显示在这里',9,C['muted'])
 # subtle 2-line rules
 d.line([S(9),S(164),W-S(9),S(164)],fill=C['line'],width=S(0.5))
 d.line([S(9),S(170),W-S(9),S(170)],fill=C['line'],width=S(0.5))
 footer(d,'单击主键 · 停止录音')
 return img
def thinking():
 img,d=shell('Thinking',3,'THINKING')
 text(d,(9,39),'正在识别',16,C['text'],bold=True)
 text(d,(9,62),'请稍候',8.5,C['dim'])
 # minimal 3 bars
 cy=105
 for i,x in enumerate([52,63,74]):
  col=C['accent'] if i==1 else C['line2']
  d.rounded_rectangle([S(x),S(cy-1.2),S(x+8),S(cy+1.2)],radius=S(1),fill=col)
 text(d,(9,139),'润色中，会保留你的原文',8.5,C['muted'])
 footer(d,'摇一摇 · 删除最后一句')
 return img
def confirm():
 img,d=shell('Confirm',4,'CONFIRM')
 # card
 d.rounded_rectangle([S(7),S(38),W-S(7),S(178)],radius=S(6),fill=C['panel'],outline=C['line2'],width=S(0.7))
 d.rectangle([S(7),S(38),W-S(7),S(39.5)],fill=C['accent'])
 text(d,(13,44),'DRAFT',6.5,C['dim'])
 tw(d,(LW/2,54),'今天下午三点开会，讨论下一版 VoiceStick Air 的交互与功耗优化方案。',8.8,C['text'],maxw=105,lineh=12.5,anchor='ma')
 # buttons inside card bottom
 d.rounded_rectangle([S(12),S(153),S(64),S(171)],radius=S(3),fill=C['panel2'],outline=C['line2'],width=S(0.6))
 text(d,(38,157),'取消',8,C['muted'],anchor='ma')
 d.rounded_rectangle([S(70),S(153),S(122),S(171)],radius=S(3),fill=C['accent'])
 text(d,(96,157),'发送',8,C['bg_bottom'],bold=True,anchor='ma')
 footer(d,'主键粘贴 · 侧键取消')
 return img
def mouse():
 img,d=shell('Mouse',5,'POINTER')
 text(d,(9,39),'鼠标模式',15,C['text'],bold=True)
 cx,cy=LW/2,112
 d.ellipse([S(cx-26),S(cy-26),S(cx+26),S(cy+26)],outline=C['line2'],width=S(0.8))
 for dx,dy in [(-18,0),(18,0),(0,-18),(0,18)]:
  d.line([S(cx+dx*0.4),S(cy+dy*0.4),S(cx+dx*0.8),S(cy+dy*0.8)],fill=C['muted'],width=S(0.8))
 d.ellipse([S(cx-1.8),S(cy-1.8),S(cx+1.8),S(cy+1.8)],fill=C['accent'])
 text(d,(24,163),'单击 · 左键',7.5,C['dim'],anchor='ma')
 text(d,(111,163),'侧键 · 右键',7.5,C['dim'],anchor='ma')
 footer(d,'三击退出 · 长按拖拽')
 return img
def wheel():
 img,d=shell('Wheel',6,'WHEEL')
 text(d,(9,39),'滚轮模式',15,C['text'],bold=True)
 text(d,(9,60),'倾斜滚动',8,C['dim'])
 x=LW/2
 d.line([S(x),S(76),S(x),S(174)],fill=C['line'],width=S(1))
 for y in range(80,175,10): d.line([S(x-2.5),S(y),S(x+2.5),S(y)],fill=C['line2'],width=S(0.5))
 d.rounded_rectangle([S(x-3.5),S(106),S(x+3.5),S(136)],radius=S(3.5),fill=C['accent'])
 # chevrons
 d.line([S(x-4),S(86),S(x),S(81),S(x+4),S(86)],fill=C['muted'],width=S(0.8))
 d.line([S(x-4),S(164),S(x),S(169),S(x+4),S(164)],fill=C['muted'],width=S(0.8))
 text(d,(LW/2,184),'松开主键 · 退出',8,C['dim'],anchor='ma')
 footer(d,'前后倾斜 · 滚动当前输入框')
 return img
def error():
 img,d=shell('Error',7,'ERROR',C['error'])
 d.rectangle([S(9),S(39),S(11),S(70)],fill=C['error'])
 text(d,(17,39),'连接中断',16,C['error'],bold=True)
 text(d,(17,63),'ERROR 04',6.5,C['faint'])
 text(d,(9,96),'请检查设备或重新连接',9,C['muted'])
 text(d,(9,116),'设备未响应，确认电源与蓝牙范围。',8,C['dim'])
 footer(d,'主键 · 重试')
 return img
def battery():
 img,d=shell('Battery',8,'POWER',C['charge'])
 text(d,(9,39),'9%',24,C['text'],bold=True)
 text(d,(9,71),'CHARGING',7,C['charge'],bold=True)
 # thin battery icon
 bx,by,bx2,by2=LW-58,99,LW-8,128
 d.rounded_rectangle([S(bx),S(by),S(bx2),S(by2)],radius=S(3),outline=C['line2'],width=S(0.8))
 d.rectangle([S(bx2+1),S(by+7),S(bx2+3),S(by2-7)],fill=C['line2'])
 d.rounded_rectangle([S(bx+2),S(by+2),S(bx+10),S(by2-2)],radius=S(1.5),fill=C['charge'])
 text(d,(9,146),'建议立即充电',8.5,C['muted'])
 text(d,(9,161),'避免进入深睡',8,C['dim'])
 footer(d,'USB 接入后继续使用')
 return img

screens=[('01 IDLE / 待机',idle),('02 LISTENING / 聆听',listening),('03 THINKING / 识别',thinking),('04 CONFIRM / 确认',confirm),('05 MOUSE / 鼠标',mouse),('06 WHEEL / 滚轮',wheel),('07 ERROR / 错误',error),('08 BATTERY / 电量',battery)]
imgs=[]
for label,fn in screens:
 im=fn(); imgs.append((label,im))
pad=22; labelh=30; top=58
SW=4*W+5*pad; SH=2*(H+labelh)+3*pad+top
sheet=Image.new('RGB',(SW,SH),'#030504'); sd=ImageDraw.Draw(sheet)
sd.text((pad,12),'VOICESTICK AIR — OBSIDIAN UI / V2',font=font(10,True),fill=C['text'])
for i,(label,im) in enumerate(imgs):
 r=i//4; c=i%4; x=pad+c*(W+pad); y=54+r*(H+labelh+pad)
 sheet.paste(im,(x,y)); sd.rectangle([x,y,x+W,y+H],outline=C['line2'],width=2)
 sd.text((x+2,y+H+4),label,font=font(8,True),fill=C['muted'])
os.makedirs('design/ui-mockups',exist_ok=True); os.makedirs('design/ui-mockups/screens-v2',exist_ok=True)
for (label,im),name in zip(imgs,['01-idle','02-listening','03-thinking','04-confirm','05-mouse','06-wheel','07-error','08-battery']):
 im.resize((LW,LH),Image.LANCZOS).save(f'design/ui-mockups/screens-v2/{name}.png')
out='design/ui-mockups/obsidian-ui-v2-sheet.png'; sheet.save(out); print(out,sheet.size)
