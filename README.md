# PSSwanStation

<img width="1280" height="640" alt="psswanstation-social-1280" src="https://github.com/user-attachments/assets/c83eeaa6-499e-4a8e-91ae-56933b21beda" />


**A native PlayStation 1 emulator for a homebrew-enabled PlayStation 5.**

PSSwanStation brings **SwanStation** — the libretro fork of DuckStation — to PS5 as a standalone homebrew title with its own controller-first interface. It renders through **Vulkan using the RADV driver linked into the title**.

[**Download the latest release**](https://github.com/Press5elect/PSSwanStation/releases/latest) · [Full user manual](ps5/MANUAL.md) · [Changelog](ps5/CHANGELOG.txt) · [Report a problem](https://github.com/Press5elect/PSSwanStation/issues)

| | |
|---|---|
| Latest release checked | **Build 34 — 28 December 2026** |
| PS5 title ID | `PPSA99248` |
| Development branch | `ps5-port` |
| Platform | Jailbroken / homebrew-enabled PlayStation 5 |
| Graphics API | Vulkan (RADV) |

> **Status:** PSSwanStation is a work in progress. Build 34 was checked on a PC only: neither its changes to the graphics driver nor its support for firmware 14.20 to 14.42 have run on a console yet. The last build tested on the author's console is Build 33. The release notes identify the items that still need console testing.

---

## What it offers

PSSwanStation is more than a command-line port of an emulator core. The PS5 build includes a dedicated frontend, game library, settings system and console integration.

### Emulation and graphics

- SwanStation's PlayStation emulation core, derived from the DuckStation project.
- Vulkan rendering through the RADV driver bundled with the title, alongside the software renderer.
- Resolution scaling, PGXP geometry correction, texture filtering and replacement, widescreen patches, and shader presets.
- Display options that include 60 Hz and 120 Hz modes, variable refresh rate, HDR10 output, frame pacing and optional frame generation.
- Optional MDEC deblocking for reducing visible 8×8 block artefacts in suitable pre-rendered video.

### A frontend built for the PS5

- A DualSense-first interface and a browsable game library with covers, metadata, search, sorting, filters and favourites.
- Multiple library layouts, including shelves, cover grids, lists and 3D-style cover views.
- A settings board covering the emulator and the PS5 frontend, with search, undo, quick settings and per-game overrides.
- Game-specific options, cheats and patches, save-state management, memory-card tools and play-time information.

### Games, saves and connected features

- Game libraries from the console's storage, M.2 storage, USB drives and network shares.
- Network game access over SMB, NFS and FTP; USB optical-disc-drive support is also available.
- Save states, memory-card backups, rewind, input recording and netplay.
- RetroAchievements, downloadable covers, cheats (including downloads from GameHacking.org) and an in-app updater.
- Texture packs, imported shader presets and supported EmulationStation Desktop Edition (ES-DE) themes and media.

Feature availability can depend on the game, display, connected hardware and settings. Consult the [manual](ps5/MANUAL.md) and the [release notes](ps5/releases/) for the exact behaviour and testing status of individual features.

## Requirements

You will need:

- A PlayStation 5 capable of running homebrew, with **kstuff running**.
- A homebrew loader (such as ShadowMount) that can register title folders.
- An FTP client on a computer to transfer the title folder to the console.
- Your own PlayStation game dumps.
- Optionally, a PlayStation BIOS dumped from hardware you own. The built-in OpenBIOS can start many games, while an original BIOS may improve compatibility.

PSSwanStation is a PS5 homebrew title; it is not a standard Windows, Linux or macOS desktop application.

## Install

1. Download the ZIP from [GitHub Releases](https://github.com/Press5elect/PSSwanStation/releases/latest) and extract it on your computer.
2. Copy the complete `PPSA99248` folder to `/data/homebrew/` on the PS5. The resulting path must include `/data/homebrew/PPSA99248/eboot.bin`.
3. Let your homebrew loader register the title folder. The PSSwanStation icon should then appear on the PS5 home screen.
4. Start PSSwanStation and add your game folders in the library settings, or use the default `games/` folder inside the title directory.

For the full installation procedure, storage options, BIOS setup, controller mappings and troubleshooting, see the **[PSSwanStation Manual](ps5/MANUAL.md)**.

### Updating

You can update from the title's **Update** menu or copy a newer release's `PPSA99248` folder over the existing one. Release packages contain the program files; your games, saves, save states, covers and settings are kept when updating an existing installation. Build 30 also adds an option to return to the build that was installed immediately before the update, when its backup is available.

## Documentation

| Document | Contents |
|---|---|
| [User manual](ps5/MANUAL.md) | Installation, every screen and setting, controls, storage, network features and troubleshooting |
| [Bundled user guide](ps5/README.txt) | A guide included in the installed title folder |
| [Changelog](ps5/CHANGELOG.txt) | Changes across builds |
| [Release notes](ps5/releases/) | Build-specific additions, changes, fixes and testing notes |
| [Documentation index](ps5/docs/README.md) | Map of player and developer documentation |
| [Building from source](ps5/docs/dev/building.md) | Required repositories, pinned dependencies and build steps |
| [Testing](ps5/docs/dev/testing.md) | Host-side tests and console-test workflow |
| [Development workflow](ps5/docs/dev/workflow.md) | Project rules and the process for making changes |
| [Open work](ps5/docs/dev/open-work.md) | Known gaps, untested work and recorded decisions |
| [Privacy](ps5/PRIVACY.md) | What the title stores and what it sends over the network |
| [Third-party licences](ps5/licenses/README.txt) | Licences and attributions for included components |

## Reporting a problem

Please open an [issue](https://github.com/Press5elect/PSSwanStation/issues) and include the log files from the title folder:

- `psswanstation-boot.log`
- `psswanstation-boot.1.log`, if present
- `psswanstation-boot.2.log`, if present

Copy the logs **before starting PSSwanStation again**, because the next run can replace them. When logging is set to **Only when something goes wrong**, use **Settings → System → Logging → Write Log Now** soon after reproducing the problem.

Do not attach game images, BIOS files, console firmware, decryption keys, memory-card data or save files. Please describe the console environment, the game or feature involved, the steps to reproduce the problem and whether it happens every time.

## Building from source

The PS5 port is developed on the [`ps5-port`](https://github.com/Press5elect/PSSwanStation/tree/ps5-port) branch. Building it requires the pinned PS5 toolchain and supporting repositories; it is not a matter of running the upstream SwanStation CMake build unchanged.

Start with **[Building PSSwanStation](ps5/docs/dev/building.md)**. That document describes the required checkouts, source revisions, dependencies and build commands. See also the [development documentation index](ps5/docs/README.md).

## Source, licensing and attribution

PSSwanStation incorporates SwanStation and other third-party components. Their authors and licences remain applicable; see [`ps5/licenses/README.txt`](ps5/licenses/README.txt) for the component-by-component notices.

The PS5 title and the changes made for it are distributed under **GNU GPL version 3 or later**, with an additional attribution term under section 7(b). Anyone redistributing this work, or a work based on it, must preserve the author attribution **“PSSwanStation by Press5elect”** wherever credits are shown. Read [`ps5/licenses/ADDITIONAL-TERMS.txt`](ps5/licenses/ADDITIONAL-TERMS.txt) before redistributing binaries or modified source.

**No copyrighted game images, original PlayStation BIOS files, console firmware or decryption keys are included or distributed.** Use only games and BIOS dumps obtained from hardware and discs you own.

PSSwanStation is an unofficial project and is not affiliated with or endorsed by Sony Interactive Entertainment, the libretro team or the DuckStation project. PlayStation and PS5 are trademarks of Sony Interactive Entertainment. Vulkan is a registered trademark of the Khronos Group; this RADV-based port is not a Vulkan-conformant product.

---

**PSSwanStation by Press5elect**
