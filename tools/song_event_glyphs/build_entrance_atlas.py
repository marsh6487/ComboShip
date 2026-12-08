#!/usr/bin/env python3
"""Build the shuffled-entrance glyphs and the song markers' typeface."""

import argparse
import base64
from dataclasses import dataclass
import io
from pathlib import Path
import re
import textwrap

from PIL import Image, ImageDraw, ImageFont

from recover_atlas import FONT_SHA256, ROOT, make_glint, pack, pinned_input


INK = (255, 250, 235)
OUTLINE = (21, 20, 25)
STROKE = 4
FONT_SIZE = 32
ART_SIZE = 80
SUPERSAMPLE = 3
FONT_PATH = Path("/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf")
CODEPOINTS = [*range(32, 127), *range(160, 256), 0x2013, 0x2014, 0x2018, 0x2019, 0x201C, 0x201D, 0x2026]


@dataclass(frozen=True)
class Icon:
    name: str
    color: str
    motif: str
    aliases: tuple[str, ...] = ()


ICONS = (
    Icon("Zora Shop", "aqua", "fin", ("Zora's Shop",)),
    Icon("Kokiri Shop", "leaf", "leaf"),
    Icon("Goron Shop", "amber", "ore", ("Goron's Shop",)),
    Icon("Kakariko Bazaar", "slate", "shield", ("Kak Bazaar",)),
    Icon("Market Bazaar", "amber", "sword", ("MK Bazaar", "Bazaar")),
    Icon("Kakariko Potion Shop", "red", "potion",
         ("Kak Potion Shop", "Kak Potion Shop Front", "Kak Potion Shop Back",
          "Kakariko Potion Shop Front", "Kakariko Potion Shop Back")),
    Icon("Market Potion Shop", "blue", "flask", ("MK Potion Shop",)),
    Icon("Granny's Potion Shop", "purple", "kettle"),
    Icon("Bombchu Shop", "red", "bombchu"),
    Icon("Happy Mask Shop", "amber", "mask", ("Mask Shop",)),
    Icon("Trading Post", "amber", "scales"),
    Icon("Zora Hall Shop", "aqua", "shell", ("Zora Hall Rooms Shop", "Zora Hall Backstage Shop")),
    Icon("Magic Hags' Potion Shop", "leaf", "kettle",
         ("Magic Hags Potion Shop", "Magic Hag's Potion Shop", "Magic Hag's Shop")),
    Icon("Milk Bar", "blue", "milk", ("Milk Bar Latte", "Milk Bar, Latte")),
    Icon("Curiosity Shop", "purple", "glass",
         ("Curiosity Shop Front", "Curiosity Shop Back", "Curiosity Shop Front Room", "Curiosity Shop Back Room",
          "Curiosity Shop's front door", "Curiosity Shop's back door")),
    Icon("Bomb Shop", "slate", "bomb"),
    Icon("Lottery Shop", "amber", "ticket"),
    Icon("Treasure Chest Shop", "amber", "chest",
         ("Treasure Shop", "Treasure Chest Game", "Treasure Box Shop")),
    Icon("Honey and Darling's Shop", "red", "hearts",
         ("Honey and Darling", "Honey and Darling Shop", "Honey & Darling's Shop")),
    Icon("Mountain Smithy", "slate", "anvil"),
    Icon("Deku Tree", "leaf", "tree", ("Inside the Deku Tree", "Deku Tree Boss Door", "Gohma")),
    Icon("Dodongo's Cavern", "amber", "fang", ("Dodongo's Cavern Boss Door", "King Dodongo")),
    Icon("Jabu Jabu's Belly", "aqua", "fish",
         ("Inside Jabu Jabu's Belly", "Jabu Jabu's Belly Boss Door", "Jabu-Jabu's Belly", "Barinade")),
    Icon("Forest Temple", "leaf", "vine", ("Forest Temple Boss Door", "Phantom Ganon")),
    Icon("Fire Temple", "red", "flame", ("Fire Temple Boss Door", "Volvagia")),
    Icon("Water Temple", "blue", "droplet", ("Water Temple Boss Door", "Morpha")),
    Icon("Shadow Temple", "purple", "eye", ("Shadow Temple Boss Door", "Bongo-Bongo")),
    Icon("Spirit Temple", "amber", "hourglass", ("Spirit Temple Boss Door", "Twinrova")),
    Icon("Bottom of the Well", "slate", "well"),
    Icon("Ice Cavern", "blue", "crystal"),
    Icon("Gerudo Training Ground", "red", "blades", ("Gerudo Training Grounds",)),
    Icon("Inside Ganon's Castle", "purple", "castle", ("Ganon's Castle",)),
    Icon("Ganon's Tower", "red", "tower", ("Ganondorf", "Ganon")),
    Icon("Woodfall Temple", "leaf", "lotus", ("Odolwa", "Odolwa's Lair")),
    Icon("Snowhead Temple", "blue", "mountain", ("Goht", "Goht's Lair")),
    Icon("Great Bay Temple", "aqua", "turbine", ("Gyorg", "Gyorg's Lair")),
    Icon("Stone Tower Temple", "amber", "pillar", ("Stone Tower Temple (normal)",)),
    Icon("Inverted Stone Tower Temple", "purple", "inverted",
         ("Stone Tower Temple Inverted", "Twinmold", "Twinmold's Lair")),
    Icon("Swamp Spider House", "leaf", "web"),
    Icon("Oceanside Spider House", "aqua", "oceanweb", ("Ocean Spider House",)),
    Icon("Ikana Castle", "amber", "crown", ("Ancient Castle of Ikana", "Igos du Ikana's Lair")),
    Icon("Secret Shrine", "purple", "candle", ("Ikana Canyon's Secret Shrine",)),
    Icon("Beneath the Well", "slate", "skull", ("Beneath the Well (front)", "Beneath the Well (castle side)",
          "Beneath the Well's front entrance", "Beneath the Well's castle entrance")),
    Icon("Pirates' Fortress", "red", "anchor", ("Pirate's Fortress", "Pirates Fortress Exterior",
          "Pirates' Fortress Moat", "Pirates' Fortress Interior", "Great Bay's Pirates' Fortress")),
)

