# VCPE Architecture

This document describes how **VCPE (`v0.0.1-beta`)** works internally — including its runtime payload architecture, native memory hooks, OpenGL ES OreUI renderer, real-time audio pipeline, and networking protocol.

---

## 1. High-Level Overview

```text
┌──────────────────────────────────────────────────────────┐
│                com.vcpe.app (Launcher Host)              │
│  VcpeApp / VcpeLaunchActivity / VcpeBridge               │
│   • Discovers installed 64-bit Minecraft Bedrock         │
│   • Injects game DEX + native library paths in memory    │
│   • Attaches game AssetManager resources                 │
│   • Preloads libminecraftpe.so & runtime helpers         │
│   • Loads libvcpe_voice.so (native voice + OreUI engine) │
└───────────────────────────┬──────────────────────────────┘
                            │ starts com.mojang.minecraftpe.MainActivity
                            ▼
┌──────────────────────────────────────────────────────────┐
│              In-Process Minecraft Bedrock                │
│                                                          │
│  [eglSwapBuffers GOT / SwappyGL::swap]                   │
│       └──► VcpeGlUi (Square OreUI OpenGL ES Overlay)     │
│                                                          │
│  [android_app_swap_input_buffers inline hook]            │
│       └──► Touch / Drag / Keyboard Interception          │
│                                                          │
│  [XAL Profile Hooks (ARM64)]                             │
│       └──► Auto Gamertag & Gamerpic Sync                 │
│                                                          │
│  [Audio Engine: AAudio 48kHz]                            │
│       └──► RNNoise NS (480 samples / 10ms)               │
│             └──► Downsample 16kHz + IMA-ADPCM (PT=98)    │
│                   └──► UDP Socket / WS Tunnel Bridge     │
└──────────────────────────────────────────────────────────┘
```

---

## 2. Runtime Payload Injection & Memory Hooking

1. **No On-Disk Modification:** VCPE never patches, re-signs, or modifies the installed Minecraft APK.
2. **ClassLoader & Native Library Injection (`VcpeBridge.java`):**
   - Locates the installed 64-bit Minecraft Bedrock package (`arm64-v8a` on ARM64, `x86_64` on x86_64).
   - Injects its DEX paths and native library search paths (extracting `.so` files from split APKs into private `codeCacheDir` when needed).
   - Attaches Minecraft's asset paths via `AssetManager.addAssetPath` so `MainActivity` loads game resources seamlessly.
3. **Native Hooks (`vcpe_main.cpp` + `elf_hooks.h`):**
   - **Render Hook:** Patches the `eglSwapBuffers` GOT slot (and `swappy::SwappyGL::swap` on ARM64) so VCPE renders its OreUI overlay directly inside the game's frame buffer without requiring Android's `SYSTEM_ALERT_WINDOW` permission.
   - **Input Hook:** Installs an inline trampoline hook on `android_app_swap_input_buffers` (`16` bytes on ARM64, `15` bytes on x86_64) to consume touch, drag, and key events while the voice modal is open.
   - **Profile Hooks (ARM64):** Hooks `XalUserGetGamertag` and `XalUserGetGamerPictureResult` to automatically populate your Xbox Gamertag and avatar inside the voice roster.
   - **Diagnostic XAL Hooks (ARM64 Android):** Non-destructive tracing hooks used solely to populate `AUTH TRACE` inside `COPY LOG` when diagnosing sign-in issues.

---

## 3. Audio Pipeline & `NS` (Noise Suppression)

- **Audio Backend:** Uses Android `AAudio` at `48 kHz` mono for low-latency capture and playback.
- **`NS` (RNNoise):** Vendored official C implementation of **RNNoise** (`android/native/third_party/rnnoise/`). Each `10 ms` (`480`-sample) frame is processed by RNNoise before encoding when `NS:ON` is active.
- **Compression:** Audio is resampled to `16 kHz` mono and encoded into **IMA-ADPCM** (`20 ms` / `320`-sample frames) inside **RFC 3550 RTP** packets with Payload Type **`PT=98`**. Legacy uncompressed `PCM16` (`PT=11`) is also supported on decode.
- **Adaptive Jitter Buffer:** Smooths out network arrival variance before upsampling back to `48 kHz` for playback.
- **Local Loopback (`TEST`):** Feeds processed microphone frames directly into the local playback buffer so users can check mic volume and RNNoise behavior offline.

---

## 4. Network Protocol (`ABVC` + `RTP`)

### Control Plane (UTF-8 pipe-delimited UDP packets prefixed with `ABVC|`)
| Packet | Direction | Purpose |
|--------|-----------|---------|
| `ABVC\|JOIN\|<ssrc>\|<name>` | Client → Server | Join voice room |
| `ABVC\|JOIN_OK\|<assigned>\|<count>\|<max>\|<roster>` | Server → Client | Join accepted (auto-deduped name) |
| `ABVC\|JOIN_DENY\|ROOM_FULL\|<count>\|<max>` | Server → Client | Rejected (room at 6-player cap) |
| `ABVC\|PING\|<ssrc>` / `ABVC\|PONG\|...` | Bidirectional | Keep-alive & NAT binding refresh |
| `ABVC\|ROSTER\|<count>\|<max>\|<csv>` | Server → All | Updated member list |
| `ABVC\|AVATAR\|<ssrc>\|<hex1024>` | Bidirectional | Compact `32×32` RGB565 avatar relay |
| `ABVC\|DISCOVER` / `ABVC\|BEACON\|...` | UDP `24455` | LAN auto-discovery broadcast |
| `ABVC\|LEAVE\|<ssrc>` | Client → Server | Graceful disconnect |

### Voice Plane
- Standard 12-byte RFC 3550 RTP header (`version=2`, `PT=98` IMA-ADPCM or `PT=11` PCM16, sequence, timestamp, `ssrc`).
- The server forwards each RTP packet to all other peers in the room (never echoing back to the sender).

---

## 5. Cloudflare Tunnel (Beta) Bridge

When hosting a tunnel on `arm64-v8a`:
1. Starts the embedded local LAN UDP voice server (`127.0.0.1:<port>`).
2. Starts `VcpeWsTunnel` (`vcpe_ws_tunnel.h`), a lightweight local HTTP/WebSocket bridge that wraps `ABVC` and `RTP` datagrams in binary WebSocket frames.
3. Launches the bundled `cloudflared` binary in Quick Tunnel mode pointing at the local bridge port.
4. Supports **Public** (announced to the tunnel directory for automatic `SCAN` discovery) and **Private** (hidden, requires a **6-digit access code**).
5. Automatically joins the host into their own room and tears down the tunnel when the host leaves.

Because WebSocket-over-HTTPS runs over TCP through an external relay hop, **dedicated raw UDP servers always achieve lower latency and cleaner audio.**
