from PIL import Image, ImageDraw
src=r'C:\Users\Admin\.dsh\attachments\v1\objects\b5\b5fc858047bd561b65745f4d15949202972b6b3c58f843ab738f73b49d7ecf3a'
BG=(5,7,6)
im=Image.open(src).convert('RGBA')
w,h=im.size
# flood fill exterior white -> magenta key
rgb=im.convert('RGB')
work=rgb.copy()
ImageDraw.floodfill(work,(0,0),(255,0,255),thresh=40)
ImageDraw.floodfill(work,(w-1,0),(255,0,255),thresh=40)
px=work.load(); pa=im.load()
for y in range(h):
    for x in range(w):
        r,g,b=px[x,y]
        if r>245 and g<10 and b>245:
            pa[x,y]=(0,0,0,0)
# trim bbox
bbox=im.getbbox(); im=im.crop(bbox)
# resize
tw=76
th=max(1,round(im.height*tw/im.width))
logo=im.resize((tw,th),Image.LANCZOS)
# previews
prev=Image.new('RGB',(240,240),BG); 
sc=min(200/logo.width,200/logo.height); 
lw,lh=int(logo.width*sc),int(logo.height*sc); lr=logo.resize((lw,lh),Image.LANCZOS)
prev.paste(lr,((240-lw)//2,(240-lh)//2),lr)
prev=prev.resize((480,480),Image.NEAREST)
prev.save(r'D:\ESP_Project\voicestick_repo\docs\logo_user_preview.png')
# composited target (opaque on bg)
flat=Image.new('RGB',(tw,th),BG); flat.paste(logo,(0,0),logo)
flat.save(r'D:\ESP_Project\voicestick_repo\docs\logo_user_flat.png')
im.save(r'D:\ESP_Project\voicestick_repo\docs\logo_user_cut.png')
print('size',tw,th,'bbox',bbox)
