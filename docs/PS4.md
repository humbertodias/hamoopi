# PlayStation 4 build

The PS4 build uses the desktop game and SDL3 backend, including the Lua catalog, menus, assets and settings. It cross-compiles with [OpenOrbis](https://github.com/OpenOrbis/OpenOrbis-PS4-Toolchain/releases/tag/v0.5.4) and packages a homebrew PKG. SDL draws the 640×480 software frame. VideoOut scans that frame out at 2× (1280×960), centered in the 1920×1080 picture, on four threads that overlap the next update. Sprites at least 256 pixels wide are copied with the color key. Narrower sprites, including the fight frames, stay on SDL. SDL_mixer fills the buffers and sceAudioOut plays them. Upstream SDL3 has no Orbis audio driver.

## Build

Run from the repository root with Docker. The image is linux/amd64.

```sh
make -C platforms/ps4 compile
```

The PKG is `platforms/ps4/out/HAMOOPI.pkg`. The same step writes `platforms/ps4/out/HAMOOPI-ps4-Release.zip`. Title id is `HAMO00001`.

With the OpenOrbis toolchain, Clang, LLD, CMake and Make installed locally, run `make -C platforms/ps4 package OO_PS4_TOOLCHAIN=/path/to/PS4Toolchain`. Use the `elf` target to compile without packaging.

## Install

Install `HAMOOPI.pkg` on a jailbroken PS4 with the package installer. The game, `SETUP.lua` and `data/` are inside the package and load from `/app0`.

A copy of `SETUP.lua` is written to `/data/hamoopi/` when that directory can be created. The options menu saves there. Assets stay in `/app0`.

Assets are read from `/app0` by absolute path. The package directory itself cannot be the working directory. When `/data/hamoopi` can, `SETUP.lua` is copied there and that directory becomes the working directory for saved settings. Startup also writes `/data/hamoopi/boot.log`.

## Controls

The first two DualShock controllers are player one and player two. The D-pad and the left stick move. Cross, Circle, Square, Triangle, L1 and R1 are the six attack buttons, in that order, using the binds in `SETUP.lua`. Options is Start. Options or Cross leaves the editor and returns to the menu.

The fight reads the same debug keys as the desktop build. Hold the touchpad on the first DualShock, then press another button. That button does not also move, attack, pause, or leave the match. The touchpad by itself does nothing. Toggles register once per press. Energy and FPS changes repeat while the button stays down. The shortcuts are read once the match has been on screen for 15 frames.

| Hold the touchpad and press | Desktop key | Effect |
|---|---|---|
| R1 | F2 | Show or hide hitboxes and hurtboxes |
| L1 | F1 | Show or hide the debug overlay |
| Square | F3 | Show or hide the input display |
| Triangle | F4 | Show or hide frame data |
| Cross | F5 | Lower P1 energy |
| Circle | F6 | Raise P1 energy |
| L2 | F7 | Lower P2 energy |
| R2 | F8 | Raise P2 energy |
| L3 | F9 | Set the frame rate to 1 |
| R3 | F10 | Lower the frame rate by 1, down to 1 |
| D-pad left | F11 | Raise the frame rate by 1, up to 60 |
| D-pad right | F12 | Set the frame rate to 60 |
