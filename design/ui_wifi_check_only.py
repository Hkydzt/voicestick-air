
from PIL import Image, ImageDraw, ImageFont
sheet_src=Image.open('design/ui-mockups/obsidian-ui-variants-sheet.png').convert('RGB')
im=sheet_src.crop((870,50,1275,770))
top=im.crop((0,0,im.width,72)); pair=im.resize((270,480),Image.LANCZOS)
zoom=top.resize((im.width*2,144),Image.LANCZOS)
W=540; H=144+30+480+30
sheet=Image.new('RGB',(W,H),'#030504'); d=ImageDraw.Draw(sheet)
def F(sz,b=False): return ImageFont.truetype('C:/Windows/Fonts/msyhbd.ttc' if b else 'C:/Windows/Fonts/msyh.ttc',sz)
d.text((12,8),'TOP BAR ZOOM — WiFi group centered',font=F(13,True),fill='#EFF5E6')
sheet.paste(zoom,(0,30))
yy=30+int(10.5/24*144)
d.line([(0,yy),(540,yy)],fill='#D3FF70',width=2)
d.text((10,yy+4),'optical centre y=10.5',font=F(10),fill='#D3FF70')
sheet.paste(pair,(135,30+144+20)); d.text((135,30+144+2),'PAIRING',font=F(10,True),fill='#A8B49D')
sheet.save('design/ui-mockups/wifi-topbar-check.png'); print('saved',sheet.size)
