# Match settings

Desktop, Switch, PS4, PS5, WebAssembly, Genesis, and SNES share the settings for round count, time, and starting health and special meter for each player. Desktop, Switch, PS4, PS5, and WebAssembly read the `CONFIG` table in `SETUP.lua`. Genesis and SNES use cartridge SRAM. On either console, Player 1 opens the settings with **Up + Start** before either fighter is confirmed.

The defaults are three rounds, 99 seconds, 1000 health and zero special meter. A rematch reapplies these starting settings. Between rounds of the same match, health refills and special meter carries over. Display, audio, and controller bindings are configured by each platform.

The [Lua catalog](CATALOG.md) defines match defaults and selects the fighters and stages. SDL builds read it at startup. The Genesis, SNES and Neo Geo builds use it to generate the roster, art and match defaults that go into each ROM.

Use [the match settings tool](../tools/match-settings/README.md) to import and export settings between `SETUP.lua` and Genesis or SNES SRAM saves. It is built with the desktop game and included in the Linux, Steam Deck, macOS and Windows release ZIPs.
