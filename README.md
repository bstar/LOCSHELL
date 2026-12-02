# LOC SHELL

**LOC SHELL** is a DOS game and application launcher from **LoSs oF CoNtRoL
(LoC)**, maintained by **bstar**. It combines a memory-aware catalogue, a
full-width Home dashboard, FTP management, network tools and screensavers.

Use it to play your DOS games and receive game files or configuration changes
from a modern computer over your local network. A connected agent can also
carry out maintenance jobs on the DOS PC.

## Start here

| What would you like to do? | Read this |
| --- | --- |
| Use it myself, without an agent | [Simple user guide](docs/USER-GUIDE.md) |
| Have an agent help me | [Agent guide, with messages to copy](docs/AGENT-GUIDE.md) |
| Put a game on my retro PC | [Step-by-step game installation](docs/INSTALL-GAMES.md) |
| Set up a PC for the first time | [First-time setup](docs/SETUP.md) |

For daily use: **start LOC SHELL → F2 for Home → G for Games → select a game →
Enter**. Quit the game normally to return. To send files, leave LOC SHELL running
with FTP **Running**. Uploading a game folder and adding it to the menu are
separate steps; the installation guide walks through both.

![LOC SHELL Home receiving game files and sending a file back, with live progress and file history](docs/assets/dashboard-transfers.gif)

*Actual DOS dashboard in an emulator, transferring sample files. Transfers are
paced so the progress is readable. [How this was recorded](docs/assets/README.md).*

## About the project