# Saturated enamel and a beveled dark rim at the existing song medallion size.
PALETTES = {
    "amber": ((37, 18, 6), (119, 59, 13), (248, 157, 34), (255, 224, 137)),
    "leaf": ((10, 32, 11), (43, 99, 30), (90, 192, 40), (215, 245, 135)),
    "aqua": ((5, 31, 38), (18, 110, 126), (45, 193, 211), (177, 250, 246)),
    "blue": ((13, 22, 53), (34, 72, 155), (77, 134, 232), (177, 222, 255)),
    "red": ((46, 13, 21), (147, 36, 37), (241, 81, 51), (255, 203, 122)),
    "purple": ((29, 16, 47), (101, 51, 146), (169, 87, 226), (239, 205, 255)),
    "slate": ((26, 26, 38), (83, 92, 122), (160, 177, 210), (231, 240, 255)),
}


class Emblem:
    def __init__(self, color):
        self.image = Image.new("RGBA", (ART_SIZE * SUPERSAMPLE,) * 2)
        self.draw = ImageDraw.Draw(self.image)
        self.dark, self.base, self.rim, self.light = PALETTES[color]
        self.disk((3, 3, 77, 77), self.dark)
        self.disk((5, 5, 75, 75), self.rim)
        self.disk((8, 8, 72, 72), self.base)
        self.disk((11, 11, 69, 69), self.dark)
        self.disk((13, 13, 67, 67), self.base)
        self.arc((6, 6, 74, 74), 193, 296, self.light, 1)
        self.arc((9, 9, 71, 71), 14, 143, self.dark, 2)
        for x, y in ((40, 9), (9, 40), (71, 40), (40, 71)):
            self.disk((x - 1, y - 1, x + 1, y + 1), self.light)

    @staticmethod
    def pixels(coords):
        return tuple(round(coord * SUPERSAMPLE) for coord in coords)

    def disk(self, box, color=None, outlined=False):
        self.draw.ellipse(self.pixels(box), fill=color or self.light,
                          outline=self.dark if outlined else None, width=2 * SUPERSAMPLE)

    def arc(self, box, start, end, color=None, width=2):
        self.draw.arc(self.pixels(box), start, end, fill=color or self.light, width=width * SUPERSAMPLE)

    def line(self, points, color=None, width=2):
        self.draw.line(self.pixels(points), fill=color or self.dark, width=width * SUPERSAMPLE, joint="curve")

    def shape(self, points, color=None):
        self.draw.polygon(self.pixels(points), fill=color or self.light, outline=self.dark, width=2 * SUPERSAMPLE)

    def sparkle(self, x, y):
        self.line((x - 2, y, x + 2, y), self.light, 1)
        self.line((x, y - 2, x, y + 2), self.light, 1)

    def finish(self):
        self.sparkle(20, 20)
        self.sparkle(59, 57)
        return self.image.resize((ART_SIZE, ART_SIZE), Image.Resampling.LANCZOS)


