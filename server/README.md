# VCPE Dedicated Voice Server (`v0.0.1-beta`)

Lightweight standalone C++17 UDP voice relay server for **VCPE** (Linux & Windows, `x86_64`).

> **Recommended over Cloudflare Tunnel (Beta):** Hosting this dedicated UDP server gives noticeably **lower latency**, **less jitter**, **higher audio quality**, and **stronger connection stability** than routing audio over UDP-over-WebSocket Cloudflare Tunnels.

## Features

- Direct raw UDP relay (`ABVC` control plane + RFC 3550 RTP voice packets, `PT=98` IMA-ADPCM / `PT=11` PCM16)
- Room cap of **1–6 players** (hard maximum: **6**)
- Automatic duplicate name numbering (`Player`, `Player (2)`, `Player (3)`, …)
- Automatic LAN discovery beacon (`UDP 24455`, disable with `--discovery-port 0`)
- Player avatar relay (`ABVC|AVATAR`)
- Idle peer timeout cleanup (default `15s`)
- Zero external runtime dependencies (single executable on Linux & Windows)

## Quick Start

### Linux (`x86_64`)

```bash
chmod +x vcpe-server-linux-x86_64
./vcpe-server-linux-x86_64 --name "My VCPE Room" --port 24454 --max-players 6
```

### Windows (`x86_64`)

```powershell
.\vcpe-server-windows-x86_64.exe --name "My VCPE Room" --port 24454 --max-players 6
```

## CLI Options

| Flag | Default | Description |
|------|---------|-------------|
| `--bind <ip>` | `0.0.0.0` | IPv4 address to bind |
| `--port <port>` | `24454` | UDP voice port (`1–65535`) |
| `--discovery-port <port>` | `24455` | UDP LAN beacon port (`0` disables) |
| `--name <label>` | `VCPE Voice Server` | Room name advertised on LAN |
| `--max-players <1-6>` | `6` | Maximum players allowed in the room |
| `--timeout <sec>` | `15` | Idle peer timeout in seconds |
| `--quiet` | off | Suppress join/leave event logs |
| `--help` | — | Show CLI help |

## Firewall & Ports

Open/forward **UDP `24454`** (required for voice) and optionally **UDP `24455`** (LAN discovery only).

See [../docs/SERVER_GUIDE.md](../docs/SERVER_GUIDE.md) for systemd deployment and hosting tips.
