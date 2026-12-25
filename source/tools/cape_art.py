"""Builds the cape atlases with larger emblems and thicker frames (design 2026-11-23-cape-roles-emblems-design.md).

Reads the original atlases in assets/capes and writes originx_<name>_2048x1024.png into the given folder.
Only the front face (64x32 UV x32: x 32..352, y 32..544) changes; partner and developer start from the creator atlas
with its red recoloured.
usage: python tools/cape_art.py <assets/capes> <out dir>
"""
import sys
from pathlib import Path
from PIL import Image, ImageDraw

BG = (2, 10, 24, 255)
FACE = (32, 32, 352, 544)
GOLD, PURPLE = (235, 190, 60, 255), (160, 90, 240, 255)


def keyed(im):
    px = im.load()
    for y in range(im.height):
        for x in range(im.width):
            r, g, b, a = px[x, y]
            d = max(abs(r - BG[0]), abs(g - BG[1]), abs(b - BG[2]))
            px[x, y] = (r, g, b, min(255, d * 4) if d < 64 else 255)
    return im


def frame(face, col):
    d = ImageDraw.Draw(face)
    d.rectangle((0, 0, 319, 511), outline=BG, width=30)
    d.rectangle((4, 4, 315, 507), outline=col, width=12)
    d.rectangle((22, 22, 297, 489), outline=col, width=4)


def bolder(face, emblem_top=30, crop_top=18, scale=1.8):
    col = face.getpixel((8, 256))
    em = keyed(face.crop((100, crop_top, 220, 100)))
    em = em.resize((int(em.width * scale), int(em.height * scale)), Image.LANCZOS)
    out = face.copy()
    ImageDraw.Draw(out).rectangle((30, 30, 290, 124), fill=BG)
    frame(out, col)
    out.alpha_composite(em, ((320 - em.width) // 2, emblem_top))
    return out


def crown(d, c):
    d.polygon([(40, 85), (40, 35), (70, 60), (100, 15), (130, 60), (160, 35), (160, 85)], fill=c)


def code(d, c):
    d.line([(60, 20), (25, 50), (60, 80)], fill=c, width=14)
    d.line([(140, 20), (175, 50), (140, 80)], fill=c, width=14)
    d.line([(112, 14), (88, 86)], fill=c, width=12)


def recolour(atlas, col):
    px = atlas.load()
    for y in range(atlas.height):
        for x in range(atlas.width):
            r, g, b, a = px[x, y]
            if a and r > 120 and r > g * 2 and r > b * 2:
                k = r / 235
                px[x, y] = (min(255, int(col[0] * k)), min(255, int(col[1] * k)), min(255, int(col[2] * k)), a)
    return atlas


def new_cape(src, col, draw):
    atlas = recolour(Image.open(src / 'originx_creator_2048x1024.png').convert('RGBA'), col)
    face = atlas.crop(FACE)
    ImageDraw.Draw(face).rectangle((30, 30, 290, 124), fill=BG)
    frame(face, col)
    em = Image.new('RGBA', (200, 100), (0, 0, 0, 0))
    draw(ImageDraw.Draw(em), col)
    face.alpha_composite(em, (60, 30))
    atlas.paste(face, FACE[:2])
    return atlas


def main(src, out):
    out.mkdir(parents=True, exist_ok=True)
    for name, args in (('founding', ()), ('silver', ()), ('creator', ()), ('moderator', (30, 15, 1.4))):
        atlas = Image.open(src / f'originx_{name}_2048x1024.png').convert('RGBA')
        atlas.paste(bolder(atlas.crop(FACE), *args), FACE[:2])
        atlas.save(out / f'originx_{name}_2048x1024.png')
    new_cape(src, GOLD, crown).save(out / 'originx_partner_2048x1024.png')
    new_cape(src, PURPLE, code).save(out / 'originx_developer_2048x1024.png')


if __name__ == '__main__':
    main(Path(sys.argv[1]), Path(sys.argv[2]))
