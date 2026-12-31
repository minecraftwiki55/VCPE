#!/usr/bin/env python3
"""Standalone multi-ABI builder for VCPE Android APKs (arm64-v8a / x86_64)."""

from __future__ import annotations

import argparse
import os
import shutil
import struct
import subprocess
import tempfile
import zipfile
from pathlib import Path

RNNOISE_C_FILES = (
    "denoise.c",
    "rnn.c",
    "pitch.c",
    "kiss_fft.c",
    "celt_lpc.c",
    "nnet.c",
    "nnet_default.c",
    "parse_lpcnet_weights.c",
    "rnnoise_tables.c",
    "rnnoise_data_little.c",
)

ABI_TRIPLETS = {
    "arm64-v8a": "aarch64-linux-android26-clang++",
    "x86_64": "x86_64-linux-android26-clang++",
}


def run(cmd: list[str]) -> None:
    print("+", " ".join(cmd))
    subprocess.check_call(cmd)


def find_ndk_cxx(abi: str, ndk_root: Path | None) -> Path:
    exe_name = ABI_TRIPLETS[abi]
    found = shutil.which(exe_name)
    if found:
        return Path(found)
    candidates = []
    if ndk_root:
        candidates.append(ndk_root)
    for env_key in ("ANDROID_NDK_HOME", "ANDROID_NDK_ROOT", "NDK_HOME"):
        val = os.environ.get(env_key)
        if val:
            candidates.append(Path(val))
    candidates.extend([Path("/opt/android-ndk"), Path.home() / "Android/Sdk/ndk"])
    for base in candidates:
        if not base.exists():
            continue
        for hit in base.rglob(exe_name):
            if hit.is_file():
                return hit
    raise FileNotFoundError(f"Could not find NDK compiler {exe_name}. Set ANDROID_NDK_HOME or pass --ndk.")


def find_sdk_tools(sdk_root: Path | None) -> tuple[Path, Path, Path, Path]:
    roots = []
    if sdk_root:
        roots.append(sdk_root)
    for env_key in ("ANDROID_HOME", "ANDROID_SDK_ROOT"):
        val = os.environ.get(env_key)
        if val:
            roots.append(Path(val))
    roots.extend([Path("/opt/android-sdk"), Path.home() / "Android/Sdk"])

    build_tools_dirs = []
    platform_jars = []
    for root in roots:
        bt = root / "build-tools"
        if bt.is_dir():
            build_tools_dirs.extend(sorted(bt.iterdir(), reverse=True))
        pl = root / "platforms"
        if pl.is_dir():
            for p in sorted(pl.iterdir(), reverse=True):
                jar = p / "android.jar"
                if jar.is_file():
                    platform_jars.append(jar)

    aapt2 = d8 = apksigner = None
    for bt in build_tools_dirs:
        if not aapt2 and (bt / "aapt2").is_file():
            aapt2 = bt / "aapt2"
        if not d8 and (bt / "d8").is_file():
            d8 = bt / "d8"
        if not apksigner and (bt / "apksigner").is_file():
            apksigner = bt / "apksigner"

    if not aapt2:
        p = shutil.which("aapt2")
        if p:
            aapt2 = Path(p)
    if not d8:
        p = shutil.which("d8")
        if p:
            d8 = Path(p)
    if not apksigner:
        p = shutil.which("apksigner")
        if p:
            apksigner = Path(p)

    if not (aapt2 and d8 and apksigner and platform_jars):
        raise FileNotFoundError(
            "Missing Android SDK tools (aapt2, d8, apksigner, android.jar). Set ANDROID_HOME or pass --sdk."
        )
    return aapt2, d8, apksigner, platform_jars[0]


def write_aligned_stored(out_zf: zipfile.ZipFile, arcname: str, data: bytes, align: int) -> None:
    cur = out_zf.fp.tell()
    base_off = cur + 30 + len(arcname.encode("utf-8"))
    pad = (align - (base_off % align)) % align
    zi = zipfile.ZipInfo(arcname)
    zi.compress_type = zipfile.ZIP_STORED
    zi.extra = b"\x00" * pad
    out_zf.writestr(zi, data)


