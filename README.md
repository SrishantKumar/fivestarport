# GTA V — FiveStarPort (Windows Edition)

[![Windows 10/11](https://img.shields.io/badge/Platform-Windows%2010%20%7C%2011%20(x64)-0078D6?logo=windows&logoColor=white)](#)
[![WebGPU](https://img.shields.io/badge/Graphics-WebGPU%20%2B%20WASM64-22C55E)](#)
[![Rust](https://img.shields.io/badge/Launcher-Rust%20(eframe%20%2B%20axum)-orange?logo=rust)](#)

<p align="center">
  <img src="assets/app.png" alt="FiveStarPort Logo" width="160">
</p>

> **Grand Theft Auto V — Native Windows 10 & 11 (x64) Desktop Launcher & Host**  
> **Port by [Srishant Kumar](https://github.com/SrishantKumar)**

FiveStarPort is a standalone Windows desktop launcher and local COOP/COEP game host built on the `GTA5web` Rust architecture, designed to run the WebAssembly memory64 + WebGPU GTA V engine natively on Windows laptops and PCs with **Offline Story Mode** and **Sandbox Mode**.

---

## Highlights

- **Modern 2026 GTA-Themed UI:** Sleek dark obsidian interface with interactive **Offline Story Mode** and **Sandbox Mode** cards, live host telemetry, and an integrated console log.
- **Dedicated Borderless Game Window:** Automatically launches into a clean Chromium/Edge WebGPU app window (`--app`) with hardware acceleration and no browser clutter.
- **Local COOP/COEP Asset & Save Host:** Built-in `axum` HTTP/HTTPS server with `Cross-Origin-Opener-Policy: same-origin`, `Cross-Origin-Embedder-Policy: require-corp`, byte-range streaming for `.rpf` archives, and persistent per-mode saves.
- **Offline Story & Sandbox Modes:** Separate save slots per mode; play completely offline with your local game assets.
- **LAN & Tunnel Hosting:** Optional LAN discovery/TLS certificates or Cloudflare Quick Tunnel support for multiplayer testing.

---

## System Requirements

| Component | Minimum | Recommended |
|---|---|---|
| **OS** | Windows 10 (x64) or Windows 11 | Windows 11 (64-bit) |
| **CPU** | 4-core modern x64 processor | 6+ core processor |
| **RAM** | 8 GB | 16 GB or more |
| **GPU** | WebGPU-capable integrated or dedicated GPU | Dedicated DX12/Vulkan GPU |
| **Runtime** | Microsoft Edge or Google Chrome (pre-installed on Windows 10/11) | Latest Microsoft Edge / Chrome |

---

## Quick Start

1. Download `GTA5-FiveStarPort.exe` from the [GitHub Actions](../../actions) artifacts (or build from source below).
2. Run `GTA5-FiveStarPort.exe`.
3. Click **Browse…** and select your extracted game assets folder.
4. Choose **Offline Story Mode** or **Sandbox Mode**.
5. Click **▶ START & PLAY GAME**.

---

## Build from Source (Windows)

### Prerequisites
- [Rust (stable)](https://rustup.rs/) with MSVC build tools (`Desktop development with C++` in Visual Studio 2022).

### Build & Run
```cmd
cargo build --release
```
The compiled executable will be at:
```text
target\release\gta-browser-launcher.exe
```

Run tests:
```cmd
cargo test --locked --all-targets -- --test-threads=1
```

---

## Credits

- **Windows Port & UI:** [Srishant Kumar](https://github.com/SrishantKumar)
- **Base Architecture:** [GTA5web](https://github.com/SrishantKumar/GTA5web)
