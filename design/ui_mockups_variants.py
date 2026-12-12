
import runpy, os
g=runpy.run_path('design/ui_mockups_v2.py')
C=g['C']; shell=g['shell']; footer=g['footer']; text=g['text']; tw=g['tw']; font=g['font']; bg=g['bg']; LW=g['LW']; LH=g['LH']; W=g['W']; H=g['H']; S=g['S']
print('VAR START', LW, LH)
from PIL import Image, ImageDraw

def boot():
    img,d=bg()
    cx,cy=LW/2,105
    d.ellipse([S(cx-31),S(cy-31),S(cx+31),S(cy+31)],outline=C['accent'],width=S(1.2))
    d.ellipse([S(cx-23),S(cy-23),S(cx+23),S(cy+23)],outline=C['line2'],width=S(0.7))
    d.ellipse([S(cx-2),S(cy-2),S(cx+2),S(cy+2)],fill=C['accent'])
    text(d,(LW/2,154),'VOICESTICK AIR',8,C['text'],bold=True,anchor='ma')
    text(d,(LW/2,166),'BOOT / 0.6.44',6,C['dim'],anchor='ma')
    return img

def unpaired():
    img,d=shell('Unpaired',2,'NOT CONNECTED')
    text(d,(9,40),'未连接',16,C['text'],bold=True)
    text(d,(9,63),'按住主键 · 打开配对',8.5,C['muted'])
    # minimal bluetooth glyph
    cx,cy=LW/2,116
    d.line([S(cx),S(cy-16),S(cx),S(cy+16)],fill=C['accent'],width=S(1))
    d.line([S(cx-9),S(cy-9),S(cx+7),S(cy+8),S(cx),S(cy+16)],fill=C['accent'],width=S(1))
    d.line([S(cx-9),S(cy+9),S(cx+7),S(cy-8),S(cx),S(cy-16)],fill=C['accent'],width=S(1))
    footer(d,'等待连接 · VS-XXXX')
    return img

def pairing():
    img,d=shell('Pairing',3,'PAIRING')
    text(d,(9,40),'配对模式',16,C['text'],bold=True)
    text(d,(9,63),'在桌面端选择设备',8.5,C['muted'])
    # three pulsing arcs
    cx,cy=LW/2,111
    for r,op in [(12,C['accent']),(22,C['accent_dim']),(32,C['line2'])]:
        d.arc([S(cx-r),S(cy-r),S(cx+r),S(cy+r)],200,340,fill=op,width=S(1.1))
    d.ellipse([S(cx-2),S(cy-2),S(cx+2),S(cy+2)],fill=C['accent'])
    footer(d,'VS-XXXX 可被发现')
    return img

def refining():
    img,d=shell('Refining',4,'REFINING')
    text(d,(9,40),'润色中',16,C['text'],bold=True)
    text(d,(9,63),'保留原文语义，只做去重与顺句',8.5,C['muted'])
    cy=107
    for i,x in enumerate([52,63,74]):
        col=C['accent'] if i==1 else C['line2']
        d.rounded_rectangle([S(x),S(cy-1.2),S(x+8),S(cy+1.2)],radius=S(1),fill=col)
    text(d,(9,142),'完成后会进入确认',8.5,C['dim'])
    footer(d,'摇一摇 · 删除最后一句')
    return img

def confirm_countdown():
    img,d=shell('Countdown',5,'CONFIRM · 3s')
    d.rounded_rectangle([S(7),S(38),W-S(7),S(178)],radius=S(6),fill=C['panel'],outline=C['line2'],width=S(0.7))
    d.rectangle([S(7),S(38),W-S(7),S(39.5)],fill=C['accent'])
    d.rectangle([S(7),S(39.5),S(7+ (W-S(14))*0.62),S(41)],fill=C['accent'])
    text(d,(13,45),'DRAFT',6.5,C['dim'])
    tw(d,(LW/2,55),'今天下午三点开会，讨论下一版 VoiceStick Air 的交互与功耗优化方案。',8.8,C['text'],maxw=105,lineh=12.5,anchor='ma')
    text(d,(LW/2,140),'自动发送 3s',7.5,C['accent'],anchor='ma')
    d.rounded_rectangle([S(12),S(153),S(64),S(171)],radius=S(3),fill=C['panel2'],outline=C['line2'],width=S(0.6))
    text(d,(38,157),'取消',8,C['muted'],anchor='ma')
    d.rounded_rectangle([S(70),S(153),S(122),S(171)],radius=S(3),fill=C['accent'])
    text(d,(96,157),'发送',8,C['bg_bottom'],bold=True,anchor='ma')
    footer(d,'主键暂停 · 侧键取消')
    return img

def paste_failure():
    img,d=shell('Paste failure',6,'PASTE FAILED',C['error'])
    d.rounded_rectangle([S(7),S(38),W-S(7),S(184)],radius=S(6),fill=C['panel'],outline=C['error'],width=S(0.7))
    text(d,(13,45),'草稿已保留',8.5,C['text'],bold=True)
    tw(d,(LW/2,60),'无法定位原输入框，请点“在此粘贴”。',8.5,C['muted'],maxw=105,lineh=12.5,anchor='ma')
    d.rounded_rectangle([S(12),S(158),S(67),S(176)],radius=S(3),fill=C['panel2'],outline=C['line2'],width=S(0.6))
    text(d,(39,162),'取消',8,C['muted'],anchor='ma')
    d.rounded_rectangle([S(73),S(158),S(122),S(176)],radius=S(3),fill=C['accent'])
    text(d,(97,162),'在此粘贴',7.5,C['bg_bottom'],bold=True,anchor='ma')
    footer(d,'回到目标窗口后重试')
    return img