The standalone project is [bstar/LOCSHELL](https://github.com/bstar/LOCSHELL).
Its networking foundation is **Michael B. Brutman's mTCP**. Original mTCP
source, copyright notices, licenses and Git history are retained. See
[NOTICE.md](NOTICE.md) for provenance and the
[official mTCP project](https://github.com/mbbrutman/mTCP) for upstream.

## Features

- A game/application catalogue with boot/RAM checks, learned memory profiles
  and recent launch shortcuts.
- A full-width Home dashboard with live FTP transfers, file changes, active
  jobs and backup-vault reports.
- Integrated FTP controls and standalone mTCP tools in the LOC SHELL interface.
- Starfield, 387 Sculpture, progressive Mandelbrot and Island AdLib screensavers.
- A foreground job supervisor and host-side `dosctl` CLI for verified FTP
  updates, script execution, result retrieval and timeout recovery.
- Resumable inventories, machine identity, deployment/restore journals,
  operation history and discoverable diagnostic recipes.
- An experimental serial heartbeat and text-screen observer, tested in DOSBox
  and not installed automatically or claimed hardware-validated.

The production interface uses FTP and foreground DOS jobs. FTP pauses during a
job and returns when it exits. This is not an interactive SSH service; arbitrary
DOS programs can still require local recovery if they hang.

## Build and use

The pinned Nix environment provides Open Watcom, NASM, Python and DOSBox-X:

```sh
git submodule update --init --recursive
nix develop path:./nix --command python tools/build.py --locshell
nix develop path:./nix --command python tools/build_suite.py
nix develop path:./nix --command python tools/test_locshell.py
python management/dosctl.py --help
```

See the [management reference](management/README.md) for installation, credentials,
commands, testing, limitations and physical acceptance notes. The
[LOC SHELL guide](locshell/README.md) describes the full install layout and
headless acceptance tests. Builds produce `LOCSHELL.EXE`, its supervisor,
launch/memory helpers and batch wrappers under `build/`; standalone mTCP
utilities are in `build/suite/`. The classic `FTPSRV.EXE` build remains available
by running `tools/build.py` without `--locshell`.

Home shows backup metadata from the save vault. Automatic DOS two-way save sync
remains unfinished; backup availability does not mean local saves are synced.

Credentials and host-side operational state belong outside Git. Machine-specific
recipes belong in gitignored `custom_recipes/`; public examples must not contain
machine passwords, account data, private inventories or deployment policies.

## Upstream, support and license

LOC SHELL is hosted as a standalone repository. The `upstream` Git remote still
points to mTCP so networking fixes remain reviewable. Read the
[upstream maintenance policy](docs/UPSTREAM.md).
The original upstream README is preserved [here](docs/upstream/README.md).

Report LOC SHELL issues to
[this repository](https://github.com/bstar/LOCSHELL/issues). Michael Brutman is not
responsible for supporting these changes. LOC SHELL development is AI-assisted;
upstream's development statements describe its own project.

mTCP's original attribution and copyright notices remain in place. The GNU GPL
version 3 is included in [LICENSE](LICENSE); consult individual source notices
as well. LOC SHELL does not claim to have created mTCP or to be its official
release. See [NOTICE.md](NOTICE.md) for distribution and source requirements.

## Scene screensaver

NETFTP embeds the MIT-licensed [dos-scenes](https://github.com/bstar/dos-scenes)
runtime through a pinned Git submodule under `third_party/dos-scenes`. Scene
rendering, AdLib timing and keyboard volume controls live in that repository;
LOC SHELL owns the FTP lifecycle and display restoration. Run
`git submodule update --init --recursive` before building. To test another
checkout, set `DOS_SCENES_SOURCE` to its `src` directory.

The classic server also supports 387 Sculpture and progressive Mandelbrot savers when a 386/387 is available.
Alt-V cycles and saves Starfield / 387 Sculpture / 387 Mandelbrot / Island / Off in `C:\LOCSHELL\NET\AGENT\SAVER.CFG`.
Alt-P previews the selection. `DOSAGENT_SAVER=stars|island|off` overrides the
saved selection; `DOSAGENT_IDLE=0` disables activation. Place a scene pack in
`C:\LOCSHELL\ISLAND` (or override `DA_ISLAND_DIRECTORY` at compile time). The Island slot
accepts any compatible pack, including the original Night Coast demo shipped
with dos-scenes. Missing assets fall back to the existing starfield.

LOC SHELL builds add a sixth choice, Monkey Island 2 (`SITE SAVER SELECT mi2`),
when `DOS_SCENES_SOURCE` has the VGA runtime (`src/vgascene.c`). It plays a
256-colour SCUMM room with its palette cycles and AdLib loop from
`C:\LOCSHELL\MI2` (`SCENE.VGA`, `PLAYLIST.CFG` and its `.OPL` files). The music
is loaded into an upper memory block when DOS has one and freed on wake. No MI2
art ships with LOC SHELL: extract the pack from your own copy of the game.
`SITE AGENT` adds `mi2=1` and `SITE SAVER` adds `mi2_*` counters. Test it with
`tools/test_mi2.py`, which uses the redistributable dos-scenes VGA demo, or
`MI2_PACK=/path/to/MI2` for an extracted room.

During scene playback, `+` / `-` adjust and remember the AdLib level in the pack's
`VOLUME.CFG`; `M` toggles mute and `N` advances the playlist. Other keys wake the
dashboard. A connected FTP client wakes it immediately. Authenticated clients
with SITE QUIT permission may queue `SITE SAVER PREVIEW island`; it starts after
all clients disconnect and preserves the saved selection. `SITE SAVER` reports
runtime counters, errors, sound-card detection, volume and the loaded twinkle
record count.

Build and exercise the real DOS integration with the bundled scene assets:

```sh
nix develop path:./nix --command python tools/build.py
nix develop path:./nix --command python tools/test_island.py
```

The test uses the bundled island artwork, music and twinkles. It covers repeated activation, keyboard and FTP wake, text/font/palette/
cursor/IRQ restoration, saved selection, missing assets and every rendered
pixel. It runs as a 386 without an FPU, with 160KB of memory reserved. NETFTP
remains a foreground application; the independent player and optional resident
TSR are provided separately by dos-scenes. No DOS installer is added.

The host remains GPL-3.0-or-later. The runtime's MIT license is retained in its
submodule. The bundled island pack retains its original [artwork, concept and music
credits](https://github.com/bstar/dos-scenes/blob/main/scenes/island/CREDITS.md).
Build it with `python third_party/dos-scenes/tools/pack_island.py` and copy the
resulting scene files into `C:\LOCSHELL\ISLAND`, preserving existing volume settings.

## Self-contained package and Island installation

LOC SHELL 2.3 keeps its application files, network configuration/tools, jobs,
screensavers and user state under **`C:\LOCSHELL`**. Build the shell and utility
suite, then run `python3 tools/package.py --build build --output build/package`
for the complete ZIP, including the pinned Island pack.

For an existing contained installation, `dosctl --json scene install island`
fetches/prepares that pack and verifies the upload while preserving saved volume.
Optional `--select --preview` saves the choice and queues a preview.
Read the [layout and migration guide](docs/MIGRATION.md) before updating an older
installation. Agents can use the included
[LOC SHELL management skill](skills/locshell-management/SKILL.md).
