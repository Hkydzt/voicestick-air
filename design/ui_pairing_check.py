
from PIL import Image, ImageDraw, ImageFont
src=Image.open('design/ui-mockups/obsidian-ui-variants-sheet.png').convert('RGB')
im=src.crop((870,50,1275,770))  # pairing screen 405x720
icon=im.crop((30,270,375,450))  # y90..150 logical, x10..125
icon=icon.resize((690,360),Image.LANCZOS)
full=im.resize((270,480),Image.LANCZOS)
W=270+30+690; H=520
out=Image.new('RGB',(W,H),'#030504'); d=ImageDraw.Draw(out)
def F(sz,b=False): return ImageFont.truetype('C:/Windows/Fonts/msyhbd.ttc' if b else 'C:/Windows/Fonts/msyh.ttc',sz)
d.text((12,8),'PAIRING ICON — optical centre fixed at content centre y=120',font=F(12,True),fill='#EFF5E6')
out.paste(full,(0,40))
# full screen line at y120 logical *2 = 240
d.line([(0,40+240),(270,40+240)],fill='#D3FF70',width=2)
d.text((6,40+244),'y=120',font=F(9),fill='#D3FF70')
out.paste(icon,(300,40))
d.text((300,16),'ICON ZOOM',font=F(9,True),fill='#A8B49D')
# icon zoom: crop starts y90 logical *3 then resized x2; y120 => (120-90)*3*2=180
d.line([(300,40+180),(300+690,40+180)],fill='#D3FF70',width=2)
out.save('design/ui-mockups/pairing-icon-check.png')
print('saved',out.size)
