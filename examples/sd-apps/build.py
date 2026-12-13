#!/usr/bin/env python3
"""Build all CrossPlay SD-card WebAssembly example apps (and test probe).

Usage:
    python3 examples/sd-apps/build.py [--wasi-sdk /path/to/wasi-sdk]

Produces `app.wasm` next to each app's `manifest.json` under `examples/sd-apps/`.
"""

import argparse
import os
import pathlib
import shutil
import subprocess
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
SDK_DIR = ROOT / "sdk"
APPS_LOCAL = ROOT / "src" / "apps_local"
EXAMPLES_DIR = ROOT / "examples" / "sd-apps"
PROBE_SRC = ROOT / "host-tests" / "sdapps" / "fixtures" / "sandbox_probe.cpp"
PROBE_OUT = ROOT / "host-tests" / "sdapps" / "fixtures" / "sandbox_probe.wasm"

APPS = [
    ("pomodoro", [APPS_LOCAL / "pomodoro"]),
    ("connectfour", [APPS_LOCAL / "connectfour"]),
    ("sign", [APPS_LOCAL / "sign"]),
    ("weather", []),
]


def find_clang(wasi_sdk: str | None) -> tuple[pathlib.Path, pathlib.Path | None]:
    candidates = []
    if wasi_sdk:
        candidates.append(pathlib.Path(wasi_sdk))
    env_sdk = os.environ.get("WASI_SDK_PATH")
    if env_sdk:
        candidates.append(pathlib.Path(env_sdk))
    candidates.extend([
        pathlib.Path.home() / ".cp-tools" / "wasi-sdk-35.0-x86_64-windows",
        pathlib.Path("/opt/wasi-sdk"),
    ])

    exe = "clang++.exe" if os.name == "nt" else "clang++"
    for base in candidates:
        c = base / "bin" / exe
        if c.exists():
            sysroot = base / "share" / "wasi-sysroot"
            return c, sysroot if sysroot.exists() else None

    found = shutil.which("clang++")
    if found:
        return pathlib.Path(found), None
    raise SystemExit("error: could not find WASI SDK clang++; pass --wasi-sdk or set WASI_SDK_PATH")


def compile_wasm(clang: pathlib.Path, sysroot: pathlib.Path | None, src: pathlib.Path, out: pathlib.Path,
                 extra_includes: list[pathlib.Path]) -> None:
    # Compile as a freestanding/reactor wasm32 module with NO WASI imports:
    # every host interaction goes strictly through CrossPlay's `env.cp_*` ABI.
    cmd = [
        str(clang),
        "--target=wasm32-wasip1",
        "-std=gnu++2a",
        "-O3",
        "-fno-exceptions",
        "-fno-rtti",
        "-mexec-model=reactor",
        "-nostartfiles",
        f"-I{SDK_DIR}",
    ]
    if sysroot:
        cmd.append(f"--sysroot={sysroot}")
    for inc in extra_includes:
        cmd.append(f"-I{inc}")

    cmd.extend([
        str(src),
        "-o",
        str(out),
        "-Wl,--no-entry",
        "-Wl,--allow-undefined",
        "-Wl,--strip-all",
        "-Wl,--initial-memory=131072",
        "-Wl,--max-memory=524288",
    ])
    print(f"Building {out.relative_to(ROOT)} ...")
    subprocess.run(cmd, check=True)
    size_kb = out.stat().st_size / 1024.0
    print(f"  -> {out.stat().st_size} bytes ({size_kb:.1f} KiB)")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("--wasi-sdk", default=None, help="Path to WASI SDK root")
    args = parser.parse_args()

    clang, sysroot = find_clang(args.wasi_sdk)
    print(f"Using clang++: {clang}")

    for name, includes in APPS:
        src = EXAMPLES_DIR / name / "main.cpp"
        out = EXAMPLES_DIR / name / "app.wasm"
        compile_wasm(clang, sysroot, src, out, includes)

    compile_wasm(clang, sysroot, PROBE_SRC, PROBE_OUT, [])


if __name__ == "__main__":
    main()
