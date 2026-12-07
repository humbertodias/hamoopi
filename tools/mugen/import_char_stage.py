#!/usr/bin/env python3
"""Import the JMugen Kung Fu Man and the Mountainside Temple stage."""

import struct
import zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
KFM = Path("/Volumes/4t/dev/repository/personal/jmugen/assets/chars/kfm")
STAGE = Path("/Volumes/4t/dev/repository/personal/jmugen/assets/stages")
DST = ROOT / "data/chars/kfm"
STAGE_DST = ROOT / "data/backgrounds/kfm"
MAGENTA = (255, 0, 255)
MAX_FRAMES = 30
MAX_BOXES = 9

# HAMOOPI state -> MUGEN action. Medium buttons reuse the light action.
# 603/605 and 311-316 are aliased by the engine and get no files.
MOVES = {
    100: 0, 410: 21, 420: 20, 601: 10, 200: 11, 602: 12,
    604: 40, 300: 41, 310: 43, 320: 42, 606: 47, 607: 5, 608: 6,
    450: 130, 250: 140,
    101: 200, 102: 200, 103: 210, 104: 230, 105: 230, 106: 240,
    151: 200, 152: 200, 154: 230, 155: 230, 156: 240,
    201: 400, 202: 400, 203: 410, 204: 430, 205: 430, 206: 440,
    301: 600, 302: 600, 303: 610, 304: 630, 305: 630, 306: 640,
    321: 600, 322: 600, 323: 610, 324: 630, 325: 630, 326: 640,
    501: 5000, 502: 5001, 503: 5002, 504: 5010, 505: 5011, 506: 5012,
    511: 5030, 512: 5031, 513: 5032, 507: 5070, 550: 5050, 551: 5061,
    552: 5120, 570: 5050, 571: 5080, 611: 181, 616: 190,
    700: 1000, 710: 1010, 720: 1050, 730: 1060,
    740: 3000, 750: 3050,
}
FALLBACK = {
    512: 5001, 513: 5002,
    710: 1000, 730: 1050, 552: 5110, 571: 5050, 550: 5060, 507: 5050,
    611: 195, 616: 195,
}
DAMAGE = {
    101: 50, 102: 100, 103: 150, 104: 50, 105: 100, 106: 150,
    151: 50, 152: 100, 154: 50, 155: 100, 156: 150,
    201: 50, 202: 100, 203: 150, 204: 50, 205: 100, 206: 150,
    301: 50, 302: 100, 303: 150, 304: 50, 305: 100, 306: 150,
    321: 50, 322: 100, 323: 150, 324: 50, 325: 100, 326: 150,
    700: 80, 710: 120, 720: 90, 730: 140, 740: 160, 750: 200,
}
FALL = {106, 156, 206, 730}
# Jumps come from the JMugen Kung Fu Man. The whole AIR action plays once
# and the last frame holds, so it does not restart in the air.
# kfm.cns: jump.neu y -8.4, jump.back x -2.55, jump.fwd x 2.5, yaccel 0.44.
# Horizontal speed is stored as an integer, so 2.5 and -2.55 become 2 and -2.
JUMP_HOLD = {300, 310, 320}
JUMP_PHYSICS = {300: (None, -8.4, 0.44), 310: (-2, -8.4, 0.44), 320: (2, -8.4, 0.44)}
SPECIALS = {
    700: ("Light Palm", [2, 3, 6], [1]),
    710: ("Strong Palm", [2, 3, 6], [3]),
    720: ("Light Knee", [6, 6], [4]),
    730: ("Strong Knee", [6, 6], [6]),
    740: ("Triple Palm", [2, 3, 6, 2, 3, 6], [1]),
    750: ("Smash Upper", [2, 1, 4, 2, 1, 4], [1]),
}


def u16(b, o):
    return struct.unpack_from("<H", b, o)[0]


def u32(b, o):
    return struct.unpack_from("<I", b, o)[0]


def i16(b, o):
    return struct.unpack_from("<h", b, o)[0]


def load_act(path):
    data = path.read_bytes()
    return [tuple(data[i:i + 3]) for i in range(0, 768, 3)]


