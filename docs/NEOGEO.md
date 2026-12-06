# Neo Geo build

Build the cartridge with Docker from the project root.

```sh
make -C platforms/neogeo compile
```

The build uses [ngdevkit](https://github.com/dciabrin/ngdevkit) in a Linux AMD64 container and writes `platforms/neogeo/out/HAMOOPI.neo`. The build also keeps `hamoopi.elf` with symbols for debugging. GitHub Actions uses the same Makefile and puts the cartridge in `HAMOOPI-neogeo-Release.zip`.

A local build uses `make -C platforms/neogeo rom` with ngdevkit, GNU Make 4.3 or newer, pkg-config, Python 3 with Pillow, Lua 5.4 and SoX. Run `make -C platforms/neogeo clean` to remove generated files.

## Run in RetroArch

Install the [Geolith core](https://docs.libretro.com/library/geolith/) and place the AES BIOS archive at `retroarch/system/aes.zip`. If RetroArch uses a custom BIOS directory, put `aes.zip` directly in the folder listed under **Settings > Directory > System/BIOS**. Keep the archive zipped. The open-source `aes.zip` supplied by ngdevkit works with this build.

Load `HAMOOPI.neo` in RetroArch or run the following command with RetroArch and Geolith installed locally.

```sh
make -C platforms/neogeo run
```

Set `RETROARCH` and `CORE` on the command line to point to a different RetroArch executable or Geolith library. The release includes the cartridge and requires a BIOS configured separately.

## Play

Select a fighter with Left or Right and confirm with A or Start. A single controller can select both fighters. Press B to unlock a fighter while the other player is choosing. The stage selector shows the original world map, a marker and a preview thumbnail for each arena. Use Left or Right to choose and A or Start to confirm.

| Input | Move |
|---|---|
| A | Light punch |
| B | Medium punch |
| A + B | Heavy punch |
| C | Light kick |
| D | Medium kick |
| C + D | Heavy kick |

At the end of the match, press Start for a rematch or B for fighter selection. The ROM uses the roster, stages and match defaults from the [shared Lua catalog](CATALOG.md) at build time.

## Fight debug HUD

Press **Start + Down** during a match to open the debug HUD. Release the buttons and press them again to cycle through the pages. The page after frame data hides the HUD.

| Page | Information |
|---|---|
| Status | Presentation rate against a 60 Hz video reference, round, phase, camera, fighter position, state, animation frame, life and special |
| Collision | Blue hurtboxes, red attack hitboxes and gold projectile hitboxes, plus facing and hitstop |
| Inputs | Eight recent inputs for each player, newest first, with directions in numpad notation |
| Frame data | Startup, active and recovery ticks for each fighter's current move |
