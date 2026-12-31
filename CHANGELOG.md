# Changelog

All notable changes to **VCPE** are documented here.

## [v0.0.1-beta] - 2026-12-31

First public open-source beta release of **VCPE**.

### Added
- **Standalone Android Client (`arm64-v8a` & `x86_64`):** Runtime payload launcher with 16KB page-aligned native libraries (`libvcpe_voice.so`).
- **In-Game OreUI Overlay:** Draggable floating microphone button and 4-tab voice modal (`VOICE`, `SERVERS`, `TUNNEL`, `LAN HOST`) rendered directly inside Minecraft Bedrock's OpenGL ES context.
- **6-Player Voice Rooms:** Real-time UDP relay with automatic duplicate player name numbering (`Player`, `Player (2)`, `Player (3)`, …).
- **RNNoise Noise Suppression (`NS:ON` / `NS:OFF`):** Real-time neural denoising at `48 kHz` (`10 ms` frames) integrated into the capture pipeline alongside `TEST` local mic loopback.
- **Optimized Audio Codec:** `16 kHz` mono IMA-ADPCM (`RFC 3550 RTP PT=98`) with `PCM16` (`PT=11`) compatibility and adaptive jitter buffer.
- **Cross-Platform Dedicated Voice Server (`Linux` & `Windows x86_64`):** Standalone C++17 binaries with zero external runtime dependencies, LAN discovery beacons (`UDP 24455`), and idle timeout cleanup.
- **LAN Hosting & Cloudflare Tunnel (Beta):** Built-in LAN server host + optional Public / 6-digit Private Cloudflare Quick Tunnel (on `arm64-v8a` builds bundling `cloudflared`), with auto-join and auto-stop on leave.
- **Automatic Xbox Profile Integration:** Reads in-game Gamertag & Gamerpic automatically (falls back to colored initial avatar).
- **Open-Source Documentation & Visuals:** OreUI-styled banner, annotated UI guides, server-vs-tunnel quality comparison, architecture docs, server hosting guide, and security/hooking disclosure.

### Known Beta Notes
- Dedicated Linux/Windows voice servers are recommended for best audio quality and lowest latency over Cloudflare Tunnel (Beta).
- Some OEM/modified Minecraft installs may still encounter Xbox Sign-In `Error Code: Mooshroom` under secondary launcher package names; `COPY LOG` includes `AUTH TRACE` for diagnostics.
