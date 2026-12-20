"""Cute tile pictures for the kids' menu: one animal per tile, all drawn here.

Original drawings (an owl, a bunny, a bear, a chick, a fox) made of plain
shapes, so each tile is told apart by its animal and its colour before a child
can read the caption. Sized like the built-in square tiles (220 x 210); the
player fits them to wide tiles too. The caption is written across the bottom
by the player, so every animal sits in the top two thirds.
"""
from PIL import Image, ImageDraw

S = 4  # drawn four times too big, then shrunk: smooth edges
W, H = 220, 210
INK = (28, 27, 34)
CREAM = (246, 243, 238)
WHITE = (255, 255, 255)


class Pen:
    def __init__(self):
        self.img = Image.new("RGBA", (W * S, H * S), (0, 0, 0, 0))
        self.d = ImageDraw.Draw(self.img)

    def _b(self, box):
        return tuple(int(round(v * S)) for v in box)

    def oval(self, box, fill):
        self.d.ellipse(self._b(box), fill=fill)

    def circle(self, cx, cy, r, fill):
        self.oval((cx - r, cy - r, cx + r, cy + r), fill)

    def poly(self, pts, fill):
        self.d.polygon([(int(x * S), int(y * S)) for x, y in pts], fill=fill)

    def rect(self, box, fill, r=0):
        self.d.rounded_rectangle(self._b(box), radius=int(r * S), fill=fill)

    def arc(self, box, start, end, fill, width):
        self.d.arc(self._b(box), start, end, fill=fill, width=int(width * S))

    def line(self, pts, fill, width):
        self.d.line([(int(x * S), int(y * S)) for x, y in pts], fill=fill, width=int(width * S), joint="curve")

    def blob(self, box, fill):
        x0, y0, x1, y1 = box
        w, h = x1 - x0, y1 - y0
        for a, b, c, e in ((0.00, 0.10, 0.70, 0.90), (0.25, 0.00, 1.00, 0.75), (0.15, 0.30, 0.95, 1.00)):
            self.oval((x0 + a * w, y0 + b * h, x0 + c * w, y0 + e * h), fill)

    def blobs(self, pale, strong):
        self.blob((22, 4, W - 2, H - 16), pale)
        self.blob((2, 16, W - 22, H - 2), strong)

    def eye(self, cx, cy, r=9, white=True):
        if white:
            self.circle(cx, cy, r, WHITE)
            self.circle(cx, cy + 1, r * 0.55, INK)
            self.circle(cx - r * 0.2, cy - r * 0.2, r * 0.2, WHITE)
        else:
            self.circle(cx, cy, r, INK)
            self.circle(cx - r * 0.3, cy - r * 0.3, r * 0.32, WHITE)

    def cheeks(self, x1, x2, y, r=6, fill=(255, 150, 160)):
        self.circle(x1, y, r, fill)
        self.circle(x2, y, r, fill)

    def note(self, x, y, fill=WHITE, k=1.0):
        self.oval((x - 6 * k, y + 12 * k, x + 4 * k, y + 20 * k), fill)
        self.line([(x + 3 * k, y + 16 * k), (x + 3 * k, y - 6 * k)], fill, 2.6 * k)
        self.line([(x + 3 * k, y - 6 * k), (x + 13 * k, y - 1 * k)], fill, 3.2 * k)

    def done(self):
        return self.img.resize((W, H), Image.LANCZOS)


def owl():
    """Audiobooks: an owl listening with headphones."""
    p = Pen()
    p.blobs((150, 222, 214), (38, 166, 154))
    brown, belly = (112, 78, 56), (236, 214, 178)
    p.poly([(70, 52), (78, 22), (96, 44)], brown)        # ear tufts
    p.poly([(150, 52), (142, 22), (124, 44)], brown)
    p.oval((62, 34, 158, 138), brown)                    # body
    p.oval((82, 82, 138, 136), belly)
    for y in (100, 112, 124):                            # feather marks
        p.arc((98, y - 6, 110, y + 6), 20, 160, brown, 2)
        p.arc((110, y - 6, 122, y + 6), 20, 160, brown, 2)
    p.circle(90, 68, 20, CREAM)                          # eye discs
    p.circle(130, 68, 20, CREAM)
    p.eye(90, 68, 12)
    p.eye(130, 68, 12)
    p.poly([(103, 78), (117, 78), (110, 92)], (255, 170, 40))  # beak
    p.arc((56, 22, 164, 118), 195, 345, WHITE, 6)        # headband
    p.rect((48, 52, 68, 92), (255, 99, 132), 9)          # ear cups
    p.rect((152, 52, 172, 92), (255, 99, 132), 9)
    p.note(182, 34, WHITE, 0.9)
    p.note(32, 40, WHITE, 0.7)
    return p.done()


