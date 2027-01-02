# Prism Fork by Faust

A **vibe-coded** fork of [Prism Launcher](https://github.com/PrismLauncher/PrismLauncher) `12.0.0` with a completely redesigned desktop UI (`FaustShell`).

> **Heads up:** This fork was heavily vibe-coded with AI assistance. Expect bold visuals, rapid iteration, and the occasional quirk — PRs and bug reports are welcome.

## New in `v12.0.8-faust`: Serverless Play Together & Required Admin Launch

- **Play Together (`Tools → Play Together`)** — Host or join Minecraft LAN worlds without a VPS across all versions (`legacy → 26.x`, including plain Vanilla):
  - Automatically detects the LAN port from live game logs (`LaunchTask::logLineAdded`, EN & RU, protected against chat/mod false positives).
  - Direct connectivity via multi-NIC **UPnP IGD** auto-port-forwarding (with synchronous cleanup on exit), **Global IPv6**, **Radmin VPN**, **Tailscale** (IPv4 + IPv6), **ZeroTier**, **Hamachi**, or local LAN, with explicit CGNAT detection.
  - Self-contained **`faust://join/...`** invite links with automatic Windows protocol registration, live preview, instance auto-matching, and **fixed IPv6 bracketing** for `--quickPlayMultiplayer` (`1.20+`).
- **Required Administrator Launch (Windows UAC)** — Embedded `requireAdministrator` manifest (verified inside `PrismForkByFaust.exe`) plus runtime `TokenElevation` / `runas` guard in `main.cpp`.
- **QA Hardening** — Fixed 27 audited items including `LocalPeer` non-blocking read timeout, CRLF-safe UPnP `SOAPAction`, per-instance stop watchers, and `Qt::PlainText` tooltips. All **31/31 CTest suites pass**.

Download: [PrismForkByFaust-12.0.8-win64.zip](https://github.com/saviliy176/Prism-Faust-Fork/releases/download/v12.0.8-faust/PrismForkByFaust-12.0.8-win64.zip). See [12.0.8 release notes](docs/releases/12.0.8.md) and [CHANGELOG.md](CHANGELOG.md).

## Previous Release — `v12.0.7-faust`: Shared Packs by Invitation Code

You can now share a Minecraft modpack with a single code: the author publishes selected files to GitHub Releases, and friends install an isolated instance directly inside the launcher. This release supports **public GitHub repositories**; private packs are not supported. Recipients do not need a GitHub account or token to install a published pack.

Open **Tools → Shared Packs** or **File → Shared Packs…**. The **Pack invitations** window has three tabs:

- **Install by code** — paste the invitation code and preview the pack. Before installing, you can review the title, description, optional cover image and server address, Minecraft version, components, revision, file count, and total size. Enter a name for the new instance and click **Install pack**.
- **Publish a pack** — first select a local instance in your library. Enter a title, description, and an existing public GitHub repository in `owner/name` format; optionally attach a PNG/JPEG cover image and server address. Review the file list: mods and config are selected by default, while resource packs and shader packs can be added manually. After publishing, copy the generated code with **Copy code** and share it with friends. Republishing the same pack creates a new revision under the same code.
- **Updates & rollback** — for an installed shared pack, check for updates and inspect added, modified, and removed files, local edits, and conflicts before applying. Updates run only when you click **Apply update**. A local snapshot of managed files is created beforehand; **Restore previous version** rolls back to the previous snapshot after confirmation.

Publishing requires GitHub access with **Contents: read and write** permission on the target repository. You can leave the token field blank to reuse a saved Windows connection or an existing Git Credential Manager sign-in, or enter a GitHub token manually. **Remember connection on this device** is off by default; on Windows, it stores the connection in the system Credential Manager. Tokens are never saved to launcher settings or included in packs.

Updates and rollbacks only touch pack-managed files and component versions. **Worlds and saves remain untouched**; accounts and local launch settings are never uploaded by the author. Manually edited managed files may be replaced during an update, with their prior state preserved in the snapshot. A conflict with an unrelated local file blocks applying the update until resolved. Stop Minecraft before publishing, updating, or rolling back the selected instance.

Download: [PrismForkByFaust-12.0.7-win64.zip](https://github.com/saviliy176/Prism-Faust-Fork/releases/download/v12.0.7-faust/PrismForkByFaust-12.0.7-win64.zip). See [12.0.7 release notes](docs/releases/12.0.7.md) and [CHANGELOG.md](CHANGELOG.md). Windows x64 Release and all 30 CTest suites pass; the real publish, install, update, and rollback flow has been verified on GitHub.

Try installing by code: `FAUST-P4LE66-H9XUY9LM` — a public Vanilla 1.12.2 example with two small config files, without the Minecraft client or game assets.

## Previous Release — `v12.0.6-faust`

- **Adaptive animation scheduling**: ambient effects and the 3D skin use up to 30 FPS in the active window and 5 FPS while inactive. Visual timers pause when hidden or minimized and resume when the window returns.
- **Sleeping static backgrounds**: the None effect and zero-intensity effects stop producing frames once mouse parallax settles.
- **PLAY sleeps between effects**: hover, press, launch and running feedback remain animated; a ready button uses a one-shot decorative sheen instead of a permanent frame loop.
- **Cached background rendering**: reuse the frame buffer, gradients, scaled wallpaper, vignette and bloom sprites instead of rebuilding those layers every frame.
- **Correct skin timing**: rotation follows elapsed time at the reduced frame rates, and zero animation speed now stops idle skin animation.
- **Reliable MSVC incremental builds**: detect the actual compiler include prefix without corrupting localized output, so header changes rebuild dependent objects correctly.

Download [**PrismForkByFaust-12.0.6-win64.zip**](https://github.com/saviliy176/Prism-Faust-Fork/releases/download/v12.0.6-faust/PrismForkByFaust-12.0.6-win64.zip).

See the [release notes and CPU measurements](docs/releases/12.0.6.md) and [changelog](CHANGELOG.md).

## Previous Release — `v12.0.5-faust`

- **Offline accounts from first launch**: create a local player profile directly in Quick Setup or Account Manager, without first adding a Microsoft account.
- **Downloads with a local profile**: normal launch downloads the selected Minecraft version, libraries and assets for offline accounts. Explicit offline launch keeps the existing no-download behavior.
- **Download All without an account**: install or update an instance before choosing a player profile.
- **Consistent offline sessions**: local accounts use access token `0`, session ID `-`, and the stable UUID derived from the player name. The first local account becomes the default and survives restart.
- **Library download fix**: guard access to launcher settings when resolving the library URL fallback, including use from tools and tests.
- **Regression coverage**: four new offline-account cases; all 24 CTest suites pass on Windows x64.

Download [**PrismForkByFaust-12.0.5-win64.zip**](https://github.com/saviliy176/Prism-Faust-Fork/releases/download/v12.0.5-faust/PrismForkByFaust-12.0.5-win64.zip), extract the archive, and run `Launch PrismForkByFaust.bat`.

See the [release notes](docs/releases/12.0.5.md) and [changelog](CHANGELOG.md) for details.

## What's Different from Prism Launcher

- **Brand-new shell (`FaustShell`)** — Replaces the classic toolbar-heavy Prism layout with a frosted navigation rail (`Home`, `Library`, `Themes`, `Accounts`, `Tools`), hero instance spotlight, quick-switch carousel, and an expanded card library with search, group filters, sorting, multi-select delete, and hover quick-play.
- **Giant animated `PLAY` button** — Dual-gradient glow, diagonal hover sheen sweep, click ripple, and live state morphing (`PLAY` → `Launching` → `In Game` + `STOP`).
- **13 vibrant built-in themes + Custom Theme Creator** — `Emerald Forge`, `Neon Cyber`, `Crimson Nether`, `Amethyst End`, `Solar Gold`, `Arctic Aurora`, `Sakura Drift`, `Ocean Prism`, `Retro Phosphor`, `Daylight Studio`, `Candy Pop`, `Obsidian Electric`, and `New Year Magic`.
- **Adaptive ambient effects (`AmbientCanvas`)** — `New Year`, `Aurora`, `Voxels`, `Embers`, `Starfield`, `Frost`, `Cyber Grid`, or `None`, with subtle mouse parallax, adjustable intensity, and per-theme wallpapers. Active effects use up to 30 FPS, inactive effects up to 5 FPS, and hidden or minimized effects pause.
- **Custom vector icons & native polish** — 46 HiDPI-crisp `QPainterPath` vector icons (`FaustIcons`), Windows 11 DWM title bar tinting, smooth page transitions, toast notifications, synthesized UI sounds, and a zero-ghosting opaque live-backdrop scroll viewport.
- **100% Prism underneath** — All core Prism Launcher features stay intact, and you can toggle back to **Classic Prism UI** anytime from the menu (`≡`) or Theme Studio.

## Screenshots

| Accounts — Interactive 3D Skin Viewer | Home — JVM Presets & Action Flow (Neon Cyber) |
| :---: | :---: |
| ![Accounts 3D Skin Viewer](screenshots/accounts_3d.png) | ![Home JVM Presets](screenshots/home_presets.png) |

| Home — New Year Magic (Garland & Fireworks) | Theme Studio — Style, Motion & UI Sounds |
| :---: | :---: |
| ![Home New Year Magic](screenshots/home_newyear.png) | ![Theme Studio UI Sounds](screenshots/themes_sounds.png) |

| Library — Multi-Select & Batch Delete | Theme & Effects Studio — New Year & Custom Creator |
| :---: | :---: |
| ![Library Multi-Select](screenshots/library_multiselect.png) | ![Theme Studio New Year](screenshots/themes_newyear.png) |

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