def decode_pcx(blob, fallback_pal):
    if len(blob) < 128 or blob[0] != 0x0A:
        return None
    xmin, ymin, xmax, ymax = struct.unpack_from("<HHHH", blob, 4)
    width = xmax - xmin + 1
    height = ymax - ymin + 1
    if width < 1 or height < 1 or width > 2000 or height > 2000:
        return None
    bpp = blob[3]
    planes = blob[65]
    bpl = u16(blob, 66)
    if bpp != 8 or planes != 1 or bpl < width:
        return None
    raw = bytearray()
    i = 128
    need = bpl * height
    while len(raw) < need and i < len(blob):
        value = blob[i]
        i += 1
        if value >= 0xC0:
            count = value & 0x3F
            if i >= len(blob):
                break
            value = blob[i]
            i += 1
            raw.extend([value] * count)
        else:
            raw.append(value)
    if len(raw) < need:
        raw.extend([0] * (need - len(raw)))
    palette = fallback_pal
    if len(blob) >= 769 and blob[-769] == 0x0C:
        base = len(blob) - 768
        palette = [tuple(blob[base + n * 3:base + (n + 1) * 3]) for n in range(256)]
    rows = [bytes(raw[y * bpl:y * bpl + width]) for y in range(height)]
    return width, height, rows, palette


def load_sprites(folder, sff_name, act_name, share_portrait=True):
    sff = (folder / sff_name).read_bytes()
    act_path = folder / act_name
    palette = load_act(act_path if act_path.exists() else KFM / "kfm.act")
    sprites = []
    by_key = {}
    off = u32(sff, 24)
    while off and off + 32 <= len(sff) and len(sprites) < 400:
        nxt = u32(sff, off)
        length = u32(sff, off + 4)
        axis_x, axis_y = i16(sff, off + 8), i16(sff, off + 10)
        group, image = u16(sff, off + 12), u16(sff, off + 14)
        link = u16(sff, off + 16)
        data_off = u16(sff, off + 20)
        blob = b""
        if length:
            start = off + (data_off if data_off else 32)
            blob = sff[start:start + length]
        sprites.append({
            "group": group, "image": image, "axis": (axis_x, axis_y),
            "link": link, "blob": blob,
        })
        off = nxt
    for index, sprite in enumerate(sprites):
        decoded = decode_pcx(sprite["blob"], palette) if sprite["blob"] else None
        if decoded is None and sprite["link"]:
            source = sprites[sprite["link"]] if sprite["link"] < len(sprites) else None
            decoded = source.get("decoded") if source else None
        sprite["decoded"] = decoded
    # Body PCX palettes in this SFF are junk. The small portrait holds the real one.
    # The large portrait keeps its own palette.
    shared = None
    for sprite in sprites:
        if sprite["group"] == 9000 and sprite["image"] == 0 and sprite.get("decoded"):
            shared = sprite["decoded"][3]
    if shared and share_portrait:
        for sprite in sprites:
            decoded = sprite.get("decoded")
            if not decoded or (sprite["group"] == 9000 and sprite["image"] == 1):
                continue
            sprite["decoded"] = (decoded[0], decoded[1], decoded[2], shared)
    for sprite in sprites:
        if sprite.get("decoded"):
            by_key[(sprite["group"], sprite["image"])] = sprite
    return by_key


def parse_air(text):
    actions = {}
    number = None
    defaults = {1: [], 2: []}
    pending = None
    expect = None

    def boxes_for(kind):
        if pending is None or pending[kind] is None:
            return list(defaults[kind])
        return list(pending[kind])

    for raw in text.splitlines():
        line = raw.split(";", 1)[0].strip()
        if not line or line.lower() == "loopstart":
            continue
        if line.startswith("[Begin Action"):
            number = int(line.split("Action", 1)[1].strip(" []"))
            actions[number] = []
            defaults = {1: [], 2: []}
            pending = None
            expect = None
            continue
        if number is None:
            continue
        header = line.replace(" ", "")
        if header.startswith("Clsn") and ":" in header and "[" not in header:
            kind = 1 if header[4] == "1" else 2
            count = int(header.split(":", 1)[1])
            target_default = "Default" in header
            if target_default:
                defaults[kind] = []
                expect = ("default", kind, count, 0)
            else:
                if pending is None:
                    pending = {1: None, 2: None}
                pending[kind] = []
                expect = ("frame", kind, count, 0)
            continue
        if line.startswith("Clsn") and "[" in line and "=" in line:
            left, right = line.split("=", 1)
            kind = 1 if left.strip()[4] == "1" else 2
            coords = [int(part) for part in right.replace(" ", "").split(",")[:4]]
            if expect and expect[1] == kind and expect[3] < expect[2]:
                bucket = defaults[kind] if expect[0] == "default" else pending[kind]
                if len(bucket) < MAX_BOXES:
                    bucket.append(coords)
                expect = (expect[0], expect[1], expect[2], expect[3] + 1)
            continue
        parts = [part.strip() for part in line.split(",")]
        if len(parts) < 5 or number not in actions:
            continue
        try:
            group, image, ox, oy, ticks = (int(parts[0]), int(parts[1]),
                                            int(parts[2]), int(parts[3]), int(parts[4]))
        except ValueError:
            continue
        flags = ",".join(parts[5:]).upper()
        actions[number].append({
            "group": group, "image": image, "ox": ox, "oy": oy,
            "ticks": 8 if ticks < 1 else ticks,
            "h": "H" in flags, "v": "V" in flags,
            "hit": boxes_for(1)[:MAX_BOXES],
            "hurt": boxes_for(2)[:MAX_BOXES],
        })
        pending = None
        expect = None
    return actions


