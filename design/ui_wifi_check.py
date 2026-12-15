
import subprocess, sys, os
python=r'C:\Users\Admin\.dsh\dsh-runtimes\dsh-primary-runtime\dependencies\python\python.exe'
for s in ['design/ui_mockups_v2.py','design/ui_mockups_variants.py','design/ui_mockups_fullset.py']:
 subprocess.run([python,s],check=True,cwd=r'D:\ESP_Project\voicestick_repo')
from PIL import Image, ImageDraw, ImageFont
p='design/ui-mockups/screens-v2/03-pairing.png'
im=Image.open(p).convert('RGB')
# top bar is 24px logical *3; upscale x2 for visibility
top=im.crop((0,0,im.width,72))
pair=im.resize((270,480),Image.LANCZOS)
zoom=top.resize((im.width*2,144),Image.LANCZOS)
W=540; H=144+30+480+30
sheet=Image.new('RGB',(W,H),'#030504'); d=ImageDraw.Draw(sheet)
def F(sz,b=False): return ImageFont.truetype('C:/Windows/Fonts/msyhbd.ttc' if b else 'C:/Windows/Fonts/msyh.ttc',sz)
d.text((12,8),'TOP BAR ZOOM — WiFi group centered',font=F(13,True),fill='#EFF5E6')
sheet.paste(zoom,(0,30))
# guide line at group optical center: top bar 20 logical -> y10.5; 72px crop *2 = 42? (10.5/24*144=63)
yy=30+int(10.5/24*144)
d.line([(0,yy),(540,yy)],fill='#D3FF70',width=2)
d.text((10,yy+4),'optical centre y=10.5',font=F(10),fill='#D3FF70')
sheet.paste(pair,(135,30+144+20))
d.text((135,30+144+2),'PAIRING',font=F(10,True),fill='#A8B49D')
sheet.save('design/ui-mockups/wifi-topbar-check.png')
print('wifi check saved',sheet.size)
