"""Generate M17 inputs in the working directory. Run inside headless Sway."""
from pathlib import Path
import shutil
import subprocess
import time

import numpy as np
from PIL import Image, ImageDraw, ImageFont


size = (3840, 2160)
font = ImageFont.truetype("/usr/share/fonts/TTF/DejaVuSansMono.ttf", 24)
ui = Image.new("RGB", size, "#f6f7fa")
draw = ImageDraw.Draw(ui)
draw.rectangle((0, 0, 3839, 96), "#24364a")
draw.rectangle((0, 97, 600, 2159), "#dde4ec")
draw.text((36, 30), "Projects    Files    Settings", font=font, fill="white")
for row in range(20):
    y = 140 + 96 * row
    draw.text((50, y), f"Folder {row + 1:02}", font=font, fill="#24364a")
    for column in range(4):
        x = 670 + column * 780
        draw.rectangle((x, y, x + 730, y + 78), "white")
        draw.text((x + 30, y + 20), f"Document {row * 4 + column + 1}", font=font, fill="#24364a")
ui.save("ui.png")

code = Image.new("RGB", size, "#1e2433")
draw = ImageDraw.Draw(code)
lines = (Path(__file__).resolve().parents[1] / "apps/screenshot/workflow.cpp").read_text().splitlines()
for column in range(3):
    for row in range(72):
        index = column * 72 + row
        x = column * 1280
        draw.text((x + 12, row * 30), f"{index + 1:3}", font=font, fill="#8895aa")
        draw.text((x + 80, row * 30), lines[index][:82], font=font, fill="#dbe7ff")
code.save("code.png")
shutil.copyfile("/usr/share/doc/ImageMagick-7/www/image/mountains.jpg", "mountains.jpg")
noise = np.random.default_rng(17).integers(0, 256, (2160, 3840, 3), dtype=np.uint8)
Image.fromarray(noise).save("noise.png")
with subprocess.Popen(["out/tests/png-benchmark", "desktop", "noise.png"]) as desktop:
    try:
        time.sleep(1)
        subprocess.run(["grim", "mixed.png"], check=True)
    finally:
        desktop.terminate()
if Image.open("mixed.png").size != (7680, 2160):
    raise RuntimeError("Expected the M13 mixed-scale layout")