def draw_shop(a, motif):
    if motif == "fin":
        a.shape((21, 26, 37, 31, 40, 37, 43, 31, 59, 26, 55, 42, 41, 56, 25, 43))
        a.line((28, 31, 39, 46, 54, 31))
        a.disk((34, 33, 46, 45), a.rim, outlined=True)
    elif motif == "leaf":
        a.shape((24, 24, 44, 19, 55, 21, 54, 38, 39, 54, 27, 51, 22, 40))
        a.line((26, 56, 31, 41, 49, 25))
        a.line((34, 38, 42, 40))
    elif motif == "ore":
        a.shape((19, 47, 26, 25, 40, 20, 54, 28, 60, 46, 48, 57, 31, 57))
        a.shape((28, 34, 39, 25, 49, 33, 46, 46, 32, 48), a.rim)
        a.line((30, 34, 43, 33, 46, 46))
    elif motif == "shield":
        a.shape((22, 27, 40, 22, 58, 27, 54, 46, 48, 52, 40, 57, 28, 50, 24, 43))
        a.shape((32, 33, 40, 28, 48, 33, 46, 44, 40, 51, 34, 44), a.rim)
        a.line((40, 34, 40, 45))
    elif motif == "sword":
        a.shape((54, 19, 57, 27, 35, 50, 40, 54, 35, 58, 21, 45, 26, 40, 30, 45))
        a.line((28, 52, 58, 22), a.rim, 2)
    elif motif in ("potion", "flask"):
        if motif == "potion":
            outline = (35, 22, 45, 22, 45, 34, 54, 41, 53, 54, 48, 58, 32, 58, 26, 53, 26, 42, 35, 34)
        else:
            outline = (32, 22, 44, 22, 44, 33, 55, 54, 50, 57, 28, 57, 24, 54, 32, 33)
        a.shape(outline, a.light)
        a.shape((30, 44, 38, 42, 47, 46, 51, 46, 48, 54, 32, 54), a.rim)
        a.shape((31, 19, 47, 19, 47, 26, 31, 26), a.base)
        a.disk((35, 47, 39, 51))
    elif motif == "kettle":
        a.arc((27, 17, 53, 40), 171, 369, a.light, 3)
        a.shape((22, 33, 58, 33, 54, 50, 48, 56, 32, 56, 26, 50), a.rim)
        a.disk((22, 29, 58, 37), a.light, outlined=True)
        a.line((32, 45, 48, 45))
        a.line((31, 54, 28, 60), a.dark, 3)
        a.line((49, 54, 52, 60), a.dark, 3)
    elif motif == "bombchu":
        a.shape((19, 41, 30, 35, 31, 25, 45, 27, 50, 22, 55, 37, 59, 45, 51, 55, 26, 53))
        a.shape((24, 43, 42, 36, 51, 48, 41, 51, 31, 50), a.rim)
        a.disk((42, 36, 46, 40), a.dark)
        a.line((54, 51, 60, 49, 63, 37), a.light, 3)
    elif motif == "mask":
        a.shape((20, 22, 33, 29, 47, 29, 60, 22, 58, 45, 40, 57, 23, 45))
        a.shape((24, 34, 33, 35, 38, 42, 31, 45, 25, 42), a.dark)
        a.shape((56, 34, 47, 35, 42, 42, 49, 45, 55, 42), a.dark)
        a.disk((36, 43, 44, 50), a.rim, outlined=True)
    elif motif == "scales":
        a.line((40, 23, 40, 56), a.light, 4)
        a.line((22, 33, 58, 33), a.light, 3)
        a.line((25, 33, 20, 47, 32, 47, 27, 33), a.light, 1)
        a.line((53, 33, 48, 47, 60, 47, 55, 33), a.light, 1)
        a.shape((19, 46, 33, 46, 30, 52, 22, 52), a.rim)
        a.shape((47, 46, 61, 46, 58, 52, 50, 52), a.rim)
        a.shape((32, 58, 36, 53, 44, 53, 48, 58))
    elif motif == "shell":
        a.shape((40, 20, 52, 23, 60, 34, 56, 43, 42, 57, 38, 57, 23, 42, 20, 33, 28, 23))
        for x in (25, 32, 40, 48, 55):
            a.line((x, 29, 40, 51), a.rim, 2)
        a.disk((35, 44, 45, 53), a.light, outlined=True)
    elif motif == "milk":
        a.shape((34, 20, 46, 20, 46, 30, 53, 39, 52, 56, 28, 56, 27, 39, 34, 30))
        a.shape((32, 19, 48, 19, 48, 25, 32, 25), a.rim)
        a.shape((29, 42, 51, 42, 51, 49, 29, 49), a.rim)
        a.disk((37, 43, 42, 48))
    elif motif == "glass":
        a.line((44, 44, 58, 58), a.dark, 8)
        a.line((45, 44, 57, 56), a.light, 4)
        a.disk((23, 22, 53, 52), a.rim, outlined=True)
        a.disk((27, 26, 49, 48), a.dark)
        a.arc((30, 29, 47, 46), 189, 304, a.light)
    elif motif == "bomb":
        a.disk((23, 31, 56, 59), a.dark, outlined=True)
        a.arc((26, 33, 54, 57), 162, 278, a.rim)
        a.shape((34, 28, 45, 28, 45, 34, 34, 34), a.rim)
        a.line((40, 30, 46, 23, 55, 24), a.light, 3)
        a.sparkle(57, 23)
    elif motif == "ticket":
        a.shape((22, 28, 56, 25, 57, 32, 54, 37, 58, 41, 59, 48, 24, 53, 23, 45, 27, 41, 23, 37))
        a.line((44, 29, 45, 48), a.rim, 2)
        a.shape((33, 34, 35, 39, 40, 37, 36, 42, 38, 46, 33, 43, 29, 46, 30, 41, 26, 38, 31, 38), a.rim)
    elif motif == "chest":
        a.shape((21, 35, 27, 28, 52, 28, 59, 36, 57, 55, 24, 55), a.rim)
        a.line((23, 39, 57, 39), a.dark, 3)
        a.shape((36, 36, 44, 36, 44, 48, 36, 48))
    elif motif == "hearts":
        a.shape((22, 34, 28, 28, 34, 29, 40, 35, 46, 29, 52, 28, 58, 34, 58, 42, 40, 55, 22, 42), a.light)
        a.line((28, 37, 42, 44, 50, 36), a.rim, 3)
    elif motif == "anvil":
        a.shape((18, 30, 60, 30, 54, 39, 46, 41, 45, 51, 53, 53, 53, 57, 28, 57, 28, 53, 35, 50, 34, 41, 25, 39))
        a.line((28, 35, 49, 35), a.rim)
    else:
        return False
    return True


