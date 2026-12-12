
import re, os
from PIL import Image, ImageDraw, ImageFont
src=open('firmware/boards/shared/ui_status/boot_logo.c',encoding='utf-8').read()
m=re.search(r'boot_logo_map\[[^\]]*\]\s*=\s*\{(.*?)\};',src,re.S)
vals=[int(x,16) for x in re.findall(r'0x([0-9a-fA-F]{2})',m.group(1))]
w,h=76,86
words=[vals[i]|(vals[i+1]<<8) for i in range(0,w*h*2,2)]
pixels=[]
for v in words:
    pixels.append((((v>>11)&31)*255//31, ((v>>5)&63)*255//63, (v&31)*255//31))
img=Image.new('RGB',(w,h)); img.putdata(pixels)
S=3; LW,LH=135,240
canvas=Image.new('RGB',(LW*S,LH*S),'#050706'); d=ImageDraw.Draw(canvas)
logo=img.resize((w*S,h*S),Image.LANCZOS)
canvas.paste(logo,((LW-w)//2*S,(60)*S))
def F(sz,b=False): return ImageFont.truetype('C:/Windows/Fonts/msyhbd.ttc' if b else 'C:/Windows/Fonts/msyh.ttc',sz*S)
d.text((LW/2*S,142*S),'声 音 / 信 号',font=F(12),fill='#D3FF70',anchor='ma')
d.text((LW/2*S,164*S),'让声音成为文字',font=F(9),fill='#7F8A75',anchor='ma')
os.makedirs('design/ui-mockups/screens-v2',exist_ok=True)
canvas.save('design/ui-mockups/screens-v2/00-boot-actual.png')
canvas.resize((LW,LH),Image.LANCZOS).save('design/ui-mockups/screens-v2/00-boot-actual-1x.png')
print('boot actual rendered')
