#!/usr/bin/env python3
"""Convert the shared packed art and PCM samples to SNES ROM data."""

import os
import re
import shlex
import struct
import subprocess
import wave
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[3]
OUT = Path(os.environ["SNES_BUILD_DIR"])
CATALOG_RES = OUT / "res"
TILE_BYTES = 32
SYSTEM_ART = ROOT / "data" / "system"


def tile_data(image):
    """Encode eight rows of four SNES bitplanes."""
    pixels = list(image.getdata())
    planes = [bytearray() for _ in range(2)]
    for row in range(8):
        for bit in range(4):
            value = sum(((pixels[row * 8 + x] >> bit) & 1) << (7 - x) for x in range(8))
            planes[bit // 2].append(value)
    return planes[0] + planes[1]


def palette_data(colors):
    return b"".join(struct.pack("<H", (r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10))
                    for r, g, b in colors)


def indexed_palette(image):
    colors = image.getpalette()[:48]
    return palette_data(list(zip(colors[0::3], colors[1::3], colors[2::3])))


class Resources:
    def __init__(self):
        self.data = bytearray()
        self.asm = ['.include "hdr.asm"']
        self.declarations = {}
        self.blobs = {}

    def blob(self, name, data, c_type="u8"):
        key = (c_type, bytes(data))
        if key in self.blobs:
            return self.blobs[key]
        if not data or len(data) > 0x8000:
            raise ValueError(f"{name} does not fit a LoROM bank")
        self.asm.extend((f'.section "{name}" superfree', f"{name}:",
                         f'.incbin "graphics.bin" skip {len(self.data)} read {len(data)}', ".ends"))
        self.data.extend(data)
        self.declarations[name] = c_type
        self.blobs[key] = name
        return name

    def finish(self):
        (OUT / "graphics.bin").write_bytes(self.data)
        (OUT / "graphics.asm").write_text("\n".join(self.asm) + "\n")

    def source(self, name, includes, lines):
        references = set(re.findall(r"\b\w+\b", "\n".join(lines)))
        declarations = [f"extern const {kind} {symbol}[];"
                        for symbol, kind in self.declarations.items() if symbol in references]
        text = [*(f'#include "{header}"' for header in includes), "", *declarations, "", *lines]
        (OUT / "src" / f"{name}.c").write_text("\n".join(text) + "\n")


def asset(path):
    return CATALOG_RES / path


def manifest(name):
    return [shlex.split(line) for line in asset(f"{name}.res").read_text().splitlines()
            if line and not line.startswith("#")]


def rgba_art(image):
    rgba = image.convert("RGBA")
    if image.mode == "P" and "transparency" in image.info:
        return rgba
    rgba.putdata([(r, g, b, 0 if r > 248 and g < 8 and b > 248 else a)
                  for r, g, b, a in rgba.getdata()])
    return rgba


def index_art(images):
    colors = [pixel[:3] for image in images for pixel in image.getdata() if pixel[3] >= 128]
    sample = Image.new("RGB", (len(colors) or 1, 1))
    if colors:
        sample.putdata(colors)
    palette = sample.quantize(colors=15).getpalette()[:45]
    rgb = list(zip(palette[0::3], palette[1::3], palette[2::3]))
    indices = {color: 1 + min(range(len(rgb)), key=lambda i: sum((a - b) ** 2 for a, b in zip(color, rgb[i])))
               for color in set(colors)}
    indexed = []
    for image in images:
        result = Image.new("P", image.size)
        result.putpalette([0, 0, 0] + palette)
        result.putdata([indices[pixel[:3]] if pixel[3] >= 128 else 0 for pixel in image.getdata()])
        indexed.append(result)
    return indexed


def art_tiles(image):
    return b"".join(tile_data(image.crop((x, y, x + 8, y + 8)))
                    for y in range(0, image.height, 8) for x in range(0, image.width, 8))


def obj_frame(resources, name, image):
    # OBJ characters are addressed as a 16-tile-wide grid. Reserve the
    # first ten tile rows (40 small OBJ cells) on each fighter's VRAM page.
    atlas = bytearray(160 * TILE_BYTES)
    free = {(x, y) for y in range(5) for x in range(8)}
    cells = {(x, y) for y in range(0, image.height, 16) for x in range(0, image.width, 16)
             if image.crop((x, y, x + 16, y + 16)).getbbox()}
    if len(cells) > len(free):
        raise ValueError(f"{name} exceeds the space reserved per fighter")
    pieces = []
    end = 0

    def pack(x, y, slot_x, slot_y, size):
        nonlocal end
        tile = slot_y * 32 + slot_x * 2
        # Bias the flipped offset to fit partial cells at the edge of a frame.
        pieces.extend((x, image.width - size - x + 16, y, tile | (size == 32)))
        for dy in range(size // 8):
            for dx in range(size // 8):
                start = (tile + dy * 16 + dx) * TILE_BYTES
                box = (x + dx * 8, y + dy * 8, x + dx * 8 + 8, y + dy * 8 + 8)
                atlas[start:start + TILE_BYTES] = tile_data(image.crop(box))
                end = max(end, start + TILE_BYTES)

    # Coalesce filled 2x2 groups into 32x32 OBJs to reduce OAM work.
    large_slots = iter((x, y) for y in (0, 2) for x in (0, 2, 4, 6))
    def row_order(cell):
        return cell[1], cell[0]

    for x, y in sorted(cells, key=row_order):
        group = {(x + dx, y + dy) for dx in (0, 16) for dy in (0, 16)}
        if group <= cells and (slot := next(large_slots, None)) is not None:
            sx, sy = slot
            pack(x, y, sx, sy, 32)
            cells -= group
            free -= {(sx + dx, sy + dy) for dx in (0, 1) for dy in (0, 1)}

    for (x, y), (sx, sy) in zip(sorted(cells, key=row_order), sorted(free, key=row_order)):
        pack(x, y, sx, sy, 16)
    if not pieces:
        return "{ 0, 0, 0, 0 }"
    tiles = resources.blob(f"{name}_tiles", atlas[:end])
    coords = resources.blob(f"{name}_pieces", bytes(pieces))
    return f"{{ {tiles}, {coords}, {end}, {len(pieces) // 4} }}"


def sprites(resources, name, entries):
    lines = []
    headers = ['#include "sprites.h"']
    art = []
    for _, symbol, path, w, h, *_ in entries:
        if name in ("ryu", "tpl") and symbol[-3:].isdigit():
            art.append(f"    &{symbol},")
        sheet = Image.open(asset(path))
        w, h = int(w) * 8, int(h) * 8
        if sheet.mode != "P" or sheet.width % w or sheet.height % h:
            raise ValueError(f"{path} must contain a grid of indexed sprite frames")
        palette = resources.blob(f"{symbol}_palette", indexed_palette(sheet), "u16")
        frames = []
        for y in range(0, sheet.height, h):
            for x in range(0, sheet.width, w):
                frame = sheet.crop((x, y, x + w, y + h))
                if name == "portraits":
                    frame = frame.resize((80, 80), Image.Resampling.NEAREST)
                frames.append(obj_frame(resources, f"{symbol}_frame_{len(frames)}", frame))
        lines.extend((f"static const SnesObjFrame {symbol}_frames[] = {{",
                      *(f"    {frame}," for frame in frames), "};",
                      f"const SnesSpriteDefinition {symbol} = {{ {symbol}_frames, {palette} }};"))
        headers.append(f"extern const SnesSpriteDefinition {symbol};")
    if art:
        lines.extend((f"const SnesSpriteDefinition *const {name}_sprites[] = {{", *art, "};"))
    resources.source(name, ["sprites.h"], lines)
    (OUT / f"{name}.h").write_text("\n".join(headers) + "\n")


def background(resources, name, path, wide):
    sheet = Image.open(asset(path))
    if not wide:
        x = (sheet.width - 256) // 2
        sheet = sheet.crop((x, 0, x + 256, 224))
    tiles = {bytes(TILE_BYTES): 0}
    tilemap = bytearray()
    # Each 32x32 quadrant is consecutive in SNES VRAM.
    for quadrant in range(0, sheet.width, 256):
        for y in range(0, 256, 8):
            for x in range(quadrant, quadrant + 256, 8):
                tile = bytes(tile_data(sheet.crop((x, y, x + 8, y + 8))))
                tilemap += struct.pack("<H", tiles.setdefault(tile, len(tiles)))
    char_data = b"".join(tiles)
    if len(char_data) > 0x6000:
        raise ValueError(f"{name} exceeds the background tile area")
    tile_symbol = resources.blob(f"{name}_tiles", char_data)
    map_symbol = resources.blob(f"{name}_map", tilemap)
    palette = resources.blob(f"{name}_palette", indexed_palette(sheet), "u16")
    return f"const Background {name} = {{ {tile_symbol}, {map_symbol}, {palette}, {len(char_data)}, {int(wide)} }};"


def banner(resources, name, image):
    # Keep the overlay within the SNES text layer and the per-frame DMA budget.
    image.thumbnail((136, 40), Image.Resampling.NEAREST)
    width, height = (image.width + 7) // 8, (image.height + 7) // 8
    pixels = Image.new("P", (width * 8, height * 8))
    pixels.paste(image, ((pixels.width - image.width) // 2, (pixels.height - image.height) // 2))
    tiles = resources.blob(f"{name}_tiles", art_tiles(pixels))
    palette = resources.blob(f"{name}_palette", indexed_palette(image).ljust(32, bytes(1)), "u16")
    return f"const BannerArt {name} = {{ {tiles}, {palette}, {width}, {height} }};"


def fighter_slots(entries):
    strip = Image.new("RGBA", (112, 32))
    slot = rgba_art(Image.open(asset("gfx/select_slot.png")))
    for index, (_, _, path, *_) in enumerate(entries):
        sprite = rgba_art(Image.open(asset(path)))
        strip.alpha_composite(slot, (index * 40, 0))
        strip.alpha_composite(sprite.resize((24, 24), Image.Resampling.NEAREST), (4 + index * 40, 4))
    return index_art([strip])[0]


def banners(resources):
    groups = ("splash_round", "splash_fight", "splash_end", "splash_win", "select_mini")
    lines = []
    for group in groups:
        for kind, name, path, *_ in manifest(group):
            if (group == "select_mini" and name != "versus_emblem") or kind not in ("SPRITE", "IMAGE"):
                continue
            image = Image.open(asset(path))
            lines.append(banner(resources, name, image.crop(image.getbbox())))
    miniatures = [entry for entry in manifest("select_mini") if entry[1].startswith("select_mini")]
    lines.append(banner(resources, "select_fighters", fighter_slots(miniatures)))
    resources.source("banners", ["platform_snes.h"], lines)


def interface(resources, miniatures, header):
    font = ImageFont.load_default_imagefont()
    glyphs = bytearray(TILE_BYTES)
    for char in range(32, 127):
        tile = Image.new("P", (8, 8))
        draw = ImageDraw.Draw(tile)
        draw.text((2, -2), chr(char), 5, font=font)
        draw.text((1, -2), chr(char), 1, font=font)
        glyphs += tile_data(tile)
    for fill in range(9):
        for trail in range(fill, 9):
            tile = Image.new("P", (8, 8))
            draw = ImageDraw.Draw(tile)
            draw.rectangle((0, 0, 7, 7), fill=5)
            draw.rectangle((0, 1, 7, 6), fill=4)
            if trail:
                draw.rectangle((0, 1, trail - 1, 6), fill=3)
            if fill:
                draw.rectangle((0, 1, fill - 1, 6), fill=1)
                draw.rectangle((0, 1, fill - 1, 1), fill=2)
            glyphs += tile_data(tile)
    for name, path in (
        ("PIP_EMPTY", SYSTEM_ART / "spr_mold_results.png"),
        ("PIP_WIN", SYSTEM_ART / "spr_result_win.png"),
        ("SELECT_CURSOR_A", asset("gfx/select_cursor_a.png")),
        ("SELECT_CURSOR_B", asset("gfx/select_cursor_b.png")),
        ("SELECT_LOCK_A", asset("gfx/select_mark_a.png")),
        ("SELECT_LOCK_B", asset("gfx/select_mark_b.png")),
        ("STAGE_MARK", asset("gfx/select_map_marker.png")),
    ):
        image = rgba_art(Image.open(path))
        if name == "STAGE_MARK":
            image = image.crop(image.getbbox())
        image = image.resize((8, 8), Image.Resampling.BOX)
        icon = Image.new("P", (8, 8))
        shades = []
        for r, g, b, alpha in image.getdata():
            brightness = max(r, g, b)
            shade = 1
            if name == "PIP_EMPTY":
                shade = 3 if brightness >= 76 else 0
            elif name in ("PIP_WIN", "STAGE_MARK") and brightness >= 155:
                shade = 2
            shades.append(shade if alpha >= 40 else 0)
        icon.putdata(shades)
        header.append(f"#define UI_{name} {len(glyphs) // TILE_BYTES}")
        glyphs += tile_data(icon)
    cap = Image.new("P", (8, 8))
    draw = ImageDraw.Draw(cap)
    draw.line((4, 0, 7, 0), fill=3)
    draw.line((3, 1, 3, 6), fill=1)
    draw.line((4, 7, 7, 7), fill=5)
    header.append(f"#define UI_BAR_CAP {len(glyphs) // TILE_BYTES}")
    glyphs += tile_data(cap)
    header.append(f"#define INTERFACE_TILES {len(glyphs) // TILE_BYTES}")
    resources.blob("interface_tiles", glyphs)

    portraits = []
    for i, (_, _, path, *_) in enumerate(miniatures):
        art = rgba_art(Image.open(asset(path))).resize((16, 16), Image.Resampling.NEAREST)
        portraits.append(banner(resources, f"hud_portrait_{i}", index_art([art])[0]))
    portraits.append("const BannerArt *const hud_portraits[] = { " + ", ".join(
        f"&hud_portrait_{i}" for i, _ in enumerate(miniatures)) + " };")
    resources.source("hud_art", ["platform_snes.h"], portraits)


def sprite_frames(entry):
    _, _, path, width, height, *_ = entry
    sheet = rgba_art(Image.open(asset(path)))
    w, h = int(width) * 8, int(height) * 8
    return [sheet.crop((x, y, x + w, y + h))
            for y in range(0, sheet.height, h) for x in range(0, sheet.width, w)]


def effects(resources, header):
    # An actor uses the first ten tile rows of each OBSEL page. Put effects in the
    # six remaining rows and upload them once while the screen is blank.
    pages = [Image.new("P", (128, 48)) for _ in range(2)]
    cell_count = 0

    def place(image):
        nonlocal cell_count
        page, cell = divmod(cell_count, 24)
        row, col = divmod(cell, 8)
        cells = image.width // 16
        if page >= len(pages) or col + cells > 8:
            raise ValueError("Static SNES effects exceed the reserved OBJ space")
        pages[page].paste(image, (col * 16, row * 16))
        cell_count += cells
        return page * 256 + 160 + row * 32 + col * 2

    projectile = sprite_frames(next(row for row in manifest("ryu") if row[1] == "ryu_701"))
    packed_count = min(len(projectile), 10)
    shots = index_art([projectile[i * len(projectile) // packed_count].resize((32, 16), Image.Resampling.BOX)
                       for i in range(packed_count)])
    projectile_tiles = [place(shot) for shot in shots]
    resources.blob("projectile_palette", indexed_palette(shots[0]), "u16")
    projectile_tiles = [projectile_tiles[i * packed_count // len(projectile)] for i in range(len(projectile))]

    shadow_tiles = []
    for width in (18, 24, 32):
        shadow = Image.new("P", (32, 16))
        ImageDraw.Draw(shadow).ellipse(((32 - width) // 2, 6, (32 + width) // 2 - 1, 11), fill=1)
        shadow_tiles.append(place(shadow))

    spark_frames = []
    for size, entry in zip((12, 14, 16), manifest("spark")):
        for frame in sprite_frames(entry):
            frame.thumbnail((size, size), Image.Resampling.BOX)
            canvas = Image.new("RGBA", (16, 16))
            canvas.paste(frame, ((16 - frame.width) // 2, (16 - frame.height) // 2))
            spark_frames.append(canvas)
    sparks = index_art(spark_frames)
    spark_tiles = [place(spark) for spark in sparks]
    resources.blob("spark_palette", indexed_palette(sparks[0]), "u16")

    for name, coords in (("BOX_HORIZONTAL", (0, 0, 15, 0)), ("BOX_VERTICAL", (0, 0, 0, 15))):
        tile = Image.new("P", (16, 16))
        ImageDraw.Draw(tile).line(coords, fill=7)
        header.append(f"#define OBJ_{name} {place(tile)}")
    for i, page in enumerate(pages):
        resources.blob(f"effect_tiles_{i}", art_tiles(page))
    for name, tiles in (("projectile", projectile_tiles), ("shadow", shadow_tiles), ("spark", spark_tiles)):
        header.append(f"static const u16 {name}_obj_tiles[] = {{ " + ", ".join(map(str, tiles)) + " };")


def encode_sound(path, output):
    # SNESMOD's streaming pitch is in 2 kHz steps. Downsample to mono 8 kHz.
    with wave.open(str(path)) as source:
        if source.getsampwidth() != 2:
            raise ValueError(f"{path} must use 16-bit PCM")
        rate, channels = source.getframerate(), source.getnchannels()
        samples = struct.unpack(f"<{source.getnframes() * channels}h",
                                source.readframes(source.getnframes()))
    mono = []
    for i in range(len(samples) // channels * 8000 // rate):
        first = i * rate // 8000 * channels
        last = (i + 1) * rate // 8000 * channels
        mono.append(sum(samples[first:last]) // (last - first))
    wav = output.with_suffix(".wav")
    with wave.open(str(wav), "wb") as target:
        target.setparams((1, 2, 8000, 0, "NONE", "not compressed"))
        target.writeframes(struct.pack(f"<{len(mono)}h", *mono))
    tool = Path(os.environ["PVSNESLIB_HOME"]) / "devkitsnes" / "tools" / "snesbrr"
    subprocess.run([tool, "-e", wav, output], check=True, stdout=subprocess.DEVNULL)
    return output.read_bytes()


def audio(resources):
    lines = []
    largest = 0
    wave_paths = {name: path for collection in ("stage", "select_mini")
                  for kind, name, path, *_ in manifest(collection) if kind == "WAV"}
    root = ROOT / "src"
    sample_list = ROOT / "platforms" / "rom" / "sound_assets.inc"
    sound_assets = dict(re.findall(r"^SOUND_ASSET\(\s*(\w+)\s*,\s*(\w+)\s*\)$",
                                   sample_list.read_text(), re.MULTILINE))
    events = (root / "core" / "combat" / "fight_events.h").read_text()
    cues = (root / "presentation" / "sound_cues.h").read_text()
    for cue in re.findall(r"^    ((?:FIGHT_SOUND|SOUND_CUE)_\w+)(?: = FIGHT_SOUND_COUNT)?,$",
                          events + cues, re.MULTILINE):
        name = sound_assets[cue]
        data = encode_sound(asset(wave_paths[name]), OUT / f"{name}.brr")
        largest = max(largest, len(data))
        sample = resources.blob(f"sfx_{name}", data)
        lines.append(f"    {{ {sample}, {len(data)} }},")
    resources.source("samples", ["audio.h"], [
        "const Sample samples[SOUND_CUE_COUNT] = {", *lines, "};",
        f"const u8 sound_pages = {(largest + 255) // 256 + 1};",
    ])


def main():
    resources = Resources()
    for name in ("ryu", "tpl"):
        sprites(resources, name, manifest(name))
    sprites(resources, "portraits", [entry for entry in manifest("select_mini")
                                     if entry[1].startswith("select_portrait")])
    screens = [background(resources, name, path, group == "stage")
               for group in ("stage", "select_mini") for kind, name, path, *_ in manifest(group)
               if kind == "IMAGE" and name not in ("select_slot", "select_stage_banner", "versus_emblem")]
    resources.source("screens", ["platform_snes.h"], screens)
    header = ["#ifndef HAMOOPI_SNES_VIDEO_ART_H", "#define HAMOOPI_SNES_VIDEO_ART_H"]
    miniatures = [entry for entry in manifest("select_mini") if entry[1].startswith("select_mini")]
    interface(resources, miniatures, header)
    effects(resources, header)
    (OUT / "video_art.h").write_text("\n".join(header + ["#endif", ""]))
    banners(resources)
    audio(resources)
    resources.finish()


if __name__ == "__main__":
    main()
