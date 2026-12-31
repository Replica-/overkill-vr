"""crop.py out.png x0 y0 x1 y1 width picture ...: the same region (0..1) of several pictures, side by side."""
import sys
from PIL import Image

out, box, width, files = sys.argv[1], [float(v) for v in sys.argv[2:6]], int(sys.argv[6]), sys.argv[7:]
tiles = []
for f in files:
    i = Image.open(f).convert("RGB")
    i = i.crop((int(box[0] * i.width), int(box[1] * i.height), int(box[2] * i.width), int(box[3] * i.height)))
    tiles.append(i.resize((width, width * i.height // i.width)))
across = min(len(tiles), 3)
sheet = Image.new("RGB", (width * across, tiles[0].height * -(-len(tiles) // across)))
for n, t in enumerate(tiles):
    sheet.paste(t, (n % across * width, n // across * t.height))
sheet.save(out)