def ota():
    img,d=shell('OTA',7,'UPDATE')
    text(d,(9,40),'更新固件',16,C['text'],bold=True)
    text(d,(9,63),'请勿断开连接',8.5,C['muted'])
    d.rounded_rectangle([S(14),S(102),W-S(14),S(108)],radius=S(3),fill=C['line'])
    d.rounded_rectangle([S(14),S(102),S(14+(W-S(28))*0.64),S(108)],radius=S(3),fill=C['accent'])
    text(d,(LW/2,118),'正在写入 · 64%',8,C['muted'],anchor='ma')
    text(d,(9,148),'更新完成后自动重启',8,C['dim'])
    footer(d,'USB / BLE OTA')
    return img

def reboot():
    img,d=shell('Reboot',8,'UPDATE')
    text(d,(9,40),'重启中',16,C['text'],bold=True)
    text(d,(9,63),'固件已更新',8.5,C['accent'])
    cx,cy=LW/2,112
    d.arc([S(cx-22),S(cy-22),S(cx+22),S(cy+22)],30,150,fill=C['accent'],width=S(1.2))
    d.arc([S(cx-22),S(cy-22),S(cx+22),S(cy+22)],210,330,fill=C['line2'],width=S(1.2))
    text(d,(LW/2,150),'设备将自动重连',8,C['dim'],anchor='ma')
    footer(d,'请稍候')
    return img

def custom_output():
    img,d=shell('Custom',9,'DISPLAY')
    text(d,(9,40),'外部显示',16,C['text'],bold=True)
    text(d,(9,63),'由主机控制内容',8.5,C['muted'])
    d.line([S(9),S(102),W-S(9),S(102)],fill=C['line2'],width=S(0.7))
    tw(d,(LW/2,118),'这里显示主机发送的任意标题与文本。',9,C['text'],maxw=105,lineh=13,anchor='ma')
    footer(d,'显示模式由主机切换')
    return img

def mouse_cal():
    img=d=shell('Mouse cal',10,'POINTER')
    img,d=d
    text(d,(9,40),'鼠标模式',15,C['text'],bold=True)
    cx,cy=LW/2,111
    d.ellipse([S(cx-24),S(cy-24),S(cx+24),S(cy+24)],outline=C['line2'],width=S(0.8))
    d.ellipse([S(cx-1.8),S(cy-1.8),S(cx+1.8),S(cy+1.8)],fill=C['accent_dim'])
    text(d,(LW/2,153),'校准中 · 请保持不动',8.5,C['accent'],anchor='ma')
    text(d,(LW/2,168),'完成后会“叮”一声',7.5,C['dim'],anchor='ma')
    footer(d,'双击退出')
    return img

def wheel_cal():
    img,d=shell('Wheel cal',11,'WHEEL')
    text(d,(9,40),'滚轮模式',15,C['text'],bold=True)
    x=LW/2
    d.line([S(x),S(76),S(x),S(164)],fill=C['line'],width=S(1))
    d.rounded_rectangle([S(x-3.5),S(100),S(x+3.5),S(126)],radius=S(3.5),fill=C['accent_dim'])
    text(d,(LW/2,153),'校准中 · 请保持不动',8.5,C['accent'],anchor='ma')
    footer(d,'保持静止 0.25s')
    return img

variants=[('01 BOOT / 开机',boot),('02 UNPAIRED / 未连接',unpaired),('03 PAIRING / 配对',pairing),('04 REFINING / 润色',refining),('05 CONFIRM 3s / 倒计时',confirm_countdown),('06 PASTE FAIL / 粘贴失败',paste_failure),('07 OTA / 更新',ota),('08 REBOOT / 重启',reboot),('09 CUSTOM / 外部显示',custom_output),('10 MOUSE CAL / 校准',mouse_cal),('11 WHEEL CAL / 校准',wheel_cal)]
print('VAR BUILD')
imgs=[]
for l,fn in variants:
    print('BUILD',l, flush=True)
    try:
        imgs.append((l,fn()))
    except Exception as e:
        print('FAIL',l,repr(e), flush=True)
print('VAR BUILT', len(imgs))
pad=20; labelh=28; top=50; cols=4; rows=3
SW=cols*W+(cols+1)*pad; SH=top+rows*(H+labelh)+(rows-1)*pad+pad
sheet=Image.new('RGB',(SW,SH),'#030504'); sd=ImageDraw.Draw(sheet)
sd.text((pad,12),'VOICESTICK AIR — OBSIDIAN UI / STATE VARIANTS',font=font(9,True),fill=C['text'])
for i,(label,im) in enumerate(imgs):
 r=i//cols; c=i%cols; x=pad+c*(W+pad); y=top+r*(H+labelh+pad)
 sheet.paste(im,(x,y)); sd.rectangle([x,y,x+W,y+H],outline=C['line2'],width=2)
 sd.text((x+2,y+H+3),label,font=font(7,True),fill=C['muted'])
os.makedirs('design/ui-mockups',exist_ok=True)
out='design/ui-mockups/obsidian-ui-variants-sheet.png'; sheet.save(out); print(out,sheet.size)
