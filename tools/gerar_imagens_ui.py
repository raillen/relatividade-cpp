# Gera assets/ui/vinheta.png e assets/ui/nariz.png.
import math, sys
from PIL import Image, ImageDraw, ImageFilter
out = sys.argv[1]
# Vinheta: preto com transparencia que cresce para as bordas.
W = H = 512
img = Image.new("RGBA", (W, H))
px = img.load()
for y in range(H):
    for x in range(W):
        dx = (x + 0.5) / W * 2 - 1
        dy = (y + 0.5) / H * 2 - 1
        r = math.sqrt(dx * dx + dy * dy) / math.sqrt(2)
        t = min(1.0, max(0.0, (r - 0.35) / 0.65))
        a = t * t * (3 - 2 * t)
        px[x, y] = (0, 0, 0, int(a * 235))
img.save(f"{out}/vinheta.png")

# Nariz virtual: a mesma silhueta do prototipo (caminho SVG 100x160), em 2x.
def bez(p0, p1, p2, p3, n=24):
    return [tuple((1-t)**3*a + 3*(1-t)**2*t*b + 3*(1-t)*t*t*c + t**3*d for a, b, c, d in zip(p0, p1, p2, p3))
            for t in (i / n for i in range(1, n + 1))]
pts = [(50, 0)]
segs = [((50,0),(40,40),(18,90),(12,125)), ((12,125),(8,150),(30,160),(50,158)),
        ((50,158),(70,160),(92,150),(88,125)), ((88,125),(82,90),(60,40),(50,0))]
for s in segs:
    pts += bez(*s)
S = 4
nose = Image.new("RGBA", (100 * S, 160 * S))
d = ImageDraw.Draw(nose)
d.polygon([(x * S, y * S) for x, y in pts], fill=(185, 138, 114, 255))
ridge = [(50, 0)] + bez((50,0),(44,40),(34,90),(30,125))
d.line([(x * S, y * S) for x, y in ridge], fill=(141, 100, 82, 140), width=3 * S)
nose = nose.resize((200, 320), Image.LANCZOS).filter(ImageFilter.GaussianBlur(0.6))
nose.save(f"{out}/nariz.png")
