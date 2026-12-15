from PIL import Image, ImageDraw
p = "D:/ESP_Project/voicestick_repo/design/ui-preview/current/current-boot.gif"
im = Image.open(p)
frames = []
try:
    while True:
        frames.append(im.copy().convert("RGB"))
        im.seek(im.tell() + 1)
except EOFError:
    pass
print(len(frames), im.size)
idxs = [5, 11, 18, 28]
strip = Image.new("RGB", (270 * 4 + 30, 480 + 50), (7, 9, 8))
d = ImageDraw.Draw(strip)
for i, idx in enumerate(idxs):
    x = i * (270 + 10)
    strip.paste(frames[idx], (x, 0))
    d.text((x + 10, 490), f"{idx * 0.08:.2f}s", fill=(211, 255, 112))
strip.save("D:/ESP_Project/voicestick_repo/design/ui-preview/current/current-boot-keyframes.png")
print("saved")