def bunny():
    """Books: a bunny peeking over an open book."""
    p = Pen()
    p.blobs((168, 208, 250), (48, 128, 226))
    fur, pink = (255, 255, 255), (255, 170, 190)
    p.oval((72, 2, 98, 74), fur)                         # ears
    p.oval((122, 2, 148, 74), fur)
    p.oval((80, 14, 91, 64), pink)
    p.oval((129, 14, 140, 64), pink)
    p.oval((62, 46, 158, 126), fur)                      # head
    p.eye(90, 82, 8, white=False)
    p.eye(130, 82, 8, white=False)
    p.cheeks(76, 144, 96)
    p.oval((104, 92, 116, 101), pink)                    # nose
    p.line([(110, 101), (110, 106)], INK, 2)
    # the open book in front, covering the chin
    p.poly([(40, 112), (110, 122), (110, 150), (40, 140)], (232, 76, 61))
    p.poly([(180, 112), (110, 122), (110, 150), (180, 140)], (232, 76, 61))
    p.poly([(46, 106), (110, 116), (110, 144), (46, 134)], CREAM)
    p.poly([(174, 106), (110, 116), (110, 144), (174, 134)], WHITE)
    for i in range(3):
        y = 116 + i * 7
        p.line([(56, y), (100, y + 6)], (190, 184, 172), 1.6)
        p.line([(164, y), (120, y + 6)], (190, 184, 172), 1.6)
    p.oval((50, 126, 68, 142), fur)                      # paws on the book
    p.oval((152, 126, 170, 142), fur)
    return p.done()


def bear():
    """Read Along: a bear cub with a picture book and its page-turn bell."""
    p = Pen()
    p.blobs((255, 190, 214), (233, 78, 140))
    fur, dark, muzzle = (176, 120, 76), (130, 84, 50), (244, 222, 190)
    p.circle(74, 38, 17, fur)                            # ears
    p.circle(146, 38, 17, fur)
    p.circle(74, 38, 9, muzzle)
    p.circle(146, 38, 9, muzzle)
    p.oval((60, 30, 160, 122), fur)                      # head
    p.oval((88, 76, 132, 112), muzzle)
    p.eye(88, 68, 7, white=False)
    p.eye(132, 68, 7, white=False)
    p.oval((102, 80, 118, 91), dark)                     # nose
    p.arc((98, 86, 110, 104), 20, 160, dark, 2.2)        # smile
    p.arc((110, 86, 122, 104), 20, 160, dark, 2.2)
    p.cheeks(76, 144, 88, 6, (255, 160, 150))
    # picture book held up in front
    p.rect((66, 112, 154, 152), (255, 200, 40), 6)
    p.rect((72, 117, 148, 147), WHITE, 3)
    p.circle(92, 132, 9, (255, 140, 60))                 # a sun on the page
    p.poly([(108, 144), (124, 122), (140, 144)], (80, 190, 120))  # a hill
    p.oval((56, 122, 76, 142), fur)                      # paws
    p.oval((144, 122, 164, 142), fur)
    # the bell that rings when the page turns
    p.poly([(176, 36), (192, 36), (198, 62), (170, 62)], (255, 214, 64))
    p.oval((176, 28, 192, 46), (255, 214, 64))
    p.circle(184, 66, 4, (200, 150, 20))
    p.arc((158, 30, 176, 58), 120, 240, WHITE, 2.4)
    p.arc((192, 30, 210, 58), -60, 60, WHITE, 2.4)
    return p.done()


