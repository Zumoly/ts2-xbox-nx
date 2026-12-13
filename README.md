### TimeSplitters 2 for Nintendo Switch

![License: MIT](https://img.shields.io/badge/license-MIT-blue) ![Platform: Nintendo Switch](https://img.shields.io/badge/platform-Nintendo%20Switch-red) ![No game data](https://img.shields.io/badge/game%20data-not%20included-lightgrey)

An unofficial port of the original Xbox game **TimeSplitters 2** (Free Radical Design, 2002)
to a hacked Nintendo Switch. It is not an emulator: a script lifts the game's x86 code to C
and builds it as a native Switch program. The Xbox GPU commands go to Vulkan (NVK).

> **This repository has no game code and no game data.** You build the program from your
> **own** copy of the game. No ready-made build is published.

## Status (December 2026, work in progress)

Tested on a real Switch (handheld):

| What | State |
|---|---|
| Boot, intro, main menu, profiles, saves | works |
| Arcade, story mode | plays |
| Right stick, vertical aim | works; up looks up (INVERT CAMERA UP/DOWN in the port menu reverses it) |
| Gyro aim | works on hardware; L or R3 on the same controller turns it on and off. Each player aims with their own controller's gyro (build 13, untested on hardware yet) |
| Controllers | up to four: the console in handheld, Joy-Con pairs, Pro Controllers. Any controller opens the port menu and the cheat list |
| Four-player split screen | each view stays in its quarter (build 13: the NV2A window clip is applied; before, the last player's sky covered the other views). Checked in a PC test build, untested on hardware yet |
| Cheats | hold **−** in a level: GOD MODE, INFINITE AMMO, REFILL HEALTH (player 1; works on hardware). `CLX_CHEATS=0` in `clx_env.txt` turns the list off |
| Rumble | off for now |
| Network multiplayer | no |

## What you need

- Your **own** copy of the game for the original Xbox: the **Europe** disc, Rev 1
  (En, Fr, De, Es, It). Its `default.xbe` must have this SHA-1:
  `ba348d7458b7cb265ecb8201cd7cc4a1c75928fa`. The build script stops on any other file.
- A PC with Docker to build on: 16 GB of RAM and about 20 GB of free disk.
- A Switch with [Atmosphère](https://github.com/Atmosphere-NX/Atmosphere) and hbmenu, and
  about 2 GB free on the microSD card.

## How to build

1. Unpack your disc image to a folder, for example with
   [extract-xiso](https://github.com/XboxDev/extract-xiso), and check the SHA-1 of
   `default.xbe`.
2. Clone this repository.
3. Build in Docker:

   ```bash
   docker build -t ts2x-build .
   docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -e VARIANTS=vulkan \
     -v "$PWD:/src" -v "/path/to/ts2-disc:/xbe:ro" \
     ts2x-build ./build_from_xbe.sh /xbe/default.xbe
   ```

   The script checks the XBE, makes the homebrew icon and the loading logo from it, lifts the
   x86 code to C and builds the Vulkan NRO.
4. Copy `out/sdmc/switch/ts2x/` to `sdmc:/switch/ts2x/` on the SD card, and your unpacked
   disc (`default.xbe`, `data/`, `music/`) to `sdmc:/switch/ts2x/game/`.
5. Start `ts2x-vulkan.nro` from hbmenu with **title takeover** (hold R while starting a game),
   so the port gets the full memory.

The from-scratch build path is inherited from the port this one started from and has not yet
been re-run end to end for TS2 from a fresh clone. Reports are welcome.

**Do not share what you build:** it contains code generated from the game.

## Controls

- **Players**: each controller is a player in the order it connects, up to four. The
  console's attached Joy-Cons count as one.
- **− and + together**: opens the port menu, at any time in game. It has the render scale,
  aspect, FXAA, FPS counter, volume, vertical aim inversion, and gyro on/off, sensitivity
  and axis flips. While the menu is open the game gets no input. **−** or **B** closes it
  and saves `clx_options.txt`.
- **L or R3**: turns gyro aim on or off for that controller's player (GYRO AIM must be on in the port menu).
- **Hold −** (in a level): the cheat list. `CLX_CHEATS=0` in `clx_env.txt` turns it off.
- The game's own controls are unchanged from the Xbox version.

## Settings

- Port menu in game: press **−** and **+** together (see Controls).
- `sdmc:/switch/ts2x/clx_options.txt`: render scale per mode, aspect, FXAA, anisotropic
  filtering, FPS counter, volume, gyro.
- `sdmc:/switch/ts2x/clx_env.txt`: runtime switches. `RECOMP_ASYNC_IO=1` is required.
  `CLX_GYRO_SCALE` (default 1) scales the gyro on top of the menu's sensitivity;
  `CLX_GYRO_ZOOM=0` keeps the gyro on all the time.
- Clocks: if you run a clock manager (sys-clk, Horizon OC), set this game's clocks in its
  profile; the port's own clock lines are then ignored.

## How it works

- `xboxrecomp/`: the lifter (x86 → C) and the runtime: Xbox kernel, NV2A GPU → Vulkan,
  MCPX audio, USB pad. Vendored from sp00nznet's xboxrecomp, with changes from earlier ports.
- `config/`: function seeds and split-function merges found for TS2's `default.xbe`.
- `src/recomp_manual.c`: hand-written replacements for a few game and XDK library functions
  (the right-stick getter, the view-angle update for the gyro).
- `switch/`: the Switch build script and the default `clx_env.txt`.

The code base is a retarget of the
[TimeSplitters: Future Perfect port](https://github.com/Zumoly/tsfp-xbox-nx), which started
from [conker-lr-recomp](https://github.com/rashevskyv/conker-lr-recomp). Some pages in
`docs/` still describe those ports.

## Licence

MIT for the port's own code ([LICENSE](LICENSE)); third-party parts and their licences are in
[THIRD_PARTY.md](THIRD_PARTY.md). TimeSplitters 2 belongs to its owners. Nothing from the game
is in this repository.