def paint(sprite, element):
    width, height, rows, palette = sprite["decoded"]
    grid = [bytearray(row) for row in rows]
    axis_x, axis_y = sprite["axis"]
    if element["h"]:
        grid = [bytearray(reversed(row)) for row in grid]
        axis_x = width - 1 - axis_x
    if element["v"]:
        grid.reverse()
        axis_y = height - 1 - axis_y
    colors = []
    for row in grid:
        out = bytearray()
        for index in row:
            if index == 0:
                out.extend(MAGENTA)
                continue
            color = palette[index] if index < len(palette) else MAGENTA
            if len(color) != 3:
                color = MAGENTA
            red, green, blue = color
            if (red, green, blue) == MAGENTA:
                red, blue = 254, 254
            out.extend((red, green, blue))
        colors.append(bytes(out))

    def mirror_box(box):
        x1, y1, x2, y2 = box
        if element["h"]:
            x1, x2 = -x2, -x1
        if element["v"]:
            y1, y2 = -y2, -y1
        if x1 > x2:
            x1, x2 = x2, x1
        if y1 > y2:
            y1, y2 = y2, y1
        return x1, y1, x2, y2

    return {
        "w": width, "h": height, "rgb": colors,
        "ax": axis_x - element["ox"], "ay": axis_y - element["oy"],
        "ticks": element["ticks"],
        "hit": [mirror_box(box) for box in element["hit"]],
        "hurt": [mirror_box(box) for box in element["hurt"]],
    }


def write_png(path, width, height, rgb_rows, color_key=False):
    """RGB rows. With color_key, magenta pixels are stored as alpha 0.

    The RGB stays magenta so the engine's color key still punches the hole
    after the sprite is scaled.
    """
    def chunk(tag, data):
        return (struct.pack(">I", len(data)) + tag + data
                + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF))

    if color_key:
        keyed = []
        transparent = bytes(MAGENTA)
        for row in rgb_rows:
            out = bytearray()
            for index in range(0, width * 3, 3):
                pixel = row[index:index + 3]
                out.extend(pixel)
                out.append(0 if pixel == transparent else 255)
            keyed.append(bytes(out))
        rgb_rows = keyed
    raw = b"".join(b"\x00" + row for row in rgb_rows)
    color_type = 6 if color_key else 2
    ihdr = struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0)
    png = (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr)
           + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))
    path.write_bytes(png)


def blank(width, height):
    row = bytes(MAGENTA) * width
    return [row for _ in range(height)]


def frame_name(state, frame):
    if frame < 10:
        return f"{state}_0{frame}.png"
    return f"{state}_{frame}.png"


def section_name(state, frame):
    if frame < 10:
        return f"{state}_0{frame}"
    return f"{state}_{frame}"


def build_frames(action, actions, sprites, keep=None):
    built = []
    missing = 0
    elements = actions.get(action, [])
    if keep is None:
        elements = elements[:MAX_FRAMES]
    else:
        elements = [elements[index] for index in keep if index < len(elements)]
    for element in elements:
        sprite = sprites.get((element["group"], element["image"]))
        if not sprite:
            missing += 1
            continue
        built.append(paint(sprite, element))
    return built, missing