def verify_apk_alignment(apk_path: Path, abi: str) -> None:
    with zipfile.ZipFile(apk_path, "r") as zf, open(apk_path, "rb") as fp:
        target = f"lib/{abi}/libvcpe_voice.so"
        info = zf.getinfo(target)
        if info.compress_type != zipfile.ZIP_STORED:
            raise RuntimeError(f"{target} must be ZIP_STORED, got compress_type={info.compress_type}")
        fp.seek(info.header_offset)
        lfh = fp.read(30)
        fname_len, extra_len = struct.unpack_from("<HH", lfh, 26)
        data_offset = info.header_offset + 30 + fname_len + extra_len
        if data_offset % 16384 != 0:
            raise RuntimeError(f"{target} data offset {data_offset} is NOT 16KB-aligned")
        print(f"OK 16KB alignment: {target} @ {data_offset} (mod 16384 = 0)")


def compile_rnnoise(cc: Path, rnnoise_dir: Path, cache_dir: Path) -> list[str]:
    src_dir = rnnoise_dir / "src"
    inc_dir = rnnoise_dir / "include"
    cache_dir.mkdir(parents=True, exist_ok=True)
    objs = []
    for fname in RNNOISE_C_FILES:
        src = src_dir / fname
        obj = cache_dir / (src.stem + ".o")
        if not obj.is_file() or obj.stat().st_mtime < src.stat().st_mtime:
            run(
                [
                    str(cc),
                    "-O3",
                    "-fPIC",
                    "-fvisibility=hidden",
                    "-fno-math-errno",
                    "-Wno-unused-function",
                    "-Wno-unused-variable",
                    "-Wno-sign-compare",
                    "-Wno-missing-field-initializers",
                    f"-I{inc_dir}",
                    f"-I{src_dir}",
                    "-c",
                    str(src),
                    "-o",
                    str(obj),
                ]
            )
        objs.append(str(obj))
    return objs


