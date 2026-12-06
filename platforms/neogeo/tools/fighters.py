"""Pack original sprites for roster entries that share a ROM combat profile."""

from PIL import Image

from tools.catalog.pack_state import CHARS, cached_config, opaque


def fighter_frames(folder, state, scale):
    frames = []
    for path in sorted(folder.glob(f"{state}_[0-9][0-9].png")):
        with Image.open(path) as image:
            rgba = image.convert("RGBA")
            rgba.putdata([pixel if opaque(pixel) else (0, 0, 0, 0) for pixel in rgba.getdata()])
            frames.append(rgba.resize(((rgba.width + scale - 1) // scale, (rgba.height + scale - 1) // scale),
                                      Image.Resampling.BOX))
    return frames


def pack_variant(art, slot, folder, states):
    folder = CHARS / folder
    config = cached_config(folder / "char.lua")
    # Type 2 artwork is already at the desktop resolution. Its anchor is
    # stored in world pixels, the same units as Type 1 art and the ROM.
    scale = 2 if config["Info"].get("Type") == 2 else 1
    frames = {state: fighter_frames(folder, state, scale) for state, _ in states}
    samples = [pixel[:3] for state_frames in frames.values() for frame in state_frames[:1]
               for pixel in list(frame.getdata())[::4] if pixel[3] >= 128]
    if not samples:
        raise ValueError(f"{folder.name} has no fighter artwork")
    sample = Image.new("RGB", (len(samples), 1))
    sample.putdata(samples)
    reference = sample.quantize(colors=15, dither=Image.Dither.NONE)
    colors = reference.getpalette()[:45]
    colors += colors[-3:] * (256 - len(colors) // 3)
    palette = Image.new("P", (1, 1))
    palette.putpalette(colors)
    name = f"neo_fighter_{slot}_art"
    entries = []
    for state, count in states:
        poses = frames[state]
        if not poses:
            entries.append("    {0},")
            continue
        section = config[state]
        ax, ay = int(section["XAlign"]), int(section["YAlign"])
        left, top = max(ax, 0), max(ay, 0)
        width = left + max(max(pose.width - ax, 0) for pose in poses)
        height = top + max(max(pose.height - ay, 0) for pose in poses)
        sheet = Image.new("RGBA", (width * count, height))
        # Keep the shared combat profile's frame count and sample this
        # character's artwork over the corresponding animation.
        for frame in range(count):
            source = poses[frame * len(poses) // count]
            sheet.paste(source, (frame * width + left - ax, top - ay))
        indices = sheet.convert("RGB").quantize(palette=palette, dither=Image.Dither.NONE)
        indexed = Image.new("P", sheet.size)
        indexed.putpalette([0, 0, 0] + colors[:45])
        indexed.putdata([1 + min(value, 14) if alpha >= 128 else 0
                         for value, alpha in zip(indices.getdata(), sheet.getchannel("A").getdata())])
        sprite = f"fighter_{slot}_{state}"
        art.add(sprite, indexed, width, height)
        shadow = "0"
        if state != "701":
            shadow = "&" + pack_shadow(art, sprite, indexed, width, height)
        entries.append(f"    {{ &{sprite}, {shadow}, {{ {left}, {top}, {width} }} }},")
    art.lines.extend([f"static const NeoFighterVisual {name}[] = {{", *entries, "};", ""])
    return name


def pack_shadow(art, name, sheet, width, height):
    shadow_height = max(1, height // 5)
    # Use the fighter's silhouette and a stippled rather than flat
    # shadow so the stage texture remains visible behind it.
    shadow = Image.new("P", (sheet.width, shadow_height))
    shadow.putpalette([0, 0, 0, 16, 16, 24])
    for fx in range(0, sheet.width, width):
        mask = sheet.crop((fx, 0, fx + width, height)).resize((width, shadow_height), Image.Resampling.NEAREST)
        shadow.paste(bytes_to_shadow(mask), (fx, 0))
    symbol = f"{name}_shadow"
    art.add(symbol, shadow, width, shadow_height)
    return symbol


def bytes_to_shadow(mask):
    data = bytes(1 if pixel and (i % mask.width + i // mask.width) % 2 else 0
                 for i, pixel in enumerate(mask.tobytes()))
    return Image.frombytes("P", mask.size, data)