def draw_dungeon(a, motif):
    if motif == "tree":
        a.shape((20, 37, 25, 27, 33, 27, 40, 20, 50, 23, 59, 33, 58, 44, 49, 47, 45, 54, 46, 59, 34, 59, 35, 51, 31, 46, 22, 45))
        a.line((39, 54, 40, 33, 46, 29), a.rim, 3)
        a.line((40, 45, 31, 37), a.rim, 3)
    elif motif == "fang":
        a.shape((22, 30, 30, 22, 48, 21, 58, 30, 55, 38, 47, 37, 44, 51, 38, 58, 34, 43, 24, 40))
        a.line((35, 32, 34, 42, 24, 34), a.rim, 3)
        a.line((44, 34, 53, 30), a.rim, 3)
    elif motif == "fish":
        a.shape((22, 34, 32, 28, 47, 29, 57, 36, 56, 43, 46, 49, 32, 48, 22, 54, 25, 43, 20, 37))
        a.disk((43, 33, 50, 40), a.dark)
        a.arc((34, 33, 48, 46), 100, 246, a.rim)
    elif motif == "vine":
        a.shape((24, 49, 29, 36, 38, 31, 35, 26, 43, 20, 50, 23, 55, 34, 50, 45, 39, 48, 33, 58))
        a.line((29, 51, 37, 43, 45, 39, 47, 30), a.rim, 3)
        a.disk((42, 26, 50, 34), a.base, outlined=True)
    elif motif == "flame":
        a.shape((38, 19, 49, 32, 47, 39, 55, 35, 59, 45, 52, 54, 42, 58, 30, 55, 23, 45, 28, 34, 33, 39))
        a.shape((40, 37, 47, 43, 47, 49, 42, 54, 35, 52, 33, 47), a.rim)
    elif motif == "droplet":
        a.shape((40, 18, 44, 28, 55, 45, 53, 52, 46, 58, 34, 58, 27, 51, 26, 44, 36, 28))
        a.shape((40, 32, 49, 45, 47, 51, 40, 56, 34, 51, 32, 46), a.rim)
    elif motif == "eye":
        a.shape((18, 40, 28, 32, 40, 29, 52, 32, 62, 40, 52, 48, 40, 51, 28, 48))
        a.disk((32, 32, 48, 48), a.rim, outlined=True)
        a.disk((38, 35, 42, 45), a.dark)
        a.line((40, 26, 40, 20), a.light)
    elif motif == "hourglass":
        a.shape((24, 20, 56, 20, 55, 28, 47, 36, 43, 40, 48, 45, 55, 51, 56, 58, 24, 58, 25, 51, 34, 43, 37, 40, 34, 36, 25, 28))
        a.shape((31, 29, 49, 29, 40, 38), a.rim)
        a.shape((40, 45, 50, 54, 30, 54), a.rim)
    elif motif == "well":
        a.shape((23, 32, 57, 32, 55, 51, 48, 56, 30, 56, 25, 50), a.rim)
        a.disk((20, 24, 60, 43), a.light, outlined=True)
        a.disk((26, 28, 54, 38), a.dark)
        a.line((27, 47, 53, 47))
        a.line((35, 49, 35, 54))
        a.line((46, 48, 46, 54))
    elif motif == "crystal":
        a.shape((42, 18, 55, 29, 53, 49, 40, 59, 28, 46, 31, 27))
        a.shape((38, 29, 42, 21, 49, 29, 46, 46, 41, 55), a.rim)
        a.line((33, 27, 38, 29, 40, 55))
    elif motif == "blades":
        a.shape((22, 19, 32, 25, 50, 47, 53, 43, 58, 48, 53, 53, 50, 58, 44, 53, 47, 50, 25, 31))
        a.shape((58, 19, 55, 31, 33, 50, 36, 53, 30, 58, 25, 53, 22, 48, 27, 43, 30, 47, 48, 25))
    elif motif == "castle":
        a.shape((19, 29, 25, 29, 25, 36, 32, 36, 32, 23, 38, 23, 38, 35, 42, 35, 42, 23, 48, 23, 48, 36, 55, 36, 55, 29, 61, 29, 57, 56, 23, 56))
        a.shape((35, 55, 35, 47, 40, 41, 45, 47, 45, 55), a.dark)
    elif motif == "tower":
        a.shape((40, 17, 53, 34, 50, 37, 53, 57, 27, 57, 30, 37, 27, 34))
        a.shape((37, 51, 37, 41, 40, 35, 43, 41, 43, 51), a.dark)
        a.line((27, 52, 53, 52), a.rim, 3)
    elif motif == "lotus":
        a.shape((40, 22, 47, 33, 54, 30, 54, 40, 61, 42, 53, 53, 42, 57, 29, 52, 19, 42, 25, 39, 24, 30, 33, 33))
        a.shape((40, 33, 46, 42, 40, 49, 34, 42), a.rim)
    elif motif == "mountain":
        a.shape((18, 51, 29, 36, 35, 41, 44, 21, 61, 54, 19, 54), a.rim)
        a.shape((37, 36, 44, 22, 53, 39, 44, 35, 41, 38))
        a.sparkle(28, 25)
    elif motif == "turbine":
        a.disk((22, 22, 58, 58), a.light, outlined=True)
        a.disk((27, 27, 53, 53), a.dark)
        for x, y in ((40, 31), (49, 40), (40, 49), (31, 40)):
            a.disk((x - 4, y - 4, x + 4, y + 4), a.rim)
        a.disk((37, 37, 43, 43), a.light)
    elif motif in ("pillar", "inverted"):
        shape = (22, 49, 27, 49, 27, 34, 34, 34, 34, 20, 46, 20, 46, 34, 53, 34, 53, 49, 58, 49, 58, 56, 22, 56)
        if motif == "inverted":
            shape = tuple(value if i % 2 == 0 else 78 - value for i, value in enumerate(shape))
        a.shape(shape)
        a.disk((36, 35, 44, 43), a.rim, outlined=True)
    elif motif in ("web", "oceanweb"):
        a.shape((40, 20, 55, 28, 60, 40, 54, 53, 40, 59, 26, 53, 20, 40, 25, 28))
        for x, y in ((40, 20), (55, 28), (60, 40), (54, 53), (40, 59), (26, 53), (20, 40), (25, 28)):
            a.line((40, 40, x, y), a.base, 2)
        a.disk((28, 28, 52, 52), a.dark)
        if motif == "oceanweb":
            a.arc((31, 31, 49, 48), 185, 490, a.light, 2)
            a.disk((38, 38, 42, 42), a.light)
        else:
            a.disk((34, 35, 46, 47), a.rim, outlined=True)
            a.disk((37, 32, 43, 38), a.rim, outlined=True)
    elif motif == "crown":
        a.shape((20, 27, 31, 34, 40, 20, 49, 34, 60, 27, 55, 54, 25, 54))
        a.shape((36, 41, 40, 36, 44, 41, 40, 47), a.rim)
        a.line((25, 49, 54, 49), a.rim, 2)
    elif motif == "candle":
        a.arc((24, 23, 56, 62), 182, 355, a.light, 2)
        a.shape((33, 39, 46, 39, 46, 56, 33, 56))
        a.shape((40, 21, 47, 32, 43, 38, 36, 37, 32, 33), a.rim)
    elif motif == "skull":
        a.shape((24, 31, 31, 23, 49, 23, 56, 31, 56, 44, 50, 49, 49, 57, 31, 57, 30, 49, 24, 44))
        a.disk((28, 33, 38, 43), a.dark)
        a.disk((42, 33, 52, 43), a.dark)
        a.line((35, 53, 35, 57, 40, 57, 40, 53, 45, 53, 45, 57))
    elif motif == "anchor":
        a.disk((34, 20, 46, 32), a.light, outlined=True)
        a.disk((38, 24, 42, 28), a.base)
        a.line((40, 30, 40, 56), a.light, 4)
        a.line((30, 38, 50, 38), a.light, 3)
        a.arc((23, 35, 57, 57), 0, 180, a.light, 4)
        a.shape((20, 44, 29, 47, 25, 52))
        a.shape((60, 44, 51, 47, 55, 52))
    else:
        raise ValueError(f"Unknown entrance motif {motif}")


