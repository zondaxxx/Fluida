<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/fluida/hero-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/fluida/hero-light.svg">
  <img alt="Fluida — клиент Telegram для macOS со стилями Mono и Liquid Glass" src="docs/assets/fluida/hero-dark.svg" width="100%">
</picture>

<br>

[English](README.md) &nbsp;·&nbsp; **Русский**

<br>

[![Release](https://img.shields.io/github/v/release/zondaxxx/Fluida?style=for-the-badge&color=D6FA59&labelColor=111318&label=РЕЛИЗ)](https://github.com/zondaxxx/Fluida/releases/latest)
[![Platform](https://img.shields.io/badge/macOS-Apple%20Silicon%20(arm64)-85CBFF?style=for-the-badge&logo=apple&logoColor=white&labelColor=111318)](https://github.com/zondaxxx/Fluida/releases/latest)
[![CI](https://img.shields.io/github/actions/workflow/status/zondaxxx/Fluida/build-macos.yml?branch=v1.0.0&style=for-the-badge&labelColor=111318&label=СБОРКА)](https://github.com/zondaxxx/Fluida/actions/workflows/build-macos.yml)
[![License](https://img.shields.io/badge/Лицензия-GPL--3.0-B4A5FF?style=for-the-badge&labelColor=111318)](LICENSE)

<br>

Клиент Telegram для macOS с оформлением **Mono**, нативным **Liquid Glass** (`NSGlassEffectView`), плавными анимациями и гибкими настройками приватности.

<br>

[**Скачать последний DMG для macOS**](https://github.com/zondaxxx/Fluida/releases/latest) &nbsp;·&nbsp; [Руководство для macOS](docs/fluida.md) &nbsp;·&nbsp; [Анимации и жесты](#анимации-и-жесты) &nbsp;·&nbsp; [Возможности](#возможности)

</div>

<p align="center">
  <img src="docs/assets/fluida/accent-bar.svg" width="100%" alt="">
</p>

## Два стиля: Mono и Liquid Glass

Свободно переключайся между плотными контрастными панелями **Mono** и нативным полупрозрачным **Liquid Glass** — в сочетании со светлой, тёмной или системной темой и 7 встроенными акцентами.

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/preview-mono.webp" alt="Стиль Fluida Mono" width="100%">
      <br><sub><b>Mono</b> — плотные тёмные и светлые панели, контрастный лаймовый акцент и растровый фон профиля</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/preview-glass.webp" alt="Стиль Fluida Liquid Glass" width="100%">
      <br><sub><b>Liquid Glass</b> — нативная полупрозрачность <code>NSGlassEffectView</code>, тонкий контур и матовые панели</sub>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/preview-profile.webp" alt="Полноэкранный профиль Fluida" width="100%">
      <br><sub><b>Полноэкранный профиль</b> — обложка, музыка, истории, архив и подарки в одном экране</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/preview-settings.webp" alt="Разделённые настройки Fluida" width="100%">
      <br><sub><b>Настройки и аккаунты</b> — единая боковая навигация и быстрое переключение аккаунтов</sub>
    </td>
  </tr>
</table>

<p align="center">
  <img src="docs/assets/fluida/accent-bar.svg" width="100%" alt="">
</p>

## Анимации и жесты

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/demo-chat.webp" alt="Анимация отправки сообщений" width="100%">
      <br><sub><b>Плавная отправка</b> — дуговой полёт текста, переход волны записи в голосовое и уменьшение кружка</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/demo-gestures.webp" alt="Жесты трекпада в чате" width="100%">
      <br><sub><b>Жесты на трекпаде</b> — свайп двумя пальцами для ответа, контекстное меню и зум фото</sub>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/demo-calls.webp" alt="Анимация аудиозвонка Mono" width="100%">
      <br><sub><b>Аудиозвонки Mono</b> — точечный контур вокруг аватара, реагирующий на голос</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/demo-onboarding.webp" alt="Переход после входа в профиль" width="100%">
      <br><sub><b>Вход и раскрытие профиля</b> — точечная волна складывается прямо в обложку профиля</sub>
    </td>
  </tr>
</table>

<p align="center"><sub><i>Демо записаны без доступа к сети на тестовых аккаунтах и синтетических медиа.</i></sub></p>

<p align="center">
  <img src="docs/assets/fluida/accent-bar.svg" width="100%" alt="">
</p>

## Возможности

| Дизайн и движение | Приватность и инструменты |
| :--- | :--- |
| **Mono и Liquid Glass** с независимым выбором палитры | **Гибкий режим призрака** с точной настройкой статусов |
| **Светлая / тёмная / авто** под тему macOS и сохранённые обои | **История сообщений** для удалённых и изменённых записей |
| **7 акцентов** и **3 встроенных обоев** с затемнением `0–80%` | **Режим стримера**, скрывающий меню и метки аккаунтов |
| **Доводка к коротким постам** в ленте каналов | **Локальный Telegram Premium** и кастомизация интерфейса |
| **Force Click** на трекпаде для превью медиа и быстрой реакции | **Переводчик**, свои шрифты и локальные фильтры чатов |
| **Учёт уменьшения анимаций и энергосбережения** | **Быстрое переключение аккаунтов** (`⌘ + клик` — в отдельном окне) |

<p align="center">
  <img src="docs/assets/fluida/accent-bar.svg" width="100%" alt="">
</p>

## Установка на macOS (Apple Silicon)

1. Скачай **`Fluida-macOS-arm64.dmg`** на странице [GitHub Releases](https://github.com/zondaxxx/Fluida/releases/latest).
2. Открой образ и перетащи **`Fluida.app`** в папку **`Программы` (`Applications`)**.
3. Сборка подписана локально без нотариального заверения Apple. Если macOS заблокирует первый запуск, нажми правой кнопкой на **`Fluida.app`** → **Открыть** или выполни:

```bash
xattr -dr com.apple.quarantine /Applications/Fluida.app
```

> Подробное описание навигации, жестов, обоев и портативного режима — в [руководстве для macOS](docs/fluida.md).

<details>
<summary><b>Сборка из исходников</b></summary>

<br>

На Apple Silicon с настроенным деревом Debug Ninja в `out/cache/ninja`:

```zsh
zsh tools/build_fluida_mac.zsh
```

Скрипт собирает Opus с поддержкой DRED, компилирует Fluida, упаковывает библиотеки и плагины Qt, проверяет подпись и сохраняет приложение в `out/Fluida/`. Подробности — в [docs/fluida.md](docs/fluida.md).

</details>

<p align="center">
  <img src="docs/assets/fluida/accent-bar.svg" width="100%" alt="">
</p>

## Благодарности и лицензия

- Основано на [Telegram Desktop](https://github.com/telegramdesktop/tdesktop).
- Библиотеки: `nlohmann/json`, `SQLite`, `sqlite_orm`, `Opus (DRED)`.
- Иконки: [Solar Icon Set](https://www.figma.com/community/file/1166831539721848736).
- Распространяется по лицензии [GPL-3.0](LICENSE).
