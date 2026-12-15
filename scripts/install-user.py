#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Build and install Screenshot for the current account."""
import argparse
import fcntl
import hashlib
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile


APPS = ("holonight-screenshot", "holonight-color-picker")
DESKTOPS = ("org.holonight.Screenshot.desktop", "org.holonight.ColorPicker.desktop")
ICON_DIR = "icons/hicolor/scalable/apps"
ICONS = tuple(f"{ICON_DIR}/{app}.svg" for app in APPS)


def fingerprint(path):
    if path.is_symlink():
        return ["link", os.readlink(path)]
    if path.is_file():
        with path.open("rb") as stream:
            digest = hashlib.file_digest(stream, "sha256").hexdigest()
        return ["file", digest, path.stat().st_mode & 0o777]
    return ["other"] if path.exists() else None


def replace(path, source):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=path.parent) as directory:
        temporary = Path(directory) / path.name
        shutil.copy2(source, temporary, follow_symlinks=False)
        temporary.replace(path)


def desktop_command(path):
    # Desktop Entry strings are unescaped before Exec quoting is interpreted.
    command = str(path).replace("%", "%%")
    command = "".join("\\" + c if c in '\\"$`' else c for c in command)
    return ('"' + command + '"').replace("\\", "\\\\")


def payload(stage, prefix, data, bin_dir):
    files = {}
    for index, app in enumerate(APPS):
        installed = prefix / "bin" / app
        files[installed] = stage / "bin" / app
        link = stage / app
        link.symlink_to(installed)
        files[bin_dir / app] = link

        desktop = stage / "share/applications" / DESKTOPS[index]
        lines = desktop.read_text().splitlines()
        lines = ["Exec=" + desktop_command(installed) if line.startswith("Exec=") else line
                 for line in lines]
        desktop.write_text("\n".join(lines) + "\n")
        files[data / "applications" / desktop.name] = desktop
    for icon in ICONS:
        files[data / icon] = stage / "share" / icon
    return files


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--uninstall", action="store_true")
    args = parser.parse_args()
    if os.geteuid() == 0:
        parser.error("run as the account receiving the installation, without sudo")
    home = Path.home()
    data = Path(os.environ.get("XDG_DATA_HOME") or home / ".local/share")
    if not data.is_absolute() or any(c in str(data) for c in "\r\n"):
        parser.error("XDG_DATA_HOME must be an absolute path without line breaks")
    prefix = data / "holonight-screenshot-install"
    bin_dir = home / ".local/bin"
    source = Path(__file__).resolve().parents[1]
    prefix.mkdir(parents=True, exist_ok=True)
    if prefix.is_symlink():
        parser.error(f"installation directory is a symbolic link: {prefix}")
    manifest = prefix / "manifest.json"
    with (prefix / "lock").open("a") as lock, tempfile.TemporaryDirectory() as directory:
        fcntl.flock(lock, fcntl.LOCK_EX)
        work = Path(directory)
        if manifest.is_symlink():
            parser.error(f"installation manifest is a symbolic link: {manifest}")
        old = json.loads(manifest.read_text()) if manifest.exists() else {}
        allowed = {str(prefix / "bin" / app) for app in APPS}
        allowed.update(str(bin_dir / app) for app in APPS)
        allowed.update(str(data / "applications" / name) for name in DESKTOPS)
        allowed.update(str(data / icon) for icon in ICONS)
        if old.keys() - allowed:
            parser.error("installation manifest contains unexpected paths")
        if args.uninstall:
            retained = {}
            for name, expected in old.items():
                path = Path(name)
                actual = fingerprint(path)
                if actual == expected:
                    path.unlink()
                elif actual is not None:
                    retained[name] = expected
                    print(f"Preserved modified file: {path}")
            updated = retained
        else:
            for name in sorted(allowed):
                actual = fingerprint(Path(name))
                if actual is not None and actual != old.get(name):
                    parser.error(f"installation would overwrite an unmanaged or modified path: {name}")
            build = work / "build"
            stage = work / "stage"
            subprocess.run(["cmake", "-S", source, "-B", build, "-G", "Ninja",
                            "-DCMAKE_BUILD_TYPE=Release", "-DBUILD_TESTING=OFF",
                            "-DCMAKE_INSTALL_PREFIX=/usr", "-DCMAKE_INSTALL_BINDIR=bin",
                            "-DCMAKE_INSTALL_DATADIR=share", "-DCMAKE_INSTALL_LIBDIR=lib"],
                           check=True)
            subprocess.run(["cmake", "--build", build], check=True)
            subprocess.run(["cmake", "--install", build], check=True,
                           env={**os.environ, "DESTDIR": str(stage)})
            files = payload(stage / "usr", prefix, data, bin_dir)
            updated = old.copy()
            for path, staged in files.items():
                actual = fingerprint(path)
                if actual is not None and actual != old.get(str(path)):
                    parser.error(f"installation path changed during the build: {path}")
                replace(path, staged)
                updated[str(path)] = fingerprint(path)
                record = work / "manifest.json"
                record.write_text(json.dumps(updated, indent=2) + "\n")
                replace(manifest, record)
        record = work / "manifest.json"
        record.write_text(json.dumps(updated, indent=2) + "\n")
        replace(manifest, record)
        print("Removal finished." if args.uninstall else f"Installed commands in {bin_dir}")


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, subprocess.CalledProcessError) as error:
        raise SystemExit(str(error)) from error