def main():
    sprites = load_sprites(KFM, "kfm.sff", "kfm6.act")
    actions = parse_air((KFM / "kfm.air").read_text(encoding="latin1", errors="replace"))
    DST.mkdir(parents=True, exist_ok=True)
    for old in DST.glob("*.png"):
        old.unlink()

    exported = {}
    skipped = []
    missing_notes = []
    max_w = max_h = 0
    for state, action in MOVES.items():
        frames, missing = build_frames(action, actions, sprites)
        used = action
        if not frames and state in FALLBACK:
            used = FALLBACK[state]
            frames, missing = build_frames(used, actions, sprites)
        if not frames:
            skipped.append((state, action))
            continue
        if missing:
            missing_notes.append((state, used, missing, len(frames)))
        x_align = max([0] + [frame["ax"] for frame in frames])
        y_align = max([0] + [frame["ay"] for frame in frames])
        width = max(x_align + 1, max(x_align - frame["ax"] + frame["w"] for frame in frames))
        height = max(y_align + 1, max(y_align - frame["ay"] + frame["h"] for frame in frames))
        max_w, max_h = max(max_w, width), max(max_h, height)
        for index, frame in enumerate(frames):
            canvas = blank(width, height)
            paste_x = x_align - frame["ax"]
            paste_y = y_align - frame["ay"]
            for y, row in enumerate(frame["rgb"]):
                dest = paste_y + y
                if 0 <= dest < height:
                    canvas[dest] = (canvas[dest][:paste_x * 3] + row
                                    + canvas[dest][(paste_x + frame["w"]) * 3:])
            write_png(DST / frame_name(state, index), width, height, canvas, color_key=True)
        exported[state] = {
            "frames": frames, "x": x_align, "y": y_align, "action": used,
        }

    portrait = sprites.get((9000, 1)) or sprites.get((9000, 0))
    face = sprites.get((9000, 0)) or portrait
    for name, sprite in (("000_00.png", portrait), ("000_01.png", face)):
        if not sprite:
            continue
        width, height, rows, palette = sprite["decoded"]
        element = {"h": False, "v": False, "ox": 0, "oy": 0, "ticks": 1, "hit": [], "hurt": []}
        painted = paint(sprite, element)
        write_png(DST / name, painted["w"], painted["h"], painted["rgb"], color_key=True)

    char = ["return {",
            "    -- Kung Fu Man by Elecbyte. Imported from the JMugen sample character.",
            "",
            '    ["Info"] = {',
            '        ["Name"] = "Kung Fu Man",',
            '        ["Type"] = 1,',
            "",
            "    },"]
    for state in sorted(exported):
        info = exported[state]
        char.append(f'    ["{state}"] = {{')
        if state in DAMAGE:
            char.append(f'        ["Damage"] = {DAMAGE[state]},')
            char.append('        ["HitPause"] = 15,')
            if state in FALL and state < 700:
                char.append('        ["HitType"] = "Fall",')
        if state in JUMP_PHYSICS:
            hspeed, vspeed, gravity = JUMP_PHYSICS[state]
            if hspeed is not None:
                char.append(f'        ["Hspeed"] = {hspeed},')
            char.append(f'        ["Vspeed"] = {vspeed},')
            char.append(f'        ["Gravity"] = {gravity},')
        char.append(f'        ["XAlign"] = {info["x"]},')
        char.append(f'        ["YAlign"] = {info["y"]},')
        last = len(info["frames"]) - 1
        for index, frame in enumerate(info["frames"]):
            ticks = 99 if state in JUMP_HOLD and index == last else frame["ticks"]
            char.append(f'        ["FrameTime_{index:02d}"] = {ticks},')
        char.append("")
        char.append("    },")
    char.append("}")
    (DST / "char.lua").write_text("\n".join(char) + "\n", encoding="utf-8")

    boxes = ["return {"]
    for state in sorted(exported):
        for index, frame in enumerate(exported[state]["frames"]):
            boxes.append(f'    ["{section_name(state, index)}"] = {{')
            for number, box in enumerate(frame["hit"], 1):
                x1, y1, x2, y2 = box
                boxes.append(f'        ["HitBox{number:02d}x1"] = {x1},')
                boxes.append(f'        ["HitBox{number:02d}y1"] = {y1},')
                boxes.append(f'        ["HitBox{number:02d}x2"] = {x2},')
                boxes.append(f'        ["HitBox{number:02d}y2"] = {y2},')
            for number, box in enumerate(frame["hurt"], 1):
                x1, y1, x2, y2 = box
                boxes.append(f'        ["HurtBox{number:02d}x1"] = {x1},')
                boxes.append(f'        ["HurtBox{number:02d}y1"] = {y1},')
                boxes.append(f'        ["HurtBox{number:02d}x2"] = {x2},')
                boxes.append(f'        ["HurtBox{number:02d}y2"] = {y2},')
            boxes.append("")
            boxes.append("    },")
    boxes.append("}")
    (DST / "chbox.lua").write_text("\n".join(boxes) + "\n", encoding="utf-8")

    special = ["return {",
               "    -- Palm and knee are strikes. No projectile is spawned.",
               '    ["700"] = {',
               '        ["name"] = "Light Palm",',
               '        ["c1"] = 2,',
               '        ["c2"] = 3,',
               '        ["c3"] = 6,',
               '        ["b1"] = 1,',
               '        ["ThrowFireball"] = 0,',
               '        ["HitPause"] = 15,',
               "",
               "    },"]
    for state, (name, directions, buttons) in SPECIALS.items():
        if state == 700 or state not in exported:
            continue
        special.append(f'    ["{state}"] = {{')
        special.append(f'        ["name"] = "{name}",')
        for index, direction in enumerate(directions, 1):
            special.append(f'        ["c{index}"] = {direction},')
        for index, button in enumerate(buttons, 1):
            special.append(f'        ["b{index}"] = {button},')
        special.append('        ["HitPause"] = 15,')
        if state in FALL:
            special.append('        ["HitType"] = "Fall",')
        special.append("")
        special.append("    },")
    special.append("}")
    (DST / "special.lua").write_text("\n".join(special) + "\n", encoding="utf-8")

    images = len(list(DST.glob("*.png")))
    fight_frames = sum(len(info["frames"]) for info in exported.values())
    print(f"sprites {len(sprites)} actions {len(actions)}")
    print(f"states {len(exported)} fight_frames {fight_frames} pngs {images}")
    print(f"max canvas {max_w}x{max_h}")
    print("exported", sorted(exported))
    print("skipped", skipped)
    print("partial", missing_notes)
    if portrait:
        print("portrait", portrait["decoded"][0], portrait["decoded"][1])
    if face:
        print("face", face["decoded"][0], face["decoded"][1])


