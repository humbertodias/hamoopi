# PlayStation 5 build

The PS5 build uses the desktop game and SDL3 backend, including the Lua catalog, menus, assets and settings. It links the [OpenAGC SDL3 port](https://github.com/OpenAGC/SDL3/blob/37ff89ab9233e49a39b362b2023cab64520d9cca/docs/README-ps5.md) and the [public PS5 Payload SDK v0.50](https://github.com/ps5-payload-dev/sdk/releases/tag/v0.50). SDL uses the PS5 software framebuffer, native audio and controller drivers. The picture keeps the game's 4:3 aspect ratio inside the 1080p output.

## Build

Run from the repository root.

```sh
make -C platforms/ps5 compile
```

Docker cross-compiles `build-ps5/HAMOOPI.elf` and creates a ready-to-copy directory at `platforms/ps5/out/HAMOOPI/`. It also creates `platforms/ps5/out/HAMOOPI-ps5-Release.zip` for distribution. GitHub Actions uses the same Makefile and includes the ZIP in tagged releases.

With the SDK, LLVM, CMake, Make, Git and ZIP installed locally, run `make -C platforms/ps5 package PS5_PAYLOAD_SDK=/path/to/ps5-payload-sdk`. Use the `elf` target to compile without packaging.

## Run on the console

You need a PS5 environment that already supports homebrew and a launcher that can open PS5 ELF files from local storage. This release is launched through that environment. Docker and the SDK are build-time dependencies on the computer.

1. Take the `HAMOOPI/` folder from `platforms/ps5/out/` or extract it from the release ZIP on your computer.
2. Use your homebrew environment's file manager or transfer tool to copy the entire `HAMOOPI/` folder into `/data/homebrew/` on the console.
3. Confirm that the executable, game data and settings are side by side in a single folder.

   ```text
   /data/homebrew/HAMOOPI/
   ├── HAMOOPI.elf
   ├── SETUP.lua
   └── data/
       ├── catalog.lua
       ├── backgrounds/
       ├── chars/
       └── system/
   ```

4. Connect a DualSense, open the ELF-compatible launcher and select `/data/homebrew/HAMOOPI/HAMOOPI.elf`. The game opens the desktop menus.

The game looks beside the ELF for assets and falls back to `/data/homebrew/HAMOOPI/` when the launcher supplies a different base directory. The game needs write access to save changes to `SETUP.lua` from the options menu.

### Startup checks

| Symptom | What to check |
|---|---|
| The launcher cannot find or open the game | Select the extracted `HAMOOPI.elf` and confirm that the launcher handles PS5 ELF files. |
| Startup reports a configuration error or missing assets | Check that `SETUP.lua` and `data/catalog.lua` are at the paths shown above, then verify that the full `data/` directory was copied. |
| Settings revert after exiting | Check that the game can write to `SETUP.lua` and its parent directory. |
| The game exits before showing a menu | If your launcher displays logs, capture the first SDL error. Successful video initialization reports `SDL video driver: ps5`. |

The ELF and folder contents were verified in the build. Startup on a physical PS5 is pending validation.
