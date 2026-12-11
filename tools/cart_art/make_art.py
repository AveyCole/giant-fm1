"""Giant FM-1: the cartridges' box art -> src/cart_art.bin (embedded in the app).

Each cartridge's picture is in art/<library name>.(png|jpg): its repository's logo where it has one (MAKU, Tuna, Tribe),
otherwise a frame of the firmware's own screen, captured as it boots in the emulator (its splash where it shows one).

  python tools/cart_art/make_art.py

The file: "CART", u32 count, then for each: the library name (32 bytes, NUL-padded, e.g. "libcart_tuna.so"),
u16 width, u16 height, then width x height RGB565 pixels (little-endian), rows top to bottom.
"""
import os
import struct
import sys

from PIL import Image

W, H = 220, 162          # the art window on the 220 x 240 label
HERE = os.path.dirname(os.path.abspath(__file__))
SRC = os.path.join(HERE, "art")
OUT = os.path.join(HERE, "..", "..", "src", "cart_art.bin")


def fit(im):
    im = im.convert("RGB")
    if im.size == (240, 240):                     # a screen: fill the window, cropped top and bottom
        h = round(240 * H / W)
        top = (240 - h) // 2
        return im.crop((0, top, 240, top + h)).resize((W, H), Image.LANCZOS)
    bg = im.getpixel((2, 2))                      # a logo: whole, on its own background colour
    out = Image.new("RGB", (W, H), bg)
    im.thumbnail((W, H), Image.LANCZOS)
    out.paste(im, ((W - im.width) // 2, (H - im.height) // 2))
    return out


def main():
    names = sorted(f for f in os.listdir(SRC) if f.lower().endswith((".png", ".jpg", ".jpeg")))
    data = bytearray(b"CART" + struct.pack("<I", len(names)))
    for f in names:
        lib = "libcart_" + os.path.splitext(f)[0] + ".so"
        im = fit(Image.open(os.path.join(SRC, f)))
        data += lib.encode().ljust(32, b"\0") + struct.pack("<HH", W, H)
        for r, g, b in im.getdata():
            data += struct.pack("<H", (r >> 3) << 11 | (g >> 2) << 5 | b >> 3)
    open(OUT, "wb").write(data)
    print(f"cart_art: {len(names)} pictures, {len(data)} bytes -> {os.path.normpath(OUT)}")


if __name__ == "__main__":
    sys.exit(main())