SCREEN_W = 320
SCREEN_H = 240
# Camera 0 sits 150 pixels in from the left, so the starting view matches JMugen.
VIEW_AT_ZERO = 150


def stage_layers():
    # Order is the draw order from kfm.def. Parallax uses the xscale pair.
    return [
        {"group": 0, "image": 0, "x": 0, "y": 0, "dx": 0.5, "dy": 0.5, "mask": False, "tile": 0, "alpha": None, "xscale": None},
        {"group": 10, "image": 0, "x": 0, "y": 181, "dx": 0.78, "dy": 0.75, "mask": False, "tile": 0, "alpha": None, "xscale": (1.0, 1.75)},
        {"group": 11, "image": 0, "x": 0, "y": 10, "dx": 1.1115, "dy": 0.75, "mask": False, "tile": 0, "alpha": None, "xscale": (1.425, 1.0)},
        {"group": 1, "image": 1, "x": 0, "y": 239, "dx": 0.8, "dy": 0.75, "mask": True, "tile": 1, "alpha": 128, "xscale": None},
        {"group": 1, "image": 0, "x": 0, "y": 11, "dx": 0.8, "dy": 0.75, "mask": True, "tile": 1, "alpha": None, "xscale": None},
        {"group": 15, "image": 0, "x": 0, "y": 180, "dx": 0.8, "dy": 0.75, "mask": True, "tile": 1, "alpha": None, "xscale": None},
        {"group": 15, "image": 0, "x": 0, "y": 11, "dx": 0.8, "dy": 0.75, "mask": True, "tile": 1, "alpha": None, "xscale": None},
    ]


def stage_color(palette, index):
    color = palette[index] if index < len(palette) else (0, 0, 0)
    if len(color) != 3:
        return (0, 0, 0)
    red, green, blue = color
    if (red, green, blue) == MAGENTA:
        return (254, 0, 254)
    return (red, green, blue)


