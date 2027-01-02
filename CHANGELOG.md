# Changelog

## 12.0.8

- **Serverless Play Together (`Tools → Play Together`)**: automatic LAN port detection (EN/RU, via `LaunchTask::logLineAdded`), multi-NIC **UPnP IGD** port forwarding with synchronous exit cleanup, **Global IPv6**, **Radmin VPN**, **Tailscale**, **ZeroTier**, **Hamachi**, and local LAN discovery with CGNAT warnings.
- **Self-contained `faust://join/...` deep-links**: automatic Windows `HKCU\Software\Classes\faust` protocol registration, live preview, instance auto-matching, and cross-version auto-join (fixes IPv6 bracketing for `--quickPlayMultiplayer` in both `MinecraftInstance.cpp` and `StandardLauncher.java`).
- **Required Administrator launch (Windows UAC)**: embedded `requireAdministrator` manifest plus runtime `TokenElevation` / `runas` guard with loop protection.
- **QA hardening & tests**: bounded `LocalPeer` header read timeout, CRLF-safe `SOAPAction`, per-instance stop watchers, manual-stop suppression, and `Qt::PlainText` UI escaping. **31/31 CTest suites pass** (including new `LanShare` suite).

[Release notes](docs/releases/12.0.8.md)

## 12.0.7

- **Shared packs by invitation code**: install an isolated instance from a public GitHub repository without requiring the recipient to sign in to GitHub.
- **Preview before installing**: view the title, description, optional cover image and server address, Minecraft version, components, revision, file count, and total size.
- **Publish from the launcher**: explicitly choose mods, config files, resource packs, and shader packs; publishing a new revision keeps the same invitation code.
- **GitHub authentication**: supports a scoped token, an existing Git Credential Manager sign-in, and optional Windows Credential Manager storage (off by default).
- **Managed updates**: inspect added, modified, and removed files, local edits, and conflicts before applying. Updates only run when requested by the user.
- **Snapshots and rollback**: saves a snapshot of managed files before updating; restoring the previous version leaves worlds and saves untouched.
- **New Pack invitations window**: three tabs, themed to match the current launcher theme, subtle transitions, progress reporting, and cancellation that waits safely for the active disk step.
- **Consistent instance updates**: blocks launching while files are changing and reloads the component profile from disk so stale data never overwrites an update.
- **Fresh GitHub metadata**: revision checks bypass stale release-list caching after a new pack revision is published.

Only public GitHub repositories are supported; private packs are not included in this release. Windows x64 Release built successfully and all **30 CTest suites pass**. Publish of two revisions, anonymous download, install, update, and rollback with local-edit restoration were verified on the public example pack. Packaged app startup and preservation of unrelated files and a world marker file were verified; no Minecraft gameplay session was run for 12.0.7.

[Release notes and instructions](docs/releases/12.0.7.md)

## 12.0.6

- **Adaptive animation scheduling**: ambient effects and the 3D skin use up to 30 FPS in the active window and 5 FPS while inactive. Visual timers pause when hidden or minimized and resume when the window returns.
- **Sleeping static backgrounds**: the None effect and zero-intensity effects stop producing frames once mouse parallax settles.
- **PLAY sleeps between effects**: hover, press, launch and running feedback remain animated; a ready button uses a one-shot decorative sheen instead of a permanent frame loop.
- **Cached background rendering**: reuse the frame buffer, gradients, scaled wallpaper, vignette and bloom sprites instead of rebuilding those layers every frame.
- **Correct skin timing**: rotation follows elapsed time at the reduced frame rates, and zero animation speed now stops idle skin animation.
- **Reliable MSVC incremental builds**: detect the actual compiler include prefix without corrupting localized output, so header changes rebuild dependent objects correctly.

[Release notes and CPU measurements](docs/releases/12.0.6.md)

## 12.0.5

- **Offline accounts from first launch**: create a local player profile directly in Quick Setup or Account Manager, without first adding a Microsoft account.
- **Downloads with a local profile**: normal launch downloads the selected Minecraft version, libraries and assets for offline accounts. Explicit offline launch keeps the existing no-download behavior.
- **Download All without an account**: install or update an instance before choosing a player profile.
- **Consistent offline sessions**: local accounts use access token `0`, session ID `-`, and the stable UUID derived from the player name. The first local account becomes the default and survives restart.
- **Library download fix**: guard access to launcher settings when resolving the library URL fallback, including use from tools and tests.
- **Regression coverage**: four new offline-account cases; all 24 CTest suites pass on Windows x64.

[Release notes](docs/releases/12.0.5.md) · [Compare with 12.0.4](https://github.com/saviliy176/Prism-Faust-Fork/compare/v12.0.4-faust...v12.0.5-faust)

## Earlier releases

See [GitHub Releases](https://github.com/saviliy176/Prism-Faust-Fork/releases) and the previous-release sections of [README.md](README.md).
