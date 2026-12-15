from PIL import Image
p=r'C:\Users\Admin\.dsh\attachments\v1\objects\b5\b5fc858047bd561b65745f4d15949202972b6b3c58f843ab738f73b49d7ecf3a'
im=Image.open(p); print('mode',im.mode,'size',im.size)
im2=im.convert('RGBA'); w,h=im2.size; px=im2.load()
print('corners', px[0,0], px[w-1,0], px[0,h-1], px[w-1,h-1])