def main() -> None:
    parser = argparse.ArgumentParser(description="Build standalone VCPE Android APK.")
    parser.add_argument("--abi", choices=sorted(ABI_TRIPLETS), default="arm64-v8a")
    parser.add_argument("--output", type=Path, default=None)
    parser.add_argument("--sdk", type=Path, default=None)
    parser.add_argument("--ndk", type=Path, default=None)
    parser.add_argument("--cloudflared", type=Path, default=None, help="Optional cloudflared binary for target ABI")
    parser.add_argument("--keystore", type=Path, default=None, help="Optional keystore path (outside repo)")
    parser.add_argument("--storepass", default=os.environ.get("VCPE_STOREPASS", "vcpevoice"))
    parser.add_argument("--keypass", default=os.environ.get("VCPE_KEYPASS", "vcpevoice"))
    parser.add_argument("--alias", default=os.environ.get("VCPE_KEY_ALIAS", "vcpe"))
    args = parser.parse_args()

    repo_root = Path(__file__).resolve().parent.parent
    android_dir = repo_root / "android"
    manifest = android_dir / "AndroidManifest.xml"
    res_dir = android_dir / "res"
    java_dir = android_dir / "java"
    native_src = android_dir / "native" / "src" / "vcpe_main.cpp"
    native_inc = android_dir / "native" / "include"
    rnnoise_dir = android_dir / "native" / "third_party" / "rnnoise"

    cxx = find_ndk_cxx(args.abi, args.ndk)
    cc = cxx.with_name(cxx.name.replace("clang++", "clang"))
    aapt2, d8, apksigner, android_jar = find_sdk_tools(args.sdk)
    javac = shutil.which("javac")
    keytool = shutil.which("keytool")
    if not javac or not keytool:
        raise FileNotFoundError("JDK tools (`javac`, `keytool`) are required.")

    out_apk = args.output or (repo_root / "dist" / f"VCPE-0.0.1-beta-android-{args.abi}.apk")
    out_apk = out_apk.resolve()
    out_apk.parent.mkdir(parents=True, exist_ok=True)

    cache_dir = repo_root / "build" / "obj_cache" / f"{args.abi}_rnnoise"
    rnnoise_objs = compile_rnnoise(cc, rnnoise_dir, cache_dir)

    with tempfile.TemporaryDirectory() as tmp:
        tmp_dir = Path(tmp)
        vcpe_so = tmp_dir / "libvcpe_voice.so"
        run(
            [
                str(cxx),
                "-std=c++17",
                "-O2",
                "-Wall",
                "-Wextra",
                "-shared",
                "-fPIC",
                "-fvisibility=hidden",
                "-static-libstdc++",
                "-Wl,-z,max-page-size=16384",
                "-Wl,-soname,libvcpe_voice.so",
                f"-I{native_inc}",
                f"-I{android_dir / 'native' / 'src'}",
                f"-I{rnnoise_dir / 'include'}",
                str(native_src),
                *rnnoise_objs,
                "-ldl",
                "-llog",
                "-lm",
                "-o",
                str(vcpe_so),
            ]
        )

        compiled_res = tmp_dir / "compiled_res"
        compiled_res.mkdir()
        run([str(aapt2), "compile", "--dir", str(res_dir), "-o", str(compiled_res)])
        flat_files = sorted(str(p) for p in compiled_res.glob("*.flat"))

        java_gen = tmp_dir / "gen"
        java_gen.mkdir()
        res_apk = tmp_dir / "res.apk"
        run(
            [
                str(aapt2),
                "link",
                "--package-id",
                "0x7e",
                "--allow-reserved-package-id",
                "--min-sdk-version",
                "26",
                "--target-sdk-version",
                "28",
                "-I",
                str(android_jar),
                "--manifest",
                str(manifest),
                "--java",
                str(java_gen),
                "-o",
                str(res_apk),
                *flat_files,
            ]
        )

        classes_dir = tmp_dir / "classes"
        classes_dir.mkdir()
        java_sources = sorted(
            [str(p) for p in java_dir.rglob("*.java")] + [str(p) for p in java_gen.rglob("*.java")]
        )
        run(
            [
                javac,
                "-source",
                "1.8",
                "-target",
                "1.8",
                "-classpath",
                str(android_jar),
                "-d",
                str(classes_dir),
                *java_sources,
            ]
        )

        dex_dir = tmp_dir / "dex"
        dex_dir.mkdir()
        class_files = sorted(str(p) for p in classes_dir.rglob("*.class"))
        run(
            [
                str(d8),
                "--min-api",
                "26",
                "--lib",
                str(android_jar),
                "--output",
                str(dex_dir),
                *class_files,
            ]
        )

        unsigned_apk = tmp_dir / "unsigned.apk"
        with zipfile.ZipFile(unsigned_apk, "w") as out_zf:
            with zipfile.ZipFile(res_apk, "r") as res_zf:
                for info in res_zf.infolist():
                    data = res_zf.read(info.filename)
                    if info.filename == "resources.arsc":
                        write_aligned_stored(out_zf, info.filename, data, 4)
                    else:
                        zi = zipfile.ZipInfo(info.filename)
                        zi.compress_type = zipfile.ZIP_DEFLATED
                        out_zf.writestr(zi, data)

            for dex_file in sorted(dex_dir.glob("classes*.dex")):
                out_zf.write(dex_file, arcname=dex_file.name, compress_type=zipfile.ZIP_DEFLATED)

            write_aligned_stored(out_zf, f"lib/{args.abi}/libvcpe_voice.so", vcpe_so.read_bytes(), 16384)

            if args.cloudflared and args.cloudflared.is_file():
                out_zf.write(
                    args.cloudflared,
                    arcname=f"lib/{args.abi}/libcloudflared.so",
                    compress_type=zipfile.ZIP_DEFLATED,
                )

        ks_path = args.keystore or (repo_root / "build" / "vcpe-debug.keystore")
        ks_path.parent.mkdir(parents=True, exist_ok=True)
        if not ks_path.is_file():
            run(
                [
                    keytool,
                    "-genkeypair",
                    "-keystore",
                    str(ks_path),
                    "-alias",
                    args.alias,
                    "-keyalg",
                    "RSA",
                    "-keysize",
                    "2048",
                    "-validity",
                    "10000",
                    "-storepass",
                    args.storepass,
                    "-keypass",
                    args.keypass,
                    "-dname",
                    "CN=VCPE,O=OpenSource,C=US",
                ]
            )

        run(
            [
                str(apksigner),
                "sign",
                "--ks",
                str(ks_path),
                "--ks-key-alias",
                args.alias,
                "--ks-pass",
                f"pass:{args.storepass}",
                "--key-pass",
                f"pass:{args.keypass}",
                "--v1-signing-enabled",
                "false",
                "--v2-signing-enabled",
                "true",
                "--v3-signing-enabled",
                "true",
                "--out",
                str(out_apk),
                str(unsigned_apk),
            ]
        )
        run([str(apksigner), "verify", "--verbose", str(out_apk)])
        verify_apk_alignment(out_apk, args.abi)
        print(f"BUILT APK: {out_apk} ({out_apk.stat().st_size:,} bytes)")


if __name__ == "__main__":
    main()
