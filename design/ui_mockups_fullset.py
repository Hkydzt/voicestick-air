
import runpy, os, zipfile
from PIL import Image, ImageDraw, ImageFont
# Execute source scripts to get native 3x images
g2=runpy.run_path('design/ui_mockups_v2.py')
gv=runpy.run_path('design/ui_mockups_variants.py')
v2=g2['imgs']; var=list(gv['imgs'])
boot=Image.open('design/ui-mockups/screens-v2/00-boot-actual.png')
var[0]=('01 BOOT / 开机',boot)
# labels from scripts
labels=[]
for label,im in v2: labels.append(('MAIN  '+label, im))
for label,im in var: labels.append(('STATE '+label, im))
C=g2['C']; font=g2['font']; W=g2['W']; H=g2['H']
cols=5; rows=(len(labels)+cols-1)//cols
pad=18; lab=44; top=70
SW=cols*W+(cols+1)*pad; SH=top+rows*(H+lab)+(rows-1)*pad+pad
sheet=Image.new('RGB',(SW,SH),'#030504'); d=ImageDraw.Draw(sheet)
d.text((pad,14),'VOICESTICK AIR — OBSIDIAN UI / COMPLETE SET',font=font(11,True),fill=C['text'])
d.text((pad,38),'8 main screens + 11 state variants · boot logo unchanged',font=font(7),fill=C['dim'])
for i,(label,im) in enumerate(labels):
 r=i//cols; c=i%cols
 x=pad+c*(W+pad); y=top+r*(H+lab+pad)
 sheet.paste(im,(x,y))
 d.rectangle([x,y,x+W,y+H],outline=C['line2'],width=2)
 d.text((x+2,y+H+4),label,font=font(6,True),fill=C['muted'])
out='design/ui-mockups/obsidian-ui-full-set.png'; sheet.save(out)
# zip individual images at 1x + sheet + spec
os.makedirs('design/ui-mockups/full-set',exist_ok=True)
for i,(label,im) in enumerate(labels):
 name=f'{i+1:02d}-'+label.lower().replace(' / ','-').replace(' ','-').replace('/','-')+'.png'
 im.resize((135,240),Image.LANCZOS).save('design/ui-mockups/full-set/'+name)
with zipfile.ZipFile('design/ui-mockups/obsidian-ui-full-set.zip','w',zipfile.ZIP_DEFLATED) as z:
 z.write(out,arcname='obsidian-ui-full-set.png')
 z.write('design/OBSIDIAN_UI_SYSTEM.md',arcname='OBSIDIAN_UI_SYSTEM.md')
 z.write('design/OBSIDIAN_UI_COVERAGE.md',arcname='OBSIDIAN_UI_COVERAGE.md')
 for f in os.listdir('design/ui-mockups/full-set'):
  z.write('design/ui-mockups/full-set/'+f,arcname='screens/'+f)
print(out,sheet.size,'states',len(labels))
