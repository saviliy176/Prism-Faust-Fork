# Changelog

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
