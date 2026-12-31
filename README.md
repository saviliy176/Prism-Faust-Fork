# Prism Fork by Faust

A **vibe-coded** fork of [Prism Launcher](https://github.com/PrismLauncher/PrismLauncher) `12.0.0` with a completely redesigned desktop UI (`FaustShell`).

> **Heads up:** This fork was heavily vibe-coded with AI assistance. Expect bold visuals, rapid iteration, and the occasional quirk — PRs and bug reports are welcome.

## What's Different

- **Brand-new shell (`FaustShell`)** — Replaces the classic toolbar-heavy Prism layout with a frosted navigation rail (`Home`, `Library`, `Themes`, `Accounts`, `Tools`), hero instance spotlight, quick-switch carousel, and an expanded card library with search, group filters, sorting, and hover quick-play.
- **Giant animated `PLAY` button** — Dual-gradient glow, diagonal hover sheen sweep, click ripple, and live state morphing (`PLAY` → `Launching` → `In Game` + `STOP`).
- **12 vibrant built-in themes** — `Emerald Forge`, `Neon Cyber`, `Crimson Nether`, `Amethyst End`, `Solar Gold`, `Arctic Aurora`, `Sakura Drift`, `Ocean Prism`, `Retro Phosphor`, `Daylight Studio`, `Candy Pop`, and `Obsidian Electric`.
- **Live 60 FPS ambient effects (`AmbientCanvas`)** — `Aurora`, `Voxels`, `Embers`, `Starfield`, `Frost`, `Cyber Grid`, or `None`, with subtle mouse parallax, adjustable intensity, and custom wallpaper dimming.
- **In-app Theme & Effects Studio** — Tweak primary & secondary accents, effect mode/intensity, Play button style, corner radius, animation speed, UI density, fonts, reduced motion, and import/export themes as JSON (`faust-v2` / `faust-v1`).
- **Custom vector icons & native polish** — 46 HiDPI-crisp `QPainterPath` vector icons (`FaustIcons`), Windows 11 DWM title bar tinting, smooth page transitions, toast notifications, and a zero-ghosting live-backdrop scroll viewport.
- **100% Prism underneath** — All core Prism Launcher features stay intact, and you can toggle back to **Classic Prism UI** anytime from the menu (`≡`) or Theme Studio.

## Credits & License

Based on [Prism Launcher](https://github.com/PrismLauncher/PrismLauncher) (and MultiMC / PolyMC contributors).  
Licensed under **GPL-3.0-only** — see the original `LICENSE` file for details.

## Screenshots

| Home — Emerald Forge (Voxels) | Library — Neon Cyber (Cyber Grid) |
| :---: | :---: |
| ![Home Emerald Forge](screenshots/home_emerald.png) | ![Library Neon Cyber](screenshots/library_cyber.png) |

| Theme & Effects Studio — Crimson Nether | Home — Amethyst End (Starfield) |
| :---: | :---: |
| ![Theme Studio Crimson Nether](screenshots/themes_crimson.png) | ![Home Amethyst End](screenshots/home_amethyst.png) |

| Theme Studio (Scrolled) | Home — Daylight Studio (Light) |
| :---: | :---: |
| ![Theme Studio Scrolled](screenshots/themes_scrolled.png) | ![Home Daylight Studio](screenshots/home_daylight.png) |

## Download

Grab the latest Windows x64 archive from [**Releases**](https://github.com/saviliy176/Prism-Faust-Fork/releases), extract it anywhere, and run `Launch PrismForkByFaust.bat` (or `app/PrismForkByFaust.exe`).

> Keep the entire `app/` folder together next to the executable (Qt DLLs, plugins, and `jars/` are required).

## Building from Source

`ash
git clone --recursive https://github.com/saviliy176/Prism-Faust-Fork.git
cd Prism-Faust-Fork
`

Build requirements follow upstream Prism Launcher 12.0.0 (Qt 6.8+, CMake 3.25+, Ninja, MSVC/vcpkg on Windows, JDK 17 for `jars/`). See [README.upstream.md](README.upstream.md) for upstream links and build docs.

For the full GPL-3.0-only license text, see [LICENSE](LICENSE) and [COPYING.md](COPYING.md).