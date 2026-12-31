# Contributing to VCPE

Thank you for checking out **VCPE**! Contributions, bug reports, and pull requests are welcome.

> Note: This project was initially built with AI assistance and is still in **`v0.0.1-beta`**. Please keep changes focused, clean, and well-tested.

## Development Workflow

1. Fork the repository and create a branch from `main`.
2. Make your changes cleanly under `android/`, `server/`, `scripts/`, or `docs/`.
3. **Never commit** binaries (`.apk`, `.so`, `.exe`, `.o`), keystores (`.keystore`), or personal logs/tokens.
4. Test your build locally:
   - Server (Linux & Windows): `./scripts/build_server.sh`
   - Android (`arm64-v8a` / `x86_64`): `python3 scripts/build_android.py --abi arm64-v8a`
5. Open a Pull Request describing:
   - What changed and why
   - Which platform(s)/ABI(s) you tested (`arm64-v8a`, `x86_64`, Linux, Windows)
   - Screenshots (if changing UI)

## Reporting Bugs

Please include:
- VCPE version (`0.0.1-beta`) and APK ABI (`arm64-v8a` or `x86_64`)
- Android version & device model
- Installed Minecraft Bedrock version
- Output from **`COPY LOG`** in the VCPE launcher (when relevant)
