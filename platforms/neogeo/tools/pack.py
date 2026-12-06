#!/usr/bin/env python3
"""Convert the shared ROM art to the Neo Geo sprite and fix layers."""

from pathlib import Path
import shlex
import sys

from PIL import Image, ImageDraw, ImageFont, ImageOps

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT))

from tools.catalog.pack import load_catalog
from fighters import pack_shadow, pack_variant

TILE = 16
FIRST_TILE = 256
FIRST_PALETTE = 16


def neo_color(rgb):
    red, green, blue = (channel >> 3 for channel in rgb)
    return (((red & 1) << 14) | ((green & 1) << 13) | ((blue & 1) << 12) |
            ((red >> 1) << 8) | ((green >> 1) << 4) | (blue >> 1))


def neo_palette(image):
    colors = image.getpalette()[:48]
    # Pillow can produce short palettes for strips with fewer than 15 colors.
    # The hardware always advances by 16 color words per palette.
    colors += [0] * (48 - len(colors))
    return tuple(neo_color(rgb) for rgb in zip(colors[::3], colors[1::3], colors[2::3]))


class SpriteArt:
    def __init__(self):
        self.tiles = {bytes(TILE * TILE): 0}
        self.palettes = {}
        self.lines = []
        self.symbols = []

    @staticmethod
    def palette(image, palettes, first):
        slot = palettes.setdefault(neo_palette(image), first + len(palettes))
        if slot >= 255:
            raise ValueError("Neo Geo sprite palettes exceed the cartridge limit")
        return slot

    def write_palettes(self, name, palettes, storage):
        self.lines.append(f"{storage}const FightU16 {name}[] = {{")
        for palette in palettes:
            self.lines.append("    " + ", ".join(f"0x{color:04x}" for color in palette) + ",")
        self.lines.append("};")

    def add(self, name, sheet, width, height, palette_rows=0, stage=False):
        if (not palette_rows and sheet.mode != "P") or sheet.width % width or sheet.height % height:
            raise ValueError(f"{name} must be a sheet of {width}x{height} frames")
        cols = (width + TILE - 1) // TILE
        rows = (height + TILE - 1) // TILE
        if rows > 32 or cols > 255:
            raise ValueError(f"{name} exceeds Neo Geo sprite limits")

        # Only one stage is visible at a time. Each stage can use the same
        # portion of palette RAM after the palettes shared by every scene.
        palettes = {} if stage else self.palettes
        first = FIRST_PALETTE + len(self.palettes) if stage else FIRST_PALETTE
        slot = 0 if palette_rows else self.palette(sheet, palettes, first)
        group_height = palette_rows or rows
        tile_ids = []
        tile_palettes = []
        for y in range(0, sheet.height, height):
            for x in range(0, sheet.width, width):
                frame = sheet.crop((x, y, x + width, y + height))
                for col in range(cols):
                    tx = col * TILE
                    for start in range(0, rows, group_height):
                        end = min(start + group_height, rows)
                        strip = frame.crop((tx, start * TILE, tx + TILE, min(end * TILE, height)))
                        if palette_rows:
                            strip = index_colors(strip)
                            palette = self.palette(strip, palettes, first)
                            tile_palettes.extend([palette] * (end - start))
                        for row in range(end - start):
                            ty = row * TILE
                            tile = strip.crop((0, ty, TILE, ty + TILE)).tobytes()
                            tile_ids.append(self.tiles.setdefault(tile, len(self.tiles)) + FIRST_TILE)
        overrides = "0"
        if tile_palettes:
            overrides = f"{name}_palettes"
            self.lines.append(f"static const FightU8 {overrides}[] = {{")
            for offset in range(0, len(tile_palettes), 16):
                self.lines.append("    " + ", ".join(map(str, tile_palettes[offset:offset + 16])) + ",")
            self.lines.append("};")
        local_colors = f"{name}_colors" if stage else "0"
        if stage:
            self.write_palettes(local_colors, palettes, "static ")
        self.lines.append(f"static const FightU16 {name}_tiles[] = {{")
        for offset in range(0, len(tile_ids), 16):
            self.lines.append("    " + ", ".join(map(str, tile_ids[offset:offset + 16])) + ",")
        self.lines.extend((
            "};",
            f"const NeoImage {name} = {{ {name}_tiles, {overrides}, {local_colors}, "
            f"{width}, {cols}, {rows}, {slot}, {len(palettes) if stage else 0} }};",
            "",
        ))
        self.symbols.append(name)

    def group(self, name, sprites):
        entries = ", ".join("&" + symbol if symbol else "0" for symbol in sprites)
        self.lines.append(f"const NeoImage *const {name}[] = {{ {entries} }};")
        return f"extern const NeoImage *const {name}[];"

    def write(self, output, declarations):
        count = FIRST_TILE + len(self.tiles)
        if count > 65536:
            raise ValueError("Neo Geo art exceeds the 16-bit tile range")
        columns = 64
        capacity = 1 << (count - 1).bit_length()
        atlas = Image.new("P", (columns * TILE, capacity // columns * TILE))
        atlas.putpalette([value for index in range(256) for value in (index, index, index)])
        for data, tile in self.tiles.items():
            row, col = divmod(FIRST_TILE + tile, columns)
            atlas.paste(Image.frombytes("P", (TILE, TILE), data), (col * TILE, row * TILE))
        atlas.save(output / "sprites.gif", optimize=False)
        self.write_palettes("neo_palettes", self.palettes, "")
        (output / "src/neo_art.c").write_text('#include "neo_art.h"\n\n' + "\n".join(self.lines) + "\n")
        (output / "inc/neo_art.h").write_text("\n".join([
            "#ifndef HAMOOPI_NEO_ART_H", "#define HAMOOPI_NEO_ART_H",
            '#include "platform_neogeo.h"', f"#define NEO_PALETTE_COUNT {len(self.palettes)}",
            "extern const FightU16 neo_palettes[];",
            *(f"extern const NeoImage {name};" for name in self.symbols),
            *declarations, "#endif", "",
        ]))


def rows(res, name):
    for line in (res / f"{name}.res").read_text().splitlines():
        fields = shlex.split(line)
        if fields:
            yield fields


def index_colors(image, limit=15):
    """Reserve index zero for transparency and quantize only the visible pixels."""
    pixels = list(image.convert("RGBA").getdata())
    opaque = [pixel[:3] for pixel in pixels if pixel[3] >= 128]
    result = Image.new("P", image.size)
    palette = []
    if opaque:
        sample = Image.new("RGB", (len(opaque), 1))
        sample.putdata(opaque)
        indexed = sample.quantize(colors=limit, dither=Image.Dither.NONE)
        palette = indexed.getpalette()[:limit * 3]
        indices = iter(indexed.tobytes())
        result.putdata([1 + next(indices) if pixel[3] >= 128 else 0 for pixel in pixels])
    result.putpalette([0, 0, 0] + palette + [0] * (limit * 3 - len(palette)))
    return result


class FixArt:
    CELL = 8
    # Meter variants advance in two-pixel steps within an 8-pixel tile.
    METER_STEP = 2

    def __init__(self):
        self.sheet = Image.new("P", (16 * self.CELL, 256 * self.CELL))
        self.sheet.putpalette([value for index in range(256) for value in (index, index, index)])
        draw = ImageDraw.Draw(self.sheet)
        draw.fontmode = "1"
        font = ImageFont.truetype(str(ROOT / "data/system/arial.ttf"), 8)
        for code in range(33, 127):
            x, y = self.position(code)
            draw.text((x + 1, y + 1), chr(code), font=font, fill=2, anchor="lt")
            draw.text((x, y), chr(code), font=font, fill=1, anchor="lt")
        # Tiles 0–255 are reserved for text and the SDK's blank tile.
        self.tiles = {}
        self.header = ["#ifndef HAMOOPI_NEO_HUD_ART_H", "#define HAMOOPI_NEO_HUD_ART_H",
                       '#include "core/combat/fight_types.h"',
                       f"#define NEO_HUD_METER_STEP {self.METER_STEP}"]
        self.source = ['#include "neo_hud_art.h"', ""]
        self.palettes = []

    def debug_font(self):
        colors = Image.new("P", (1, 1))
        colors.putpalette([0, 0, 0, 240, 248, 255, 16, 24, 36])
        self.add_palette("debug", colors)
        glyphs = []
        for code in range(32, 127):
            x, y = self.position(code)
            tile = self.sheet.crop((x, y, x + self.CELL, y + self.CELL))
            data = bytes(1 if pixel == 1 else 2 for pixel in tile.tobytes())
            glyphs.append(self.tile(data))
        self.array("neo_debug_glyphs", "[1][95]", [glyphs])

    def position(self, tile):
        row, col = divmod(tile, 16)
        return col * self.CELL, row * self.CELL

    def tile(self, data):
        if data not in self.tiles:
            tile = 256 + len(self.tiles)
            x, y = self.position(tile)
            if y >= self.sheet.height:
                raise ValueError("Neo Geo HUD exceeds the fix tile limit")
            self.sheet.paste(Image.frombytes("P", (self.CELL, self.CELL), data), (x, y))
            self.tiles[data] = tile
        return self.tiles[data]

    def array(self, name, shape, rows):
        self.header.append(f"extern const FightU16 {name}{shape};")
        self.source.append(f"const FightU16 {name}{shape} = {{")
        self.source.extend("    { " + ", ".join(map(str, row)) + " }," for row in rows)
        self.source.extend(("};", ""))

    def index(self, name, frames):
        width, height = frames[0].size
        strip = Image.new("RGBA", (width, height * len(frames)))
        for i, frame in enumerate(frames):
            strip.paste(frame, (0, i * height))
        indexed = index_colors(strip)
        self.add_palette(name, indexed)
        return [indexed.crop((0, i * height, width, (i + 1) * height)) for i in range(len(frames))]

    def add_palette(self, name, indexed):
        self.palettes.append(neo_palette(indexed))
        self.header.append(f"#define NEO_HUD_{name.upper()}_PAL {len(self.palettes)}")

    def index_layers(self, name, layers, colors):
        palette = [0, 0, 0]
        indexed = []
        for layer, limit in zip(layers, colors):
            frame = index_colors(layer, limit)
            offset = len(palette) // 3 - 1
            palette.extend(frame.getpalette()[3:(limit + 1) * 3])
            indexed.append(frame.point([0] + list(range(offset + 1, offset + limit + 1)) + [0] * (255 - limit)))
        for frame in indexed:
            frame.putpalette(palette)
        self.add_palette(name, indexed[0])
        return indexed

    def frame_tiles(self, frame):
        cell = self.CELL
        return [self.tile(frame.crop((x, y, x + cell, y + cell)).tobytes())
                for y in range(0, frame.height, cell) for x in range(0, frame.width, cell)]

    def frames(self, name, frames):
        cell = self.CELL
        width, height = frames[0].size
        self.header.extend((f"#define NEO_HUD_{name.upper()}_COLS {width // cell}",
                            f"#define NEO_HUD_{name.upper()}_ROWS {height // cell}"))
        choices = self.index(name, frames)
        self.array(f"neo_hud_{name}", f"[{len(choices)}][{width * height // cell**2}]", (
            self.frame_tiles(frame) for frame in choices
        ))

    def meter(self, name, base, front, trail=None):
        cell = self.CELL
        width, height = base.size
        columns, rows = width // cell, height // cell
        levels = cell // self.METER_STEP + 1
        # Keep the red life gradient separate from the purple damage trail
        # when assigning the meter's 15 visible colors.
        layers = self.index(name, [base, front]) if trail is None else self.index_layers(
            name, [base, front, trail], (4, 8, 3))
        # Variants are grouped by trail width, then by fill width.
        cuts = [(fill, fill) for fill in range(levels)] if trail is None else [
            (fill, red) for red in range(levels) for fill in range(red + 1)
        ]
        self.header.extend((f"#define NEO_HUD_{name.upper()}_COLS {columns}",
                            f"#define NEO_HUD_{name.upper()}_ROWS {rows}",
                            f"#define NEO_HUD_{name.upper()}_VARIANTS {len(cuts)}"))
        tiles = []
        for reverse in (False, True):
            for x in range(0, width, cell):
                for fill, red in cuts:
                    variants = []
                    for y in range(0, height, cell):
                        box = (x, y, x + cell, y + cell)
                        tile = layers[0].crop(box)
                        bands = zip(layers[1:], (0, fill), (fill, red))
                        for layer, start, end in bands:
                            if end > start:
                                left, right = start * self.METER_STEP, end * self.METER_STEP
                                overlay = layer.crop((x + left, y, x + right, y + cell))
                                mask = Image.frombytes("L", overlay.size, overlay.tobytes())
                                tile.paste(overlay, (left, 0), mask.point([0] + [255] * 255))
                        if reverse:
                            tile = tile.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
                        variants.append(self.tile(tile.tobytes()))
                    tiles.append(variants)
        self.array(f"neo_hud_{name}", f"[{len(tiles)}][{rows}]", tiles)

    def write(self, output):
        self.array("neo_hud_colors", f"[{len(self.palettes)}][16]", (
            [f"0x{color:04x}" for color in palette] for palette in self.palettes
        ))
        self.header.append(f"#define NEO_HUD_PORTRAIT_PAL {len(self.palettes) + 1}")
        if len(self.palettes) + 2 >= 16:
            raise ValueError("Neo Geo HUD exceeds the fix palette limit")
        self.header.extend(("#endif", ""))
        (output / "inc/neo_hud_art.h").write_text("\n".join(self.header))
        (output / "src/neo_hud_art.c").write_text("\n".join(self.source))
        self.sheet.save(output / "font.gif", optimize=False)


def hud_asset(name, size):
    image = Image.open(ROOT / "data/system" / f"spr_{name}.png")
    return image.convert("RGBA").resize(size, Image.Resampling.BOX)


def hud_canvas(width, image, x=0, y=0):
    canvas = Image.new("RGBA", (width, 24))
    canvas.paste(image, (x, y))
    return canvas


def fighter_labels():
    _, roster, _, _ = load_catalog()
    font = ImageFont.truetype(str(ROOT / "data/system/arial.ttf"), 8)
    for _, name, _, _ in roster:
        for right in (False, True):
            label = Image.new("RGBA", (120, 8))
            draw = ImageDraw.Draw(label)
            left, top, right_edge, _ = draw.textbbox((0, 0), name, font=font, stroke_width=1)
            x = label.width - right_edge if right else -left
            draw.text((x, -top), name, font=font, fill="#ececec",
                      stroke_width=1, stroke_fill="#10101a")
            yield label


def menu_titles():
    font = ImageFont.truetype(str(ROOT / "data/system/arial.ttf"), 12)
    for title in ("Select your Character", "Select your Stage"):
        label = Image.new("RGBA", (144, 16))
        ImageDraw.Draw(label).text((72, 7), title, font=font, anchor="mm",
                                   fill="#ffffff", stroke_width=1, stroke_fill="#14131a")
        yield label


def write_fix_layer(output, miniatures):
    art = FixArt()
    # The desktop health frame is 550 px wide with a 56 px clock plaque.
    # Keep the clock in a separate four-tile block between the two gauges.
    frame = hud_canvas(272, hud_asset("bg_bar", (272, 20)))
    bezel = frame.crop((120, 0, 152, 24))
    life = frame.crop((152, 0, 272, 16))
    # Both health bars start at the clock and empty towards it.
    front = hud_canvas(124, hud_asset("energy_bar_full", (124, 20))).crop((6, 0, 126, 16))
    trail = hud_canvas(124, hud_asset("energy_red_bar_full", (124, 20))).crop((6, 0, 126, 16))
    art.meter("life", life, front, trail)

    digits = [hud_asset(f"num_{digit}", (16, 20)) for digit in range(10)]
    clocks = []
    for x in (0, 16):
        for digit in digits:
            clock = bezel.crop((x, 0, x + 16, 24))
            clock.alpha_composite(digit, (0, 0))
            clocks.append(clock)
    art.frames("clock", clocks)
    art.frames("names", list(fighter_labels()))
    art.frames("menu", list(menu_titles()))
    art.debug_font()

    special = hud_canvas(80, hud_asset("bg_bar_sp", (80, 20)), y=3)
    # Put the fill under the frame, where the three windows are transparent.
    fill = hud_canvas(64, hud_asset("bg_energy_bar_sp", (64, 7)), y=11)
    special_bar = special.crop((16, 0, 80, 24))
    fill = Image.alpha_composite(fill, special_bar)
    art.meter("special", special_bar, fill)
    stock_frame = special.crop((0, 0, 16, 24))
    stocks = []
    for frame in (stock_frame, stock_frame.transpose(Image.Transpose.FLIP_LEFT_RIGHT)):
        for digit in digits[:4]:
            stock = frame.copy()
            stock.alpha_composite(digit, (0, 4))
            stocks.append(stock)
    art.frames("stock", stocks)

    art.frames("pips", [hud_canvas(24, hud_asset(name, (20, 20)), 2, 2)
                       for name in ("mold_results", "result_win")])
    portrait_tiles = []
    portrait_colors = []
    for miniature in miniatures:
        image = Image.open(miniature).resize((16, 16), Image.Resampling.LANCZOS)
        portrait = index_colors(image)
        portrait_tiles.extend((art.frame_tiles(portrait),
                               art.frame_tiles(portrait.transpose(Image.Transpose.FLIP_LEFT_RIGHT))))
        portrait_colors.append([f"0x{color:04x}" for color in neo_palette(portrait)])
    art.array("neo_hud_portraits", f"[{len(portrait_tiles)}][4]", portrait_tiles)
    art.array("neo_hud_portrait_colors", f"[{len(portrait_colors)}][16]", portrait_colors)
    art.write(output)


def main(output):
    res = output / "res"
    art = SpriteArt()
    declarations = []
    _, roster, _, profiles = load_catalog()
    state_frames = {}
    for kind in ("tpl", "ryu"):
        moves, shadows, states = [], [], []
        for _, name, path, cols, rows8, *_ in rows(res, kind):
            state = name.rsplit("_", 1)[-1]
            if state.isdigit():
                width, height = int(cols) * 8, int(rows8) * 8
                image = Image.open(res / path)
                art.add(name, image, width, height)
                moves.append(name)
                shadows.append(pack_shadow(art, name, image, width, height) if state != "701" else None)
                states.append((state, image.width // width))
        declarations.extend((art.group(f"neo_{kind}_moves", moves),
                             art.group(f"neo_{kind}_shadows", shadows)))
        state_frames[kind] = states

    variants = [pack_variant(art, slot, folder, state_frames[kind]) if folder != profiles[kind][0] else "0"
                for slot, (folder, _, kind, _) in enumerate(roster)]
    art.lines.append(f"const NeoFighterVisual *const neo_fighter_variants[] = {{ {', '.join(variants)} }};")
    declarations.append("extern const NeoFighterVisual *const neo_fighter_variants[];")
    miniatures = []
    backdrops = []
    for resource, name, path, *_ in rows(res, "select_mini"):
        if resource == "WAV":
            continue
        image = Image.open(res / path)
        if name in ("select_backdrop", "versus_backdrop"):
            backdrops.append((name, image))
        elif name.startswith("select_portrait"):
            art.add(name, image, image.width, image.height, palette_rows=4)
        elif name == "versus_emblem":
            art.add(name, image, image.width, image.height)
        else:
            if name.startswith("select_mini"):
                miniatures.append(res / path)
            art.add(name, index_colors(image), image.width, image.height)
    for kind in ("spark", "splash_round", "splash_fight", "splash_win", "splash_end"):
        for _, name, path, width, height, *_ in rows(res, kind):
            art.add(name, Image.open(res / path), int(width) * 8, int(height) * 8)

    corners = Image.new("RGBA", (TILE * 12, TILE))
    for kind, color in enumerate(("#55baff", "#ff414d", "#ffda50")):
        corner = Image.new("RGBA", (4, 4))
        ImageDraw.Draw(corner).line([(0, 3), (0, 0), (3, 0)], fill=color, width=1)
        for flip in range(4):
            piece = ImageOps.mirror(corner) if flip & 1 else corner
            piece = ImageOps.flip(piece) if flip & 2 else piece
            corners.paste(piece, ((4 * kind + flip) * TILE, 0))
    art.add("debug_corner", index_colors(corners), TILE, TILE)

    previews = []
    stages = []
    for resource, name, path, *_ in rows(res, "stage"):
        if resource == "IMAGE":
            image = Image.open(res / path)
            thumb = Image.new("RGBA", (32, 32))
            thumb.paste(image.resize((32, 20), Image.Resampling.BOX), (0, 6))
            symbol = f"{name}_thumbnail"
            art.add(symbol, index_colors(thumb), 32, 32)
            previews.append(symbol)
            stages.append((name, image))
    declarations.append(art.group("neo_stage_thumbnails", previews))
    for name, image in backdrops + stages:
        columns = (image.width + TILE - 1) // TILE
        tile_rows = (image.height + TILE - 1) // TILE
        # A full-screen image owns the scene palette range. Leave as many
        # banks as possible for 16-pixel-wide regions of the original art.
        banks_per_column = (255 - FIRST_PALETTE - len(art.palettes)) // columns
        if banks_per_column < 1:
            raise ValueError(f"{name} has no room for scene palettes")
        group_height = (tile_rows + banks_per_column - 1) // banks_per_column
        art.add(name, image, image.width, image.height, palette_rows=group_height, stage=True)
    art.write(output, declarations)
    write_fix_layer(output, miniatures)


if __name__ == "__main__":
    main(Path(sys.argv[1]))
