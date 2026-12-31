"""Contact sheet of the last run: sheet.py pattern [columns [width]] -> out/sheet.png"""
import glob
import pathlib
import sys

from PIL import Image

out = pathlib.Path(__file__).resolve().parent.parent / "out"
files = sorted(f for f in glob.glob(str(out / sys.argv[1])) if f.endswith(".png"))
cols = int(sys.argv[2]) if len(sys.argv) > 2 else 4
width = int(sys.argv[3]) if len(sys.argv) > 3 else 480
images = [Image.open(f).convert("RGB") for f in files]
images = [i.resize((width, i.height * width // i.width)) for i in images]
h = max(i.height for i in images)
sheet = Image.new("RGB", (cols * width, -(-len(images) // cols) * h))
for n, i in enumerate(images):
    sheet.paste(i, (n % cols * width, n // cols * h))
sheet.save(out / "sheet.png")
print(len(files), "pictures")
