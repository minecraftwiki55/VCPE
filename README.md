<div align="center">

![VCPE Banner](docs/images/banner.png)

[![Version](https://img.shields.io/badge/version-0.0.1--beta-3C8527?style=for-the-badge)](https://github.com/minecraftwiki55/VCPE/releases/tag/v0.0.1-beta)
[![License: MIT](https://img.shields.io/badge/license-MIT-4A4A4A?style=for-the-badge)](LICENSE)
[![Android](https://img.shields.io/badge/Android-ARM64%20%7C%20x86__64-2563EB?style=for-the-badge)](#downloads-v001-beta)
[![Server](https://img.shields.io/badge/Server-Linux%20%7C%20Windows-2563EB?style=for-the-badge)](docs/SERVER_GUIDE.md)
[![Noise Suppression](https://img.shields.io/badge/NS-RNNoise-3C8527?style=for-the-badge)](#ns-noise-suppression--audio-engine)
[![Built with AI](https://img.shields.io/badge/Built%20with-AI-E8B923?style=for-the-badge)](#transparency-notices)

**Open-source in-game voice chat client & dedicated UDP server for Minecraft Bedrock.**  
Rendered natively inside the game via OpenGL ES in a square, beveled **OreUI** style — with real-time **RNNoise** neural noise suppression, **6-player rooms**, **LAN hosting**, and **Cloudflare Tunnel (Beta)**.

[Downloads](#-downloads-v001-beta) • [UI Showcase](#-ui-showcase) • [NS Noise Suppression](#-ns-noise-suppression--audio-engine) • [Server vs Tunnel](#-dedicated-server-vs-cloudflare-tunnel-beta) • [Architecture](docs/ARCHITECTURE.md) • [Security](SECURITY.md)

</div>

---

## Transparency Notices

> [!IMPORTANT]
> **Runtime Payload & Memory Hooking Disclosure**  
> **VCPE works by acting as a runtime launcher/payload host and hooking Minecraft Bedrock in memory.**  
> It does **not** modify your installed Minecraft APK on disk. At launch time, VCPE injects the installed game's DEX/native libraries into its process, then applies native **GOT and inline memory hooks** to `libminecraftpe.so` (specifically `eglSwapBuffers` / `SwappyGL::swap` to draw the in-game OreUI overlay, `android_app_swap_input_buffers` to handle touch & keyboard events, and XAL profile functions to read your Gamertag & Gamerpic). Because memory hooking and dynamic code loading can look suspicious in closed-source apps, **the entire source code is open and auditable** here under the MIT License. See [SECURITY.md](SECURITY.md) for full details.

> [!NOTE]
> **Built with Artificial Intelligence**  
> This project (**VCPE** — client, native OpenGL ES overlay, audio pipeline, cross-platform dedicated server, build scripts, and documentation) was **built with Artificial Intelligence** in collaboration with the repository maintainer (`minecraftwiki55`). Review the source code, test builds, and report any issues on GitHub!

---

## ✨ Key Features

- **In-Game OreUI Overlay (No External Overlay Permission Needed):** A draggable floating microphone button and 4-tab voice modal (`VOICE`, `SERVERS`, `TUNNEL`, `LAN HOST`) rendered directly inside Minecraft's own OpenGL ES context using Minecraft-inspired typography and square beveled borders.
- **6-Player Voice Rooms with Auto Deduplication:** Each room supports up to **6 players**. If multiple players join with the same name or Xbox account, the server automatically appends `(2)`, `(3)`, and so on (`Player`, `Player (2)`, `Player (3)`).
- **Real-Time Neural Noise Suppression (`NS`):** Powered by **RNNoise** (`48 kHz` / `10 ms` frames), stripping background fan, keyboard, wind, and static noise in real time before compression and transmission.
- **Dedicated Server (Linux & Windows `x86_64`):** Standalone single-binary C++17 UDP relay server with zero external runtime dependencies.
- **LAN Hosting & Auto-Discovery:** Start a local UDP voice room right from the launcher or in-game `LAN HOST` tab; other players on the same Wi-Fi discover it automatically via UDP broadcast (`24455`).
- **Cloudflare Tunnel (Beta):** Optional zero-port-forwarding host mode supporting **Public** rooms (auto-listed under `SCAN`) and **Private** rooms protected by a **6-digit code**. Starting a tunnel auto-joins you; leaving your room auto-stops the tunnel.
- **Automatic Xbox Profile Sync:** Reads your in-game Gamertag and Gamerpic automatically when signed in (falls back to a colored initial badge if no picture is available).
- **Local Mic Test (`TEST`):** Built-in loopback button to hear your own voice in real time — ideal for testing your microphone and toggling `NS:ON` vs `NS:OFF`.

---

## 📸 UI Showcase

### 1. Launcher Overview
Launch Minecraft Bedrock through VCPE with instant version detection, built-in LAN server controls, optional Cloudflare Tunnel (Beta), Xbox sign-in helper, and one-tap diagnostic log export.

![Annotated VCPE Launcher](docs/images/annotated_launcher.png)

### 2. In-Game Floating Microphone Overlay
Once inside Minecraft, VCPE renders a crisp, square **OreUI microphone button** inside the game's OpenGL ES render loop. Tap it to toggle the voice panel, or drag it anywhere on screen.

![Annotated In-Game Overlay](docs/images/annotated_ingame_overlay.png)

### 3. `VOICE` Tab — 6-Player Roster & `NS:ON`
The main voice panel displays all 6 room slots, live `TX`/`RX` packet counters, a real-time audio activity meter, and quick controls for `JOIN`, `MIC ON`, `AUDIO` (deafen), **`NS:ON`**, and `TEST` (local loopback).

![Annotated Voice Tab](docs/images/annotated_voice_tab.png)

### 4. `SERVERS`, `TUNNEL (BETA)`, & `LAN HOST` Tabs
Save custom server names (`IP:Port`), auto-discover LAN and live Public Tunnel rooms, join Private 6-digit rooms without any VPN, or host directly from your phone.

![Annotated Servers, Tunnel & LAN Host Tabs](docs/images/annotated_servers_tunnel.png)

---

## 🎙 `NS` (Noise Suppression) & Audio Engine

VCPE ships with a dedicated real-time audio pipeline tuned for mobile voice chat:

| Stage | Details |
|-------|---------|
| **Capture / Playback** | Android `AAudio` (`48 kHz` mono) on Android; `PulseAudio` on Linux host tests |
| **`NS` — Noise Suppression** | Vendored **RNNoise** recurrent neural network running at `48 kHz` (`480` samples / `10 ms` frames) |
| **Voice Codec** | `16 kHz` mono **IMA-ADPCM** (`RFC 3550 RTP`, Payload Type `PT=98`) with `PCM16` (`PT=11`) fallback |
| **Jitter Buffer** | Adaptive jitter buffer to smooth mobile Wi-Fi/cellular packet arrival |
| **Local Loopback (`TEST`)** | Plays your processed mic straight to your headphones so you can verify `NS:ON` vs `NS:OFF` immediately |

### What does `NS:ON` actually do?
- When **`NS:ON`** is enabled (green button in the `VOICE` tab), every `10 ms` microphone frame passes through **RNNoise** before downsampling and encoding.
- Steady background sounds (cooling fans, AC hum, wind, distant traffic, light keyboard clicks) are strongly attenuated while keeping human speech clear and natural.
- Toggle **`NS:OFF`** anytime if you are using a studio microphone or want raw unprocessed audio.

---

## 🌐 Dedicated Server vs. Cloudflare Tunnel (Beta)

![Dedicated Server vs Cloudflare Tunnel Comparison](docs/images/server_vs_tunnel.png)

> [!TIP]
> **Always prefer the Dedicated Server when possible.**  
> Running **`vcpe-server-linux-x86_64`** or **`vcpe-server-windows-x86_64.exe`** uses **direct raw UDP** (`24454`) without any WebSocket/HTTPS wrapping. This gives you **significantly better audio quality, lower latency, less jitter, and much higher stability** than **Cloudflare Tunnel (Beta)**, which encapsulates UDP over HTTPS WebSocket through an extra edge relay hop and depends on the host phone staying awake.

---

## 📦 Downloads (`v0.0.1-beta`)

Download the official release binaries from the [**GitHub Releases page (`v0.0.1-beta`)**](https://github.com/minecraftwiki55/VCPE/releases/tag/v0.0.1-beta):

| File | Platform / Arch | Purpose |
|------|-----------------|---------|
| **`VCPE-0.0.1-beta-android-arm64.apk`** | Android (`arm64-v8a`, API 26+) | Main VCPE client APK for modern 64-bit ARM phones/tablets *(includes `cloudflared` for Tunnel Beta host)* |
| **`VCPE-0.0.1-beta-android-x86_64.apk`** | Android (`x86_64`, API 26+) | VCPE client APK for 64-bit x86 Android emulators / Chromebooks *(Dedicated/LAN UDP client; no ARM `cloudflared`)* |
| **`vcpe-server-linux-x86_64`** | Linux (`x86_64`) | Dedicated standalone UDP voice server (**Best quality**) |
| **`vcpe-server-windows-x86_64.exe`** | Windows (`x86_64`) | Dedicated standalone UDP voice server (**Best quality**, static binary) |
| **`SHA256SUMS.txt`** | Checksums | SHA-256 verification hashes for all 4 release binaries |

### Quick Start

1. **Install the APK matching your device architecture** (`arm64-v8a` for almost all real phones/tablets, `x86_64` for x86_64 emulators) alongside your matching 64-bit Minecraft Bedrock installation.
2. **Recommended — Start a Dedicated Voice Server:**
   - **Linux:**
     ```bash
     chmod +x vcpe-server-linux-x86_64
     ./vcpe-server-linux-x86_64 --name "My Room" --port 24454 --max-players 6
     ```
   - **Windows (PowerShell / CMD):**
     ```powershell
     .\vcpe-server-windows-x86_64.exe --name "My Room" --port 24454 --max-players 6
     ```
3. **Open VCPE**, tap **`PLAY`**, tap the floating **microphone button**, open **`SERVERS`**, and either pick your auto-discovered LAN room or tap **`+ ADD`** and enter your server's `IP:24454`.
4. Check [server/README.md](server/README.md) and [docs/SERVER_GUIDE.md](docs/SERVER_GUIDE.md) for port forwarding (`UDP 24454`) and systemd service setup.

---

## 🛠 Building from Source

### Prerequisites
- **Android APKs:** Android SDK (`aapt2`, `d8`, `apksigner`, `android.jar`), Android NDK (`aarch64-linux-android26-clang++` and/or `x86_64-linux-android26-clang++`), JDK (`javac`, `keytool`), Python 3.
- **Dedicated Servers:** `g++` (Linux) and `x86_64-w64-mingw32-g++` (Windows cross-compile).

### Build Commands

```bash
# Build Android ARM64 APK (16KB page-aligned .so)
python3 scripts/build_android.py --abi arm64-v8a --output dist/VCPE-0.0.1-beta-android-arm64.apk

# Build Android x86_64 APK (16KB page-aligned .so)
python3 scripts/build_android.py --abi x86_64 --output dist/VCPE-0.0.1-beta-android-x86_64.apk

# Build Linux & Windows x86_64 dedicated voice servers
./scripts/build_server.sh
```

> Pass `--cloudflared /path/to/cloudflared-android-arm64` to `build_android.py` when building `arm64-v8a` if you want embedded Cloudflare Tunnel (Beta) host support.

---

## ⚠ Known Beta Limitations (`v0.0.1-beta`)

- **Xbox Sign-In inside the payload launcher:** On some modified/OEM Minecraft packages (`Error Code: Mooshroom`), XAL initialization under a secondary package name may fail even when the original game signs in directly. Use `COPY LOG` to attach the `AUTH TRACE` when reporting issues.
- **Cloudflare Tunnel (Beta):** Only available as a host on `arm64-v8a` builds that bundle `cloudflared`. Audio quality and latency are lower than a dedicated Linux/Windows server.
- **64-bit Minecraft Bedrock Required:** 32-bit (`armeabi-v7a` / `x86`) Minecraft installations are not supported.
- **Experimental Status:** Expect occasional bugs while in `0.0.1-beta`.

---

## 📄 Documentation

- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — Runtime payload, native hooks, OpenGL ES OreUI renderer, audio pipeline, and ABVC protocol.
- [docs/SERVER_GUIDE.md](docs/SERVER_GUIDE.md) — Hosting Linux & Windows dedicated voice servers.
- [SECURITY.md](SECURITY.md) — Memory hooking transparency, Play Protect / AV notes, and vulnerability reporting.
- [CONTRIBUTING.md](CONTRIBUTING.md) — How to contribute and submit PRs.
- [CHANGELOG.md](CHANGELOG.md) — Release notes for `v0.0.1-beta`.

## ⚖ Legal & Disclaimer

VCPE is an independent open-source project released under the [MIT License](LICENSE).  
**Minecraft** and **Minecraft Bedrock** are trademarks of **Mojang AB / Microsoft Corporation**. VCPE is not affiliated with, endorsed by, or sponsored by Mojang AB or Microsoft.
