# Build

Run these commands from the repository root. The rows with a build image use Docker.

| Platform | Command | Main output | Build image |
| --- | --- | --- | --- |
| PlayStation 4 | `make -C platforms/ps4 compile` | `platforms/ps4/out/HAMOOPI.pkg` and `HAMOOPI-ps4-Release.zip` | [Dockerfile.ps4](../platforms/ps4/Dockerfile.ps4) |
| PlayStation 5 | `make -C platforms/ps5 compile` | `platforms/ps5/out/PPSA80211/` and `HAMOOPI-ps5-Release.zip` | [Dockerfile.ps5](../platforms/ps5/Dockerfile.ps5) |
| Nintendo Switch | `make -C platforms/switch compile` | `build-switch/HAMOOPI.nro` | [Dockerfile.switch](../platforms/switch/Dockerfile.switch) |
| Web (WebAssembly) | `make -C platforms/wasm compile` | `build-wasm/HAMOOPI.html` | [Dockerfile.wasm](../platforms/wasm/Dockerfile.wasm) |
| Mega Drive / Genesis | `make -C platforms/genesis compile` | `platforms/genesis/out/rom.bin` | [Dockerfile.genesis](../platforms/genesis/Dockerfile.genesis) |
| Super Nintendo | `make -C platforms/snes compile` | `platforms/snes/out/HAMOOPI.sfc` | [Dockerfile.snes](../platforms/snes/Dockerfile.snes) |
| Neo Geo | `make -C platforms/neogeo compile` | `platforms/neogeo/out/HAMOOPI.neo` | [Dockerfile.neogeo](../platforms/neogeo/Dockerfile.neogeo) |
| RetroArch | `make -C platforms/libretro` | `platforms/libretro/out/` | Native CMake build |

Each platform document describes how to run the build and what a tagged release contains.

## Project layout

- `src/core/combat/` contains the shared simulation, match rules and settings codec.
- `src/presentation/` contains shared camera, HUD and animation helpers.
- `src/config/` contains the C Lua readers. `src/game/` contains the SDL application, including its scenes and SDL adapter.
- `platforms/` contains the platform backends and build files. Genesis, SNES and Neo Geo share their ROM roster code in `platforms/rom/`.
- `data/` is the source for the Lua catalog, characters, stages and assets. The ROM builds use `tools/catalog/` to generate C and assets under each platform's `out/` directory.

## Core tests

Run the core tests with a C compiler and CMake. Fixed C fixtures in `tests/fixtures/` make this build independent of SDL, Lua and the console SDKs.

```sh
cmake -S tests -B build-core-tests
cmake --build build-core-tests
ctest --test-dir build-core-tests --output-on-failure
```
