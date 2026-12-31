# Security Policy & Hooking Disclosure

## How VCPE Works (Important Transparency)

VCPE is an open-source **runtime payload launcher and voice client** for Minecraft Bedrock. To display its **OreUI** voice menu directly inside Minecraft without requiring Android's system overlay permission or modifying the installed game APK, VCPE performs:

1. **In-Process DEX & Native Library Loading:** Loads the installed 64-bit Minecraft Bedrock classes and `.so` libraries inside the `com.vcpe.app` process at runtime.
2. **In-Memory Native Hooking (`libminecraftpe.so`):**
   - **GOT hook:** Replaces `eglSwapBuffers` in `libminecraftpe.so`'s GOT slot to draw the VCPE overlay inside the game's frame.
   - **Inline trampoline hooks:** Intercepts `swappy::SwappyGL::swap` (ARM64), `android_app_swap_input_buffers` (ARM64 & x86_64), and XAL profile functions (`XalUserGetGamertag`, `XalUserGetGamerPictureResult`) plus read-only diagnostic hooks for sign-in tracing.
3. **Why Play Protect / Antivirus May Warn:** Any app that dynamically loads another package's code, performs `mprotect` memory patching, or bundles a networking tool (`cloudflared`) can trigger generic heuristic warnings.
4. **How to Verify:** Every single line of Java, C++, and build script source code is published here. You can audit it yourself and compile all APKs and server binaries cleanly using `scripts/build_android.py` and `scripts/build_server.sh`, or verify official release downloads against `SHA256SUMS.txt`.

## Privacy & Network Traffic

- VCPE **does not** collect analytics, ads, or telemetry.
- Voice traffic is sent **directly** to the voice server IP/port you join (or via your chosen Cloudflare Quick Tunnel in Beta mode).
- `COPY LOG` redacts sensitive auth payloads before writing `vcpe_auth_trace.log`.

## Reporting a Vulnerability

If you discover a security issue in VCPE (client, server, tunnel bridge, or build scripts), please open a private security advisory on GitHub (**Security → Report a vulnerability**) or create an issue without posting sensitive keys/tokens publicly.

## Supported Versions

| Version | Supported |
|---------|-----------|
| `0.0.1-beta` | ✅ Active |