def blend(dst, src, alpha):
    return tuple((src[channel] * alpha + dst[channel] * (256 - alpha)) // 256 for channel in range(3))


def paint_stage_pixel(frame, x, y, color, alpha):
    if not (0 <= x < SCREEN_W and 0 <= y < SCREEN_H):
        return
    if alpha is None:
        frame[y][x] = color
    else:
        frame[y][x] = blend(frame[y][x], color, alpha)


def draw_stage_sprite(frame, sprite, layer, camera):
    width, height, rows, palette = sprite["decoded"]
    axis_x, axis_y = sprite["axis"]
    origin_x = layer["x"] - axis_x + camera * layer["dx"] + SCREEN_W / 2
    origin_y = layer["y"] - axis_y
    if layer["xscale"]:
        top, bottom = layer["xscale"]
        for row_index in range(height):
            scale = top + row_index * ((bottom - top) / height)
            strip = max(1.0, width * abs(scale))
            delta = scale * layer["dx"]
            start = origin_x + (delta - layer["dx"]) * camera
            while start > 0:
                start -= strip
            dest_y = int(origin_y + row_index)
            row = rows[row_index]
            while start < SCREEN_W:
                for dest in range(int(strip)):
                    src = min(width - 1, int(dest * width / strip))
                    index = row[src]
                    if layer["mask"] and index == 0:
                        continue
                    paint_stage_pixel(frame, int(start) + dest, dest_y, stage_color(palette, index), layer["alpha"])
                start += strip
        return
    spacing = max(1, width)
    start = origin_x
    if layer["tile"]:
        start = origin_x % spacing
        if start > 0:
            start -= spacing
    stops = SCREEN_W if layer["tile"] else start + 1
    while start < stops:
        for row_index, row in enumerate(rows):
            dest_y = int(origin_y) + row_index
            for column, index in enumerate(row):
                if layer["mask"] and index == 0:
                    continue
                paint_stage_pixel(frame, int(start) + column, dest_y, stage_color(palette, index), layer["alpha"])
        if not layer["tile"]:
            break
        start += spacing


def render_stage(sprites, camera):
    frame = [[(0, 0, 0) for _ in range(SCREEN_W)] for _ in range(SCREEN_H)]
    for layer in stage_layers():
        sprite = sprites.get((layer["group"], layer["image"]))
        if sprite and sprite.get("decoded"):
            draw_stage_sprite(frame, sprite, layer, camera)
    return frame


def export_stage():
    sprites = load_sprites(STAGE, "kfm.sff", "kfm.act", share_portrait=False)
    STAGE_DST.mkdir(parents=True, exist_ok=True)
    width = SCREEN_W + (150 - (-150))
    canvas = blank(width, SCREEN_H)
    center = render_stage(sprites, 0)
    for y, row in enumerate(center):
        raw = b"".join(bytes(pixel) for pixel in row)
        canvas[y] = canvas[y][:VIEW_AT_ZERO * 3] + raw + canvas[y][(VIEW_AT_ZERO + SCREEN_W) * 3:]
    for camera in range(1, 151):
        column = render_stage(sprites, camera) 
        dest = VIEW_AT_ZERO + SCREEN_W - 1 + camera
        for y, row in enumerate(column):
            pixel = bytes(row[-1])
            canvas[y] = canvas[y][:dest * 3] + pixel + canvas[y][(dest + 1) * 3:]
    for camera in range(-1, -151, -1):
        column = render_stage(sprites, camera)
        dest = VIEW_AT_ZERO + camera
        for y, row in enumerate(column):
            pixel = bytes(row[0])
            canvas[y] = canvas[y][:dest * 3] + pixel + canvas[y][(dest + 1) * 3:]
    write_png(STAGE_DST / "000_00.png", width, SCREEN_H, canvas)
    (STAGE_DST / "config.lua").write_text(
        "\n".join([
            "return {",
            "    [\"DATA\"] = {",
            "        [\"MapPosX\"] = 0,",
            "        [\"MapPosY\"] = 0,",
            "    },",
            "    -- Floor is the MUGEN zoffset. Spawns match p1startx -70 and p2startx 70",
            "    -- inside the camera-0 view, which begins 150 pixels into this image.",
            "    ARENA = { floor_y = 200, left_x = 15, right_x = 605, p1_x = 240, p2_x = 380 },",
            "}",
            "",
        ]),
        encoding="utf-8",
    )
    print(f"stage {width}x{SCREEN_H} sprites {len(sprites)}")


if __name__ == "__main__":
    main()
    export_stage()
