# Fluida

<img src="Telegram/Resources/art/ayu/default/app.png" width="100" alt="Fluida">

[ [English](README.md)  | Русский ]

Клиент Telegram для компьютера на базе [AyuGram](https://github.com/AyuGram/AyuGramDesktop) и [Telegram Desktop](https://github.com/telegramdesktop/tdesktop).

[Fluida для macOS](docs/fluida.md)

## Возможности Fluida

- Полный режим призрака (настраиваемый)
- История удалений и изменений сообщений
- Кастомизация шрифта
- Режим Стримера
- Локальный телеграм премиум
- Переводчик
- Превью медиа и быстрая реакция при сильном нажатии на тачпад (macOS)
- Оформление Mono и Liquid Glass со светлой и тёмной палитрами
- Переход от входа к профилю, анимации отправки сообщений и навигация по постам

Функции исходного проекта описаны в [документации AyuGram](https://docs.ayugram.one/desktop/).

## Скачать

### macOS (Apple Silicon)

Актуальный DMG-образ доступен на странице [GitHub Releases](https://github.com/zondaxxx/Fluida/releases/latest).

Подробности по установке и возможностям описаны в [руководстве Fluida](docs/fluida.md).

## Загрузки исходного проекта AyuGram

Команды ниже устанавливают AyuGram. Инструкции для Fluida находятся [в отдельном руководстве](docs/fluida.md).

### Windows

#### Официальная версия

Вы можете скачать готовый бинарный файл со вкладки [Releases](https://github.com/AyuGram/AyuGramDesktop/releases) или из
[Телеграм канала](https://t.me/AyuGramReleases).

#### Winget

```bash
winget install RadolynLabs.AyuGramDesktop
```

#### Scoop

```bash
scoop bucket add extras
scoop install ayugram
```

#### Сборка вручную

Следуйте [официальному руководству](https://github.com/AyuGram/AyuGramDesktop/blob/dev/docs/building-win.md), если
вы хотите собрать AyuGram сами.

### macOS

#### Официальная версия

Вы можете скачать подписанный пакет со вкладки [Releases](https://github.com/AyuGram/AyuGramDesktop/releases).

#### Homebrew

```bash
brew install --cask ayugram
```

### Arch Linux

#### Из исходников (рекомендованный способ)

Установите `ayugram-desktop` из [AUR](https://aur.archlinux.org/packages/ayugram-desktop).

#### Готовые бинарники

Установите `ayugram-desktop-bin` из [AUR](https://aur.archlinux.org/packages/ayugram-desktop-bin).

Примечание: данный пакет собирается не нами.

### NixOS

#### Флейк (рекомендуется)

Установите `ayugram-desktop` из [ndfined-crp/ayugram-desktop](https://github.com/ndfined-crp/ayugram-desktop)

#### Nixpkgs

Установите `ayugram-desktop` из [nixpkgs](https://search.nixos.org/packages?channel=unstable&show=ayugram-desktop)

### ALT Linux

[Sisyphus](https://packages.altlinux.org/en/sisyphus/srpms/ayugram-desktop/)

### Gentoo Linux

Инструкцию по установке можно найти в [этом репозитории](https://codeberg.org/OverLessArtem/ayugram-ebuild-gentoo).

### Void Linux
Инструкцию по установке можно найти в [этом репозитории](https://codeberg.org/OverLessArtem/ayugram-template-void)

### EPM

`epm play ayugram`

### Fedora

Из репозитория [RPM Fusion](https://admin.rpmfusion.org/pkgdb/package/free/ayugram-desktop/).

```bash
dnf install ayugram-desktop
```

### Любой другой Линукс дистрибутив

Flatpak: https://github.com/0FL01/AyuGramDesktop-flatpak

Или следуйте [официальному руководству](https://github.com/AyuGram/AyuGramDesktop/blob/dev/docs/building-linux.md).

## Пожертвования

[Поддержать разработчиков исходного проекта AyuGram](https://docs.ayugram.one/donate/)

## Использованные материалы

### Телеграм клиенты

- [Telegram Desktop](https://github.com/telegramdesktop/tdesktop)
- [Kotatogram](https://github.com/kotatogram/kotatogram-desktop)
- [64Gram](https://github.com/TDesktop-x64/tdesktop)
- [Forkgram](https://github.com/forkgram/tdesktop)

### Использованные библиотеки

- [JSON for Modern C++](https://github.com/nlohmann/json)
- [SQLite](https://github.com/sqlite/sqlite)
- [sqlite_orm](https://github.com/fnc12/sqlite_orm)

### Иконки

- [Solar Icon Set](https://www.figma.com/community/file/1166831539721848736)

### Боты

- [TelegramDB](https://t.me/tgdatabase) для получения юзернейма по ID (до закрытия бесплатной версии 2 апреля 2026)
