#!/usr/bin/env python3
"""Download the pinned Android dependencies into .tools without changing system folders."""

import argparse
from concurrent.futures import ThreadPoolExecutor
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import subprocess
import tarfile
import zipfile

import setup_tools
from setup_tools import TOOLS, digest

ANDROID = TOOLS / "android"
SDL3_VERSION = "3.4.20"
PACKAGES = {
    "sdl3": (
        f"https://github.com/libsdl-org/SDL/releases/download/release-{SDL3_VERSION}/SDL3-devel-{SDL3_VERSION}-android.zip",
        "535320e58f3bd7235b3e15f940595cdeeb9b8c0aa6b3810ff127345e3567d4da",
    ),
    "xz": (
        "https://github.com/tukaani-project/xz/releases/download/v5.8.5/xz-5.8.5.tar.gz",
        "7393bd41ebac79c9817547f27b599a55db5574978f5902453f5a9e6665fec789",
    ),
    "fluidsynth": (
        "https://github.com/FluidSynth/fluidsynth/archive/refs/tags/v2.6.4.tar.gz",
        "ee31ce876b17ab2d0e65f8f53269e99994e9b0621bf870dfdd1d2da750a10f9f",
    ),
    "gcem": (
        "https://github.com/kthohr/gcem/archive/012ae73c6d0a2cb09ffe86475f5c6fba3926e200.tar.gz",
        "34ab0ee87a9eb26d3087fa9b49c2572ea8ee03db0c9705b83648301a3a3fc172",
    ),
}


def safe(name):
    path = PurePosixPath(name)
    if path.is_absolute() or ".." in path.parts or ":" in name or "\\" in name:
        raise RuntimeError(f"unsafe archive path: {name}")
    return path


def unpack(archive, destination):
    """Unpack a release archive, dropping the single top folder source tarballs have."""
    if archive.suffix == ".zip":
        with zipfile.ZipFile(archive) as package:
            for member in package.infolist():
                safe(member.filename)
            package.extractall(destination)
        return
    with tarfile.open(archive) as package:
        members = []
        for member in package.getmembers():
            path = safe(member.name)
            # Links are only used by files the build does not need, and Windows may refuse them.
            if len(path.parts) < 2 or not (member.isfile() or member.isdir()):
                continue
            member.name = str(PurePosixPath(*path.parts[1:]))
            members.append(member)
        package.extractall(destination, members=members, filter="data")


def acquire(item):
    name, (url, expected) = item
    downloads = TOOLS / "downloads"
    downloads.mkdir(parents=True, exist_ok=True)
    suffix = ".zip" if url.endswith(".zip") else ".tar.gz"
    archive = downloads / f"android-{name}-{expected[:12]}{suffix}"
    if not archive.exists() or digest(archive) != expected:
        part = archive.with_name(archive.name + ".part")
        print(f"Downloading {name}", flush=True)
        subprocess.run(["curl", "--fail", "--location", "--retry", "3", "--silent", "--show-error",
                        "--output", str(part), url], check=True)
        if digest(part) != expected:
            raise RuntimeError(f"SHA-256 mismatch for {name}; not extracting")
        part.replace(archive)
    destination = ANDROID / name
    marker = destination / ".package-sha256"
    if marker.is_file() and marker.read_text().strip() == expected:
        print(f"Verified cached {name}", flush=True)
        return
    if destination.exists() and any(destination.iterdir()):
        raise RuntimeError(f"{destination} is nonempty without a matching package marker")
    destination.mkdir(parents=True, exist_ok=True)
    unpack(archive, destination)
    marker.write_text(expected + "\n", encoding="utf-8")
    print(f"Installed project-local {name}", flush=True)


def host_tools():
    """CMake and Ninja: pinned downloads on Windows, the installed ones elsewhere."""
    if os.name == "nt":
        packages = {name: setup_tools.PACKAGES[name] for name in ("cmake", "ninja")}
        with ThreadPoolExecutor(max_workers=2) as executor:
            list(executor.map(setup_tools.acquire, packages.items()))
        return {"cmake": str(setup_tools.unique_match(TOOLS / "cmake", "*/bin/cmake.exe")),
                "ninja": str(setup_tools.unique_match(TOOLS / "ninja", "ninja.exe"))}
    found = {name: shutil.which(name) for name in ("cmake", "ninja")}
    missing = [name for name, path in found.items() if not path]
    if missing:
        raise SystemExit(f"install {' and '.join(missing)} first")
    return found


def main():
    argparse.ArgumentParser(description=__doc__).parse_args()
    paths = host_tools()
    with ThreadPoolExecutor(max_workers=4) as executor:
        list(executor.map(acquire, PACKAGES.items()))
    aar = ANDROID / "sdl3" / f"SDL3-{SDL3_VERSION}.aar"
    if not aar.is_file():
        raise RuntimeError(f"{aar} is missing from the SDL3 package")
    paths_file = TOOLS / "paths.json"
    known = json.loads(paths_file.read_text(encoding="utf-8")) if paths_file.is_file() else {}
    known.update(paths)
    paths_file.write_text(json.dumps(known, indent=2) + "\n", encoding="utf-8")
    print("Android dependencies are ready", flush=True)


if __name__ == "__main__":
    main()
