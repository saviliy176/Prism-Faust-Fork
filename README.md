# Prism Fork by Faust

A **vibe-coded** fork of [Prism Launcher](https://github.com/PrismLauncher/PrismLauncher) `12.0.0` with a completely redesigned desktop UI (`FaustShell`).

> **Heads up:** This fork was heavily vibe-coded with AI assistance. Expect bold visuals, rapid iteration, and the occasional quirk — PRs and bug reports are welcome.

## What's New in `v12.0.1-faust`

- **New Year Magic theme & `New Year` animated effect** — Midnight spruce, champagne gold & festive ruby palette with a draped twinkling fairy-light garland, 6-arm falling crystal snowflakes, rising golden sparkles, and delicate firework starbursts.
- **Batch Instance Delete & Multi-Select Mode** — Click **Select** in the Library (or **Delete...** / `≡ → Select & Delete Multiple...`) to toggle animated checkboxes on cards, use **Select All / Clear / Delete Selected / Delete All**, and confirm safely in the custom-styled `BatchDeleteDialog` (moves instances to Trash when supported and locks running instances).
- **Custom Theme Creator** — Click **+ Create Theme** inside **Themes** to design your own themes with a live preview, 8 color pickers, **per-theme custom background image (wallpaper) + dim slider**, effect/intensity, Play button style, corner radius, edit & delete buttons, and full `faust-v2` JSON export/import.

## What's Different from Prism Launcher

- **Brand-new shell (`FaustShell`)** — Replaces the classic toolbar-heavy Prism layout with a frosted navigation rail (`Home`, `Library`, `Themes`, `Accounts`, `Tools`), hero instance spotlight, quick-switch carousel, and an expanded card library with search, group filters, sorting, multi-select delete, and hover quick-play.
- **Giant animated `PLAY` button** — Dual-gradient glow, diagonal hover sheen sweep, click ripple, and live state morphing (`PLAY` → `Launching` → `In Game` + `STOP`).
- **13 vibrant built-in themes + Custom Theme Creator** — `Emerald Forge`, `Neon Cyber`, `Crimson Nether`, `Amethyst End`, `Solar Gold`, `Arctic Aurora`, `Sakura Drift`, `Ocean Prism`, `Retro Phosphor`, `Daylight Studio`, `Candy Pop`, `Obsidian Electric`, and `New Year Magic`.
- **Live 60 FPS ambient effects (`AmbientCanvas`)** — `New Year`, `Aurora`, `Voxels`, `Embers`, `Starfield`, `Frost`, `Cyber Grid`, or `None`, with subtle mouse parallax, adjustable intensity, and per-theme wallpapers.
- **Custom vector icons & native polish** — 46 HiDPI-crisp `QPainterPath` vector icons (`FaustIcons`), Windows 11 DWM title bar tinting, smooth page transitions, toast notifications, and a zero-ghosting opaque live-backdrop scroll viewport.
- **100% Prism underneath** — All core Prism Launcher features stay intact, and you can toggle back to **Classic Prism UI** anytime from the menu (`≡`) or Theme Studio.

## Screenshots

| Home — New Year Magic (Garland & Fireworks) | Library — Multi-Select & Batch Delete |
| :---: | :---: |
| ![Home New Year Magic](screenshots/home_newyear.png) | ![Library Multi-Select](screenshots/library_multiselect.png) |

| Theme & Effects Studio — New Year & Custom Creator | Theme Studio (Custom Themes & Effects) |
| :---: | :---: |
| ![Theme Studio New Year](screenshots/themes_newyear.png) | ![Theme Studio Scrolled](screenshots/themes_scrolled.png) |

| Home — Emerald Forge (Voxels) | Library — Neon Cyber (Cyber Grid) |
| :---: | :---: |
| ![Home Emerald Forge](screenshots/home_emerald.png) | ![Library Neon Cyber](screenshots/library_cyber.png) |

| Home — Amethyst End (Starfield) | Home — Daylight Studio (Light) |
| :---: | :---: |
| ![Home Amethyst End](screenshots/home_amethyst.png) | ![Home Daylight Studio](screenshots/home_daylight.png) |

## Download

Grab the latest Windows x64 archive from [**Releases**](https://github.com/saviliy176/Prism-Faust-Fork/releases), extract it anywhere, and run `Launch PrismForkByFaust.bat` (or `app/PrismForkByFaust.exe`).

> Keep the entire `app/` folder together next to the executable (Qt DLLs, plugins, and `jars/` are required).

## Building from Source

```bash
git clone --recursive https://github.com/saviliy176/Prism-Faust-Fork.git
cd Prism-Faust-Fork
```

Build requirements follow upstream Prism Launcher 12.0.0 (Qt 6.8+, CMake 3.25+, Ninja, MSVC/vcpkg on Windows, JDK 17 for `jars/`). See [README.upstream.md](README.upstream.md) for upstream links and build docs.

For the full GPL-3.0-only license text, see [LICENSE](LICENSE) and [COPYING.md](COPYING.md).