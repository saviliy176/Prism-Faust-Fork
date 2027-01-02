# Changelog

## 12.0.7

- **Сборки по коду приглашения**: установка отдельного экземпляра из публичного репозитория GitHub без входа в GitHub у получателя.
- **Предпросмотр перед установкой**: название, описание, необязательные обложка и адрес сервера, версия Minecraft, компоненты, ревизия, количество и размер файлов.
- **Публикация из лаунчера**: явный выбор модов, конфигурации, ресурспаков и шейдерпаков; новая ревизия существующей сборки сохраняет её код приглашения.
- **Подключение GitHub**: токен с доступом к выбранному репозиторию, существующий вход через Git Credential Manager и необязательное сохранение подключения в диспетчере учётных данных Windows. Сохранение изначально выключено.
- **Управляемые обновления**: просмотр добавлений, изменений, удалений, локальных правок и конфликтов до применения. Новые версии устанавливаются по запросу пользователя.
- **Снимки и откат**: перед обновлением сохраняется состояние управляемых файлов; восстановление предыдущей версии не затрагивает миры и сохранения.
- **Новое окно Pack invitations**: три вкладки, оформление в текущей теме, короткие переходы, прогресс и отмена с безопасным завершением текущего дискового шага.
- **Согласованное обновление экземпляра**: запуск блокируется на время изменения файлов, а профиль компонентов перечитывается с диска без записи устаревших данных поверх обновления.
- **Свежие данные GitHub**: проверка ревизий обходит устаревший кеш списка релизов после публикации новой версии сборки.

Поддерживаются публичные репозитории GitHub; приватные сборки в эту версию не входят. Windows x64 Release собран успешно; все **30 наборов CTest прошли**. На публичной сборке проверены публикация двух ревизий, анонимная загрузка, установка, обновление и откат с восстановлением локальной правки. Проверены запуск упакованного приложения и сохранность посторонних файлов и файла-маркера мира; игровая сессия Minecraft для 12.0.7 не проводилась.

[Описание версии и инструкция](docs/releases/12.0.7.md)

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