def draw_icon(icon):
    emblem = Emblem(icon.color)
    if not draw_shop(emblem, icon.motif):
        draw_dungeon(emblem, icon.motif)
    return emblem.finish()


def normalize(name):
    return "".join(letter for letter in name.lower() if letter.isascii() and letter.isalnum())


def build_labels(font):
    # Keep black outline coverage separate so adjacent glyph outlines never
    # draw over the preceding letter's ivory fill.
    layers = [[], []]
    glyphs = []
    for codepoint in CODEPOINTS:
        char = chr(codepoint)
        advance = round(64 * font.getlength(char))
        left, top, right, bottom = font.getbbox(char, anchor="ls", stroke_width=STROKE)
        if char.isspace():
            glyphs.append((codepoint, 0, 0, advance, None))
            continue
        index = len(layers[0])
        glyphs.append((codepoint, left, top, advance, index))
        for images, color, stroke in zip(layers, (OUTLINE, INK), (STROKE, 0), strict=True):
            alpha = Image.new("L", (right - left, bottom - top))
            ImageDraw.Draw(alpha).text((-left, -top), char, fill=255, font=font, anchor="ls",
                                       stroke_width=stroke, stroke_fill=255)
            image = Image.new("RGBA", alpha.size, (*color, 255))
            image.putalpha(alpha)
            images.append(image)
    return glyphs, layers