def chick():
    """The flying game: a round chick flapping between clouds."""
    p = Pen()
    p.blobs((178, 226, 250), (64, 176, 232))
    yellow, deep, orange = (255, 214, 64), (245, 176, 30), (255, 140, 40)
    for cx, cy, k in ((44, 44, 1.0), (176, 104, 0.9)):   # clouds
        p.circle(cx, cy, 13 * k, WHITE)
        p.circle(cx + 15 * k, cy + 3 * k, 10 * k, WHITE)
        p.circle(cx - 14 * k, cy + 4 * k, 9 * k, WHITE)
    p.poly([(64, 96), (40, 86), (48, 108)], deep)        # tail
    p.oval((62, 40, 158, 132), yellow)                   # body
    p.poly([(106, 40), (100, 22), (114, 34), (120, 18), (124, 40)], yellow)  # tuft
    p.oval((72, 70, 114, 110), deep)                     # wing
    p.arc((80, 78, 106, 104), 30, 150, yellow, 2.4)
    p.eye(128, 72, 12)
    p.poly([(150, 80), (178, 90), (150, 100)], orange)   # beak
    p.cheeks(126, 126, 94, 6, (255, 160, 120))
    p.line([(24, 78), (40, 78)], WHITE, 3)               # speed lines
    p.line([(18, 96), (34, 96)], WHITE, 3)
    return p.done()


def fox():
    """Game Boy games: a fox holding a little game player."""
    p = Pen()
    p.blobs((184, 232, 160), (86, 184, 72))
    coat, white = (240, 128, 44), (255, 255, 255)
    p.poly([(62, 60), (66, 10), (100, 42)], coat)        # ears
    p.poly([(158, 60), (154, 10), (120, 42)], coat)
    p.poly([(70, 48), (71, 24), (88, 42)], INK)
    p.poly([(150, 48), (149, 24), (132, 42)], INK)
    p.oval((58, 34, 162, 118), coat)                     # head
    p.poly([(58, 84), (110, 122), (88, 70)], white)      # cheeks
    p.poly([(162, 84), (110, 122), (132, 70)], white)
    p.oval((74, 82, 146, 124), white)
    p.eye(90, 72, 7, white=False)
    p.eye(130, 72, 7, white=False)
    p.oval((102, 96, 118, 108), INK)                     # nose
    # the game player
    p.rect((72, 112, 148, 156), (126, 104, 220), 9)
    p.rect((92, 118, 128, 144), (190, 240, 200), 4)
    p.rect((78, 128, 90, 132), WHITE, 1)                 # plus pad
    p.rect((82, 124, 86, 136), WHITE, 1)
    p.circle(136, 126, 3.2, (255, 99, 132))
    p.circle(141, 134, 3.2, (255, 214, 64))
    p.oval((60, 124, 80, 146), coat)                     # paws
    p.oval((140, 124, 160, 146), coat)
    return p.done()


# tile tag on the menu -> its animal
CUTE = {
    "audiobooks": owl,
    "books": bunny,
    "read_along": bear,
    "flappy_bird": chick,
    "gearboy": fox,
}

def write_all(tiles_dir):
    """One PNG per tile tag into a card kit's Tiles folder; returns the tags."""
    import os
    for tag, fn in CUTE.items():
        fn().save(os.path.join(tiles_dir, tag + ".png"))
    return sorted(CUTE)


if __name__ == "__main__":
    import sys, os
    out = sys.argv[1] if len(sys.argv) > 1 else "."
    os.makedirs(out, exist_ok=True)
    sheet = Image.new("RGB", ((W + 12) * 5 * 2, (H + 12) * 2), (34, 34, 34))
    for i, (tag, fn) in enumerate(CUTE.items()):
        im = fn()
        im.save(os.path.join(out, tag + ".png"))
        big = im.resize((W * 2, H * 2), Image.LANCZOS)
        sheet.paste(big, (i * (W + 12) * 2 + 12, 12), big)
    sheet = sheet.crop((0, 0, sheet.width, H * 2 + 24))
    sheet.save(os.path.join(out, "_sheet.png"))
