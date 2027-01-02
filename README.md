# Prism Fork by Faust

A **vibe-coded** fork of [Prism Launcher](https://github.com/PrismLauncher/PrismLauncher) `12.0.0` with a completely redesigned desktop UI (`FaustShell`).

> **Heads up:** This fork was heavily vibe-coded with AI assistance. Expect bold visuals, rapid iteration, and the occasional quirk — PRs and bug reports are welcome.

## Новое в `v12.0.7-faust`: сборки по коду приглашения

Своей сборкой Minecraft теперь можно поделиться одним кодом: автор публикует выбранные файлы в GitHub Releases, а друзья устанавливают отдельный экземпляр прямо из лаунчера. В этой версии поддерживаются **публичные репозитории GitHub**; приватные сборки не поддерживаются. Для установки опубликованной сборки вход в GitHub не нужен.

Откройте **Tools → Shared Packs** или **File → Shared Packs…**. Окно **Pack invitations** содержит три вкладки:

- **Install by code** — вставьте полученный код и запросите просмотр сборки. До установки видны название, описание, обложка и адрес сервера, если автор их указал, версия Minecraft, компоненты, ревизия, число файлов и их суммарный размер. Проверьте данные, задайте имя нового экземпляра и нажмите **Install pack**.
- **Publish a pack** — сначала выберите локальный экземпляр в библиотеке. Укажите название, описание и существующий публичный репозиторий в формате `owner/name`; при желании добавьте обложку PNG/JPEG и адрес сервера. Проверьте список файлов: моды и конфигурация отмечены по умолчанию, ресурспаки и шейдерпаки можно включить вручную. После публикации скопируйте выданный лаунчером код кнопкой **Copy code** и передайте его друзьям. Повторная публикация той же сборки создаёт новую ревизию с прежним кодом.
- **Updates & rollback** — для установленной по коду сборки проверьте обновления, просмотрите добавляемые, изменяемые и удаляемые файлы, локальные изменения и конфликты. Обновление применяется по нажатию кнопки. Перед ним создаётся локальный снимок управляемых файлов; **Restore previous version** возвращает предыдущий снимок после подтверждения.

Для публикации нужен доступ GitHub с правом **Contents: read and write** к выбранному репозиторию. Поле токена можно оставить пустым, чтобы использовать сохранённое подключение Windows или имеющийся вход через Git Credential Manager. При отсутствии такого входа введите токен GitHub. Флажок **Remember connection on this device** изначально выключен; на Windows он сохраняет подключение в системном диспетчере учётных данных. Токен не записывается в настройки лаунчера или сборку.

Обновление и откат затрагивают файлы, которыми управляет сборка, и её версии компонентов. **Миры и сохранения остаются на месте**; аккаунты и локальные параметры запуска не передаются автором. Изменённые вручную управляемые файлы могут быть заменены при обновлении — их состояние сохраняется в снимке. Конфликт с посторонним локальным файлом блокирует применение, пока он не разрешён. Остановите Minecraft перед публикацией, обновлением или откатом выбранного экземпляра.

Загрузка приложения: [PrismForkByFaust-12.0.7-win64.zip](https://github.com/saviliy176/Prism-Faust-Fork/releases/download/v12.0.7-faust/PrismForkByFaust-12.0.7-win64.zip). Подробнее: [описание 12.0.7](docs/releases/12.0.7.md) и [история изменений](CHANGELOG.md). Windows x64 Release и все 30 наборов CTest прошли проверку; реальный цикл публикации, установки, обновления и отката проверен через GitHub.

Попробовать установку по коду: `FAUST-P4LE66-H9XUY9LM` — публичный пример Vanilla 1.12.2 с двумя небольшими конфигурационными файлами, без клиента Minecraft и игровых ресурсов.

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

## Previous Release — `v12.0.4-faust`

- **Dual Download Source (`Prism Meta` vs `Official Mojang Direct`)** — Users whose ISP throttles or blocks `meta.prismlauncher.org` without VPN can switch directly to official Mojang/Fabric/Quilt servers right from **Tools → Download Source**:
  - **Vanilla (`net.minecraft`)**: Official Mojang Version Manifest v2 (`piston-meta.mojang.com`, automatic fallback to `launchermeta.mojang.com`), `downloads.client.url`, `libraries.minecraft.net`, `assetIndex.url`, and `resources.download.minecraft.net`.
  - **Fabric & Quilt**: Direct official `meta.fabricmc.net/v2` and `meta.quiltmc.org/v3` APIs (including Minecraft `26.x` handling where Quilt omits `hashed` JARs).
  - **Forge / NeoForge**: Uses Prism Meta when reachable, with official Forge `promotions_slim.json` and NeoForge Maven release list fallback (note: Forge 1.13+/NeoForge version JSONs still need Prism's `ForgeWrapper` metadata when available).
  - **Live mode switching**: Separate `meta/mojang_direct/` cache with instant in-memory reset — no restart needed. Also adds `LibraryURLOverride` and fixes the NeoForge filter signal in `CustomPage`.
- **Redesigned Download Source Control Window (`DownloadSourceDialog`)** — Dedicated window opened from **Tools → Download Source** with a crisp, unslopped layout: side-by-side source selector cards, hairline-divided loader compatibility strip, live 2-column endpoint latency table (all 8 official endpoints with monospace hosts and tabular millisecond readings), expandable **Advanced URLs** drawer, and instant **Reset defaults / Apply**.

> In 12.0.4, Download Source changed metadata/static asset servers only; offline-account changes were introduced separately in 12.0.5.

## Previous Release — `v12.0.3-faust`

- **Complete Audio Engine Rewrite (`FaustAudio` v2)** — Replaced the old mono `PlaySoundW` beeper with a 48 kHz stereo polyphonic `waveOut` mixer (up to 16 simultaneous voices, zero cut-off pops, automatic idle close after 1.2 s of silence).
- **DSP Mastering & Perceptual Volume** — Stereo Schroeder reverb, 1-pole warmth low-pass filter (`950 Hz – 18 kHz`), soft `tanh` limiter, and perceptual `vol^2.2` volume curve (defaults to a subtle `35%`).
- **6 Studio Sound Packs** — `Matte Glass` (default), `Soft Wood`, `Crystal`, `Warm Synth`, `Mechanical`, and `Retro Soft`, all synthesized in stereo.
- **Dedicated Sound Studio Card in Themes & Effects** — Master toggle, pack selector, **Master Volume**, **Pitch Shift (`-12 … +12 st`)**, **Tone / Warmth**, **Space / Reverb**, **Preview Launch**, **Reset Audio**, and a full **Per-Event Mixer** (per-event mute, `0–150%` gain trim, preview button, and custom `.wav` loader supporting PCM 8/16/24/32-bit & Float 32-bit up to 8 s).
- **Quiet by Default** — `Button Click` and `Tab Switch` are turned **off** by default so regular navigation stays calm until you choose to enable them.

## Previous Release — `v12.0.2-faust`

- **Interactive 3D Skin Viewer (`Skin3DWidget`)** — Full software-rendered 3D Minecraft character inside **Accounts** supporting 64×64 & legacy 64×32 skins, Classic & Slim arms, overlay layers, Lambertian lighting, pedestal glow, drag-to-orbit, double-click reset, and a procedural Steve fallback.
- **Smart Crash Diagnosis Card (`CrashAnalyzer`)** — Automatically inspects the latest crash report or `logs/latest.log` when an instance crashes and shows an actionable card on **Home** with one-click **Boost RAM**, **Open Mods**, **Open Log**, **Copy Report**, and **Dismiss**.
- **Tactile UI Sound Engine (`FaustAudio`)** — Zero-dependency synthesized 44.1 kHz PCM WAV feedback (tab switch, click, theme chime, launch, warning, delete) via Win32 `winmm`, with an **Enable / Volume / Test** section in **Themes & Effects**.
- **One-Click JVM Optimization Presets (`JvmPresets`)** — Compact **Performance** bar on **Home** with **Default**, **Balanced**, **Max FPS** (Aikar-style G1GC flags tuned to system RAM), and **Low RAM** presets.
- **Responsive Action Row Fix** — Wrapped hero instance action pills (`ActionFlowLayout`) so buttons never clip or overlap at compact widths (`1120×700` and smaller).

## Previous Release — `v12.0.1-faust`

- **New Year Magic theme & `New Year` animated effect** — Midnight spruce, champagne gold & festive ruby palette with a draped twinkling fairy-light garland, 6-arm falling crystal snowflakes, rising golden sparkles, and delicate firework starbursts.
- **Batch Instance Delete & Multi-Select Mode** — Click **Select** in the Library (or **Delete...** / `≡ → Select & Delete Multiple...`) to toggle animated checkboxes on cards, use **Select All / Clear / Delete Selected / Delete All**, and confirm safely in the custom-styled `BatchDeleteDialog`.
- **Custom Theme Creator** — Click **+ Create Theme** inside **Themes** to design your own themes with a live preview, 8 color pickers, **per-theme custom background image (wallpaper) + dim slider**, effect/intensity, Play button style, corner radius, edit & delete buttons, and full `faust-v2` JSON export/import.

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
