#!/usr/bin/env python3
"""Build the Android app, keeping every download, cache and temporary file under .tools."""

import argparse
import json
import os
from pathlib import Path
import subprocess
import sys

ROOT = Path(__file__).resolve().parent.parent
TOOLS = ROOT / ".tools"
PROJECT = ROOT / "android"
NDK_VERSION = "28.2.13676358"


def first_folder(description, candidates, required):
    for candidate in candidates:
        if candidate and (Path(candidate) / required).exists():
            return Path(candidate)
    raise SystemExit(f"{description} was not found; install Android Studio, or set "
                     f"{'ANDROID_HOME' if 'SDK' in description else 'JAVA_HOME'}")


def android_sdk():
    home = Path.home()
    return first_folder("The Android SDK", (
        os.environ.get("ANDROID_HOME"), os.environ.get("ANDROID_SDK_ROOT"),
        os.path.join(os.environ.get("LOCALAPPDATA", home), "Android", "Sdk"),
        home / "Android" / "Sdk", home / "Library" / "Android" / "sdk"), "platforms")


def java_home():
    java = "bin/java.exe" if os.name == "nt" else "bin/java"
    return first_folder("A Java development kit", (
        os.environ.get("JAVA_HOME"),
        os.path.join(os.environ.get("ProgramFiles", ""), "Android", "Android Studio", "jbr"),
        "/opt/android-studio/jbr", "/Applications/Android Studio.app/Contents/jbr/Contents/Home"),
        java)


def escaped(path):
    """A path as a Java properties value."""
    return Path(path).as_posix().replace(":", "\\:")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("tasks", nargs="*",
                        help="Gradle tasks (default: assembleRelease)")
    build = parser.add_mutually_exclusive_group()
    build.add_argument("--release", action="store_true", help="build the release APK (the default)")
    build.add_argument("--debug", action="store_true", help="build the debug APK")
    parser.add_argument("--abis", help="comma-separated ABIs, such as arm64-v8a or x86_64")
    parser.add_argument("--jobs", type=int, help="most Gradle workers to use at once")
    options, gradle_options = parser.parse_known_args()
    if options.tasks and (options.release or options.debug):
        parser.error("give Gradle tasks or --release/--debug, not both")
    if not options.tasks:
        options.tasks = ["assembleDebug" if options.debug else "assembleRelease"]

    paths_file = TOOLS / "paths.json"
    if not paths_file.is_file() or not (TOOLS / "android").is_dir():
        raise SystemExit("run scripts/setup_android.py first")
    cmake = Path(json.loads(paths_file.read_text(encoding="utf-8"))["cmake"])

    sdk = android_sdk()
    if not (sdk / "ndk" / NDK_VERSION).is_dir():
        print(f"NDK {NDK_VERSION} is not installed; Gradle will download it into {sdk}", flush=True)
    (PROJECT / "local.properties").write_text(
        f"sdk.dir={escaped(sdk)}\ncmake.dir={escaped(cmake.parent.parent)}\n", encoding="utf-8")

    environment = dict(os.environ)
    environment["ANDROID_HOME"] = str(sdk)
    environment.pop("ANDROID_SDK_ROOT", None)
    environment["JAVA_HOME"] = str(java_home())
    folders = {"GRADLE_USER_HOME": TOOLS / "gradle-home", "TEMP": TOOLS / "tmp"}
    for name, folder in folders.items():
        folder.mkdir(parents=True, exist_ok=True)
        environment[name] = str(folder)
    environment["TMP"] = environment["TMPDIR"] = environment["TEMP"]

    wrapper = PROJECT / ("gradlew.bat" if os.name == "nt" else "gradlew")
    command = [str(wrapper), "--project-dir", str(PROJECT), "--console=plain", *options.tasks,
               f"-Prr95.python={sys.executable}"]
    if options.abis:
        command.append(f"-Prr95.abis={options.abis}")
    if options.jobs:
        command.append(f"--max-workers={options.jobs}")
    result = subprocess.run(command + gradle_options, cwd=PROJECT, env=environment)
    if result.returncode:
        raise SystemExit(result.returncode)
    for package in sorted((PROJECT / "app" / "build" / "outputs" / "apk").rglob("*.apk")):
        print(f"{package} ({package.stat().st_size / 1e6:.1f} MB)")


if __name__ == "__main__":
    main()