def kern_pairs(font):
    # Pairs with visible kerning in the English UI. Single glyph advance
    # remains correct for additional Latin characters in imported names.
    pairs = []
    advances = {codepoint: round(font.getlength(chr(codepoint)) * 64) for codepoint in range(33, 127)}
    for left, left_advance in advances.items():
        for right, right_advance in advances.items():
            width = round(font.getlength(chr(left) + chr(right), features=["-liga"]) * 64)
            adjust = width - left_advance - right_advance
            if adjust:
                pairs.append(((left << 8) | right, adjust))
    return pairs


def write_header(atlas, regions, glyphs, kerning):
    icon_regions, glint_regions, outline_regions, face_regions = regions
    lines = [
        "// Generated by tools/song_event_glyphs/build_entrance_atlas.py.",
        "// Enamel entrance glyphs and the song markers' DejaVu Sans at 2x.",
        f"inline constexpr int kAtlasWidth = {atlas.width};",
        f"inline constexpr int kAtlasHeight = {atlas.height};",
        "inline constexpr Icon kIcons[] = {",
    ]
    for icon, glint in zip(icon_regions, glint_regions, strict=True):
        lines.append(f"    {{ {{ {', '.join(map(str, icon))} }}, {{ {', '.join(map(str, glint))} }} }},")
    lines.extend(("};", "inline constexpr Alias kAliases[] = {"))
    aliases = {}
    for index, icon in enumerate(ICONS):
        for name in (icon.name, *icon.aliases):
            key = normalize(name)
            if key in aliases and aliases[key] != index:
                raise ValueError(f"Ambiguous entrance glyph {name}")
            aliases[key] = index
    for name, index in sorted(aliases.items()):
        lines.append(f'    {{ "{name}", {index} }},')
    lines.extend(("};", "inline constexpr Glyph kGlyphs[] = {"))
    for code, left, top, advance, index in glyphs:
        outline, face = (outline_regions[index], face_regions[index]) if index is not None else ((0,) * 4, (0,) * 4)
        lines.append(f"    {{ {code}, {left}, {top}, {advance}, "
                     f"{{ {', '.join(map(str, outline))} }}, {{ {', '.join(map(str, face))} }} }},")
    lines.extend(("};", "inline constexpr Kerning kKerning[] = {"))
    lines.extend(f"    {{ {pair}, {adjust} }}," for pair, adjust in kerning)
    lines.extend(("};", "inline constexpr std::string_view kEncodedPng[] = {"))
    png = io.BytesIO()
    atlas.save(png, format="PNG", optimize=True)
    lines.extend(f'    "{line}",' for line in textwrap.wrap(base64.b64encode(png.getvalue()).decode("ascii"), 96))
    lines.append("};")
    return "\n".join(lines) + "\n"


