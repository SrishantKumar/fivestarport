# GTA V — FiveStarPort (Windows Edition)

**Port by Srishant Kumar** — built on the `GTA5web` Rust host architecture (`eframe`/`egui` + `axum` + `tokio`) with a modern 2026 GTA-themed launcher, animated splash screen, and dedicated WebGPU app-window launch.

## Features
- **Runs the Real Game Natively on Windows 10/11:** Local COOP/COEP (`Cross-Origin-Opener-Policy: same-origin`, `Cross-Origin-Embedder-Policy: require-corp`) asset & save host with Range streaming, launching directly into a borderless Chromium/Edge WebGPU app window (`--app`).
- **Offline Story Mode & Sandbox Mode:** Separate persistent saves per mode stored locally.
- **2026 Modern GTA-Themed UI:** Animated startup splash screen (*"Port by Srishant Kumar"*), dark obsidian & emerald/gold glassmorphic cards, live host telemetry, and built-in console log.
- **LAN & Public Tunnel Support:** Optional LAN hosting with private TLS certificates or Cloudflare Quick Tunnels.

## Build on Windows
1. Install [Rust](https://rustup.rs/).
2. Run:
   ```cmd
   cargo build --release
   ```
3. Executable: `target\release\gta-browser-launcher.exe` (staged as `GTA5-FiveStarPort.exe` in CI).
