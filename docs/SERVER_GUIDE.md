# Dedicated Voice Server Hosting Guide

Hosting the standalone **VCPE Dedicated Voice Server** (`vcpe-server-linux-x86_64` or `vcpe-server-windows-x86_64.exe`) is the **strongly recommended** way to play with friends. Direct raw UDP gives dramatically better audio quality, lower latency, and fewer dropouts than Cloudflare Tunnel (Beta).

---

## 1. Running on Linux (`x86_64`)

```bash
chmod +x vcpe-server-linux-x86_64
./vcpe-server-linux-x86_64 --name "Survival Squad" --port 24454 --max-players 6
```

### Firewall (UFW example)
```bash
sudo ufw allow 24454/udp
# Optional: only needed for LAN discovery on local networks
sudo ufw allow 24455/udp
```

### Optional `systemd` Service (`/etc/systemd/system/vcpe-server.service`)
```ini
[Unit]
Description=VCPE Dedicated Voice Server
After=network.target

[Service]
Type=simple
ExecStart=/opt/vcpe/vcpe-server-linux-x86_64 --name "My VCPE Room" --port 24454 --discovery-port 0 --max-players 6
Restart=on-failure
RestartSec=3

[Install]
WantedBy=multi-user.target
```

Enable and start:
```bash
sudo systemctl daemon-reload
sudo systemctl enable --now vcpe-server
```

---

## 2. Running on Windows (`x86_64`)

Open **PowerShell** or **Command Prompt** in the folder containing `vcpe-server-windows-x86_64.exe`:

```powershell
.\vcpe-server-windows-x86_64.exe --name "Survival Squad" --port 24454 --max-players 6
```

Allow **UDP port `24454`** (and optionally `24455` for LAN discovery) through **Windows Defender Firewall** when prompted, or add an inbound UDP rule.

---

## 3. Port Forwarding (Playing Over the Internet)

1. Assign your host PC a static local IP address (or use a cheap VPS with a public IPv4).
2. On your router, forward **UDP `24454`** → your host PC's local IP port **`24454`**.
   - You do **not** need to forward `24455` over the internet; pass `--discovery-port 0` on public VPS servers.
3. Share `<YOUR_PUBLIC_IP>:24454` with up to **6 friends**.
4. In Minecraft via VCPE: open the mic button → **`SERVERS`** → **`+ ADD`** → enter a Server Name, IP, and port `24454` → tap to join.

---

## 4. Duplicate Names & Room Limit

- **Maximum players per room:** Hard-capped at `6` (`--max-players 1` to `6`).
- **Duplicate names:** If two players join as `Steve`, the second automatically receives `Steve (2)`, the third `Steve (3)`, etc.
- **Idle timeout:** Disconnected/dropped peers are automatically cleaned up after `15` seconds by default (configurable via `--timeout <sec>`).