def preview(path, icons, font):
    # The first row is pasted from the existing, approved atlas.
    original = (ROOT / "combo/hud/SongEventGlyphAtlasData.inc").read_text()
    encoded = re.findall(r'"([A-Za-z0-9+/=]+)"', original.split("kEncodedPng")[1])
    song_atlas = Image.open(io.BytesIO(base64.b64decode("".join(encoded)))).convert("RGBA")
    song_icon = song_atlas.crop((218, 4, 271, 84))
    song_label = song_atlas.crop((445, 172, 698, 211))
    board = Image.new("RGBA", (1100, 646), (19, 24, 33, 255))
    brush = ImageDraw.Draw(board)
    heading = ImageFont.truetype(str(FONT_PATH), 29)
    caption = ImageFont.truetype(str(FONT_PATH), 18)
    brush.text((32, 24), "Shuffled entrance markers", font=heading, fill=INK)

    def row_with_marker(title, icon, label, y):
        brush.text((32, y + 12), title, font=caption, fill=(171, 186, 201))
        if icon:
            medium = icon.resize((icon.width // 2, icon.height // 2), Image.Resampling.LANCZOS)
            board.alpha_composite(medium, (275, y + (40 - medium.height) // 2))
            x = 275 + medium.width + 5
        else:
            x = 275
        medium = label.resize((label.width // 2, label.height // 2), Image.Resampling.LANCZOS)
        board.alpha_composite(medium, (x, y + (40 - medium.height) // 2))

    def label_image(name):
        left, top, right, bottom = font.getbbox(name, stroke_width=STROKE)
        image = Image.new("RGBA", (right - left, bottom - top))
        ImageDraw.Draw(image).text((-left, -top), name, font=font, fill=INK, stroke_width=STROKE, stroke_fill=OUTLINE)
        return image

    row_with_marker("Existing song event", song_icon, song_label, 82)
    icons_by_name = {descriptor.name: image for descriptor, image in zip(ICONS, icons, strict=True)}
    row_with_marker("Shuffled shop", icons_by_name["Zora Shop"], label_image("Zora Shop"), 130)
    row_with_marker("Shuffled dungeon", icons_by_name["Forest Temple"], label_image("Forest Temple"), 178)
    row_with_marker("Shuffled overworld", None, label_image("Kakariko Village"), 226)
    brush.line((32, 289, 1067, 289), fill=(53, 65, 80), width=1)
    small = ImageFont.truetype(str(FONT_PATH), 11)
    for n, (descriptor, icon) in enumerate(zip(ICONS, icons, strict=True)):
        x = 32 + (n % 11) * 95
        y = 306 + (n // 11) * 80
        board.alpha_composite(icon.resize((40, 40), Image.Resampling.LANCZOS), (x + 23, y))
        lines = textwrap.wrap(descriptor.name, width=14)
        for row, line in enumerate(lines):
            brush.text((x + 43, y + 43 + row * 13), line, font=small, fill=INK, anchor="mt")
    board.save(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--font", type=Path, default=FONT_PATH)
    parser.add_argument("--output", type=Path, default=ROOT / "combo/hud/EntranceMarkerAtlasData.inc")
    parser.add_argument("--preview", type=Path)
    args = parser.parse_args()

    font = ImageFont.truetype(pinned_input(args.font, FONT_SHA256), FONT_SIZE)
    icons = [draw_icon(icon) for icon in ICONS]
    glyphs, text_layers = build_labels(font)
    atlas, regions = pack((icons, [make_glint(icon) for icon in icons], *text_layers))
    args.output.write_text(write_header(atlas, regions, glyphs, kern_pairs(font)), encoding="utf-8")
    if args.preview:
        preview(args.preview, icons, font)


if __name__ == "__main__":
    main()
