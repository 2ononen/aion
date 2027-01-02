#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# The screens tests/aion_screens.c wrote (PPM): PNGs, a contact sheet of the worlds, and each world's scene as a GIF.
import glob, os, sys
from PIL import Image

d = sys.argv[1]
for f in sorted(glob.glob(os.path.join(d, "*.ppm"))):
    if not os.path.basename(f).startswith("anim_"):
        Image.open(f).save(f[:-4] + ".png")
names = ["HALCYON", "NYX", "BOREAS", "LETHE", "HYPERION", "TARTARUS", "HESPERIDES", "ASTERION", "ARMAGEDDON", "ESCHATON", "ELYSIUM", "GEHENNA", "ATLANTIS", "PROMETHEUS", "CHRONOS", "HEPHAESTUS", "AETHER", "BLOOM", "ANUBIS", "LEVIATHAN", "DAEDALUS", "ORPHEUS", "INFERNO", "AVALON", "SYLVANUS"]
s = 2
sheet = Image.new("RGB", (9 * 240 * s + 100, 3 * 240 * s + 40), (24, 24, 28))
for w in range(25):
    f = os.path.join(d, f"w{w}.ppm")
    if os.path.exists(f):
        sheet.paste(Image.open(f).resize((240 * s, 240 * s), Image.NEAREST), (10 + (w % 9) * (240 * s + 10), 10 + (w // 9) * (240 * s + 10)))
    frames = [Image.open(p).convert("P", palette=Image.ADAPTIVE) for p in sorted(glob.glob(os.path.join(d, f"anim_{w}_*.ppm")))]
    if frames:
        frames[0].save(os.path.join(d, f"scene_{w + 1}_{names[w]}.gif"), save_all=True, append_images=frames[1:], duration=200, loop=0)
sheet.save(os.path.join(d, "worlds.png"))
for f in glob.glob(os.path.join(d, "*.ppm")):
    os.remove(f)
print("screens in", d)
