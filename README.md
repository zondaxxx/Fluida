<div align="center">

<picture>
  <source media="(prefers-color-scheme: dark)" srcset="docs/assets/fluida/hero-dark.svg">
  <source media="(prefers-color-scheme: light)" srcset="docs/assets/fluida/hero-light.svg">
  <img alt="Fluida — Mono and Liquid Glass Telegram Client for macOS" src="docs/assets/fluida/hero-dark.svg" width="100%">
</picture>

<br>

**English** &nbsp;·&nbsp; [Русский](README-RU.md)

<br>

[![Release](https://img.shields.io/github/v/release/zondaxxx/Fluida?style=for-the-badge&color=D6FA59&labelColor=111318&label=RELEASE)](https://github.com/zondaxxx/Fluida/releases/latest)
[![Platform](https://img.shields.io/badge/macOS-Apple%20Silicon%20(arm64)-85CBFF?style=for-the-badge&logo=apple&logoColor=white&labelColor=111318)](https://github.com/zondaxxx/Fluida/releases/latest)
[![CI](https://img.shields.io/github/actions/workflow/status/zondaxxx/Fluida/build-macos.yml?branch=v1.0.0&style=for-the-badge&labelColor=111318&label=BUILD)](https://github.com/zondaxxx/Fluida/actions/workflows/build-macos.yml)
[![License](https://img.shields.io/badge/License-GPL--3.0-B4A5FF?style=for-the-badge&labelColor=111318)](LICENSE)

<br>

A refined desktop Telegram client crafted with **Mono** surfaces, native macOS **Liquid Glass** (`NSGlassEffectView`), fluid motion, and thoughtful privacy controls.

<br>

[**Download latest macOS DMG**](https://github.com/zondaxxx/Fluida/releases/latest) &nbsp;·&nbsp; [macOS Guide (RU)](docs/fluida.md) &nbsp;·&nbsp; [Motion & Demos](#motion--gestures) &nbsp;·&nbsp; [Features](#features)

</div>

<p align="center">
  <img src="docs/assets/fluida/accent-bar.svg" width="100%" alt="">
</p>

## Two Signatures: Mono & Liquid Glass

Switch effortlessly between dense, high-contrast **Mono** surfaces and native translucent **Liquid Glass** panels — paired with Light, Dark, or Auto system palettes and 7 built-in accent colors.

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/preview-mono.webp" alt="Fluida Mono theme" width="100%">
      <br><sub><b>Mono</b> — solid obsidian &amp; light surfaces, crisp lime contrast, halftone profile cover</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/preview-glass.webp" alt="Fluida Liquid Glass theme" width="100%">
      <br><sub><b>Liquid Glass</b> — native <code>NSGlassEffectView</code> translucency, hairline borders &amp; frosted bars</sub>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/preview-profile.webp" alt="Fluida Fullscreen Profile" width="100%">
      <br><sub><b>Fullscreen Profile</b> — halftone cover art, music, stories, archive &amp; gifts in one view</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/preview-settings.webp" alt="Fluida Split Settings" width="100%">
      <br><sub><b>Split Settings &amp; Multi-Account</b> — unified sidebar navigation &amp; instant account switcher</sub>
    </td>
  </tr>
</table>

<p align="center">
  <img src="docs/assets/fluida/accent-bar.svg" width="100%" alt="">
</p>

## Motion & Gestures

<table>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/demo-chat.webp" alt="Fluid message sending animation" width="100%">
      <br><sub><b>Fluid Message Sending</b> — arc-flight text, voice waveform morph &amp; video circle transition</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/demo-gestures.webp" alt="Trackpad gestures animation" width="100%">
      <br><sub><b>Trackpad Gestures</b> — two-finger swipe-to-reply ring, context menu &amp; smooth media zoom</sub>
    </td>
  </tr>
  <tr>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/demo-calls.webp" alt="Mono incoming audio call animation" width="100%">
      <br><sub><b>Mono Audio Calls</b> — voice-reactive dotted halo expanding around the caller avatar</sub>
    </td>
    <td width="50%" align="center">
      <img src="docs/assets/fluida/demo-onboarding.webp" alt="Login to profile reveal animation" width="100%">
      <br><sub><b>Onboarding &amp; Profile Reveal</b> — dotted wave transition folding into the profile cover</sub>
    </td>
  </tr>
</table>

<p align="center"><sub><i>Demos recorded offline using synthetic accounts and sample media.</i></sub></p>

<p align="center">
  <img src="docs/assets/fluida/accent-bar.svg" width="100%" alt="">
</p>

## Features

| Design & Motion | Privacy & Power Tools |
| :--- | :--- |
| **Mono & Liquid Glass** panel styles with independent palette switching | **Flexible Ghost Mode** with granular read/typing/online controls |
| **Light / Dark / Auto** synced with macOS appearance & saved wallpapers | **Message History** for deleted and edited messages |
| **7 built-in accent colors** & **3 wallpapers** with `0–80%` dimming | **Streamer Mode** hiding account menus & badges on capture |
| **Optional channel post snapping** for comfortable reading | **Local Telegram Premium** unlocks & visual customization |
| **Force Click** media preview & quick reaction on Mac trackpads | **Built-in Translator**, custom fonts & local message filters |
| **Respects Reduce Motion & Power Saving** automatically | **Quick Multi-Account Switcher** (`⌘ + Click` opens in separate window) |

<p align="center">
  <img src="docs/assets/fluida/accent-bar.svg" width="100%" alt="">
</p>

## Install on macOS (Apple Silicon)

1. Download **`Fluida-macOS-arm64.dmg`** from [GitHub Releases](https://github.com/zondaxxx/Fluida/releases/latest).
2. Open the DMG and drag **`Fluida.app`** into **`Applications`**.
3. The build is ad-hoc signed without Apple notarization. If macOS blocks the first launch, right-click **`Fluida.app`** → **Open**, or run:

```bash
xattr -dr com.apple.quarantine /Applications/Fluida.app
```

> Detailed walkthrough of navigation, gestures, wallpapers, and portable mode is available in the [macOS Guide (Russian)](docs/fluida.md).

<details>
<summary><b>Build from source</b></summary>

<br>

With a configured Debug Ninja tree in `out/cache/ninja` on Apple Silicon macOS:

```zsh
zsh tools/build_fluida_mac.zsh
```

The script builds Opus with DRED support, compiles Fluida, bundles libraries and Qt plugins, verifies the ad-hoc signature, and outputs the packaged app under `out/Fluida/`. See [docs/fluida.md](docs/fluida.md) for details.

</details>

<p align="center">
  <img src="docs/assets/fluida/accent-bar.svg" width="100%" alt="">
</p>

## Credits & License

- Built on [Telegram Desktop](https://github.com/telegramdesktop/tdesktop).
- Libraries: `nlohmann/json`, `SQLite`, `sqlite_orm`, `Opus (DRED)`.
- Icons: [Solar Icon Set](https://www.figma.com/community/file/1166831539721848736).
- Distributed under the [GPL-3.0 License](LICENSE).
