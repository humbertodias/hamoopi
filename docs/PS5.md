# PlayStation 5 build

The PS5 build uses the desktop game and SDL3 backend, including the Lua catalog, menus, assets and settings. It links the [OpenAGC SDL3 port](https://github.com/OpenAGC/SDL3/blob/37ff89ab9233e49a39b362b2023cab64520d9cca/docs/README-ps5.md) and the [public PS5 Payload SDK v0.50](https://github.com/ps5-payload-dev/sdk/releases/tag/v0.50). SDL uses the PS5 software framebuffer, native audio and controller drivers. The picture keeps the game's 4:3 aspect ratio inside the 1080p output.

## Build

Run from the repository root.

```sh
make -C platforms/ps5 compile
```

Docker builds the signed native title and stages it at `platforms/ps5/out/PPSA80211/`. The same command writes two ZIP files in `platforms/ps5/out/`.

- `HAMOOPI-ps5-Release.zip` contains the native title, payload ELF, assets and companion `libc.prx`.
- `HAMOOPI-libretro-ps5-Release.zip` contains the static `cores/hamoopi_libretro.a` and its assets for a PS5 frontend. See the [libretro build guide](LIBRETRO.md#consoles).

GitHub Actions uses the same Makefile and includes both ZIPs in tagged releases.

With the SDK, LLVM, CMake, Make, Git and ZIP installed locally, run `make -C platforms/ps5 package PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk`. Use the `elf` target to compile without packaging.

## Run on the console

You need a PS5 environment that already scans `/data/homebrew` for title folders. Docker and the SDK are build-time dependencies on the computer.

1. Take the `PPSA80211/` folder from `platforms/ps5/out/` or extract it from the release ZIP on your computer.
2. Copy that folder to `/data/homebrew/PPSA80211/` with FTP or the console file manager. An exFAT USB stick uses the same layout at `/mnt/usb0/homebrew/PPSA80211/`.
3. Confirm the title files and the game data are side by side. The folder name and the `titleId` in `param.json` are both `PPSA80211`. The name on screen is HAMOOPI.

   ```text
   /data/homebrew/PPSA80211/
   ├── eboot.bin
   ├── eboot.elf
   ├── sce_module/
   │   └── libc.prx
   ├── sce_sys/
   │   ├── icon0.png
   │   └── param.json
   ├── SETUP.lua
   └── data/
       ├── catalog.lua
       ├── backgrounds/
       ├── chars/
       └── system/
   ```

4. Let the scanner register the folder, then start HAMOOPI from the home screen. `eboot.bin` is the signed native title, and `sce_module/libc.prx` is the clean-room companion it loads. Connect a DualSense. The game opens the desktop menus. `eboot.elf` remains the payload build for the Homebrew Loader.

## Debug shortcuts

The fight reads the same debug keys as the desktop build. On this package the keyboard driver is not available, so the first controller sends those keys while its touchpad is held. A button pressed with the touchpad does not also move, attack, pause, or leave the match. The touchpad by itself does nothing. Toggles register once per press. Energy and FPS changes repeat while the button stays down. The shortcuts are read once the match has been on screen for 15 frames.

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

Create still leaves the match, and Options still pauses, when the touchpad is not held. Options or Cross leaves the editor and returns to the menu.

The game looks beside `eboot.bin` for assets and falls back to `/data/homebrew/PPSA80211/` when the launcher supplies a different base directory. The game needs write access to save changes to `SETUP.lua` from the options menu.

### Startup checks

| Symptom | What to check |
|---|---|
| The scanner does not list the game | Confirm `eboot.bin` and `sce_sys/param.json` sit directly inside `/data/homebrew/PPSA80211/`, with no extra folder around them, and that `titleId` is `PPSA80211`. |
| The icon reports CE-100008-9 | `eboot.bin` is still a payload ELF. Rebuild the package so `eboot.bin` starts with the FSELF magic and `sce_module/libc.prx` is beside it. |
| The icon reports CE-108255-1 | The process started and then died. `eboot.bin` and `sce_module/libc.prx` must be mode 0755 on the console; a copy over FTP often lands as 0644. A fault inside `eboot.bin` during `SDL_Init` is `sceKeyboardInit`: a native title stubs that call, and the IME calls, so they are not imported. |
| The title stays on a black screen | The shell hides its splash before the first frame. Game files are read from `/app0/`. `access()` returns EPERM there, so the title probes `SETUP.lua` with `open()` and changes directory to `/app0`. The native title writes `/data/hamoopi/hamoopi.log`, or `/download0/hamoopi.log` when that directory cannot be created. |
| Startup reports a configuration error or missing assets | Check that `SETUP.lua` and `data/catalog.lua` are at the paths shown above, then verify that the full `data/` directory was copied. |
| Settings revert after exiting | Check that the game can write to `SETUP.lua` and its parent directory. |
| The game exits before showing a menu | If your launcher displays logs, capture the first SDL error. Successful video initialization reports `SDL video driver: ps5`. |

The folder layout was verified in the build. On a PS5 the menu is on screen and playable. The 640×480 frame is copied into the window, and the scanout draws that frame at 2× (1280×960), centered in the 1920×1080 picture.
