# SPDX-License-Identifier: GPL-3.0-or-later
"""Compare Arch package Qt minimums with build versions and ELF version needs."""

import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

MODULES = {
    "qt6-base": ("Core", "Gui", "Widgets", "DBus"),
    "qt6-declarative": ("Qml", "Quick"),
}
LIBRARIES = {f"libQt6{module}.so.6": dep for dep, modules in MODULES.items() for module in modules}
PROGRAMS = ("holonight-screenshot", "holonight-color-picker")


def metadata_minor(contents, dependency, build=False):
    if build:
        prefix = f"installed = {dependency}-"
        pattern = r"6\.([1-9][0-9]*)\.[0-9]+-[0-9]+(?:\.[0-9]+)?-x86_64"
        source = ".BUILDINFO"
    else:
        prefix = f"depend = {dependency}"
        pattern = r">=6\.([1-9][0-9]*)"
        source = ".PKGINFO"

    values = [line[len(prefix):] for line in contents.splitlines() if line.startswith(prefix)]
    match = re.fullmatch(pattern, values[0]) if len(values) == 1 else None
    if not match or int(match[1]) < 11:
        raise ValueError(f"{source}: missing or invalid {dependency} version: {values}")
    return int(match[1])


def elf_minors(output, program):
    # Each File entry owns the following Name entries until the next library.
    _, _, needs = output.partition("Version needs section")
    required = {}
    dependency = None
    for line in needs.splitlines():
        if library := re.search(r"File: (\S+)", line):
            dependency = LIBRARIES.get(library[1])
        if dependency and (name := re.search(r"Name: Qt_6(?:\.([0-9]+))?\s", line)):
            required[dependency] = max(required.get(dependency, 0), int(name[1] or 0))
    if "qt6-base" not in required:
        raise ValueError(f"{program}: no Qt base ELF version requirements found")
    return required


def verify(pkginfo, buildinfo, programs):
    errors = []
    declared = {}
    for dep in MODULES:
        declared[dep] = metadata_minor(pkginfo, dep)
        built = metadata_minor(buildinfo, dep, build=True)
        if declared[dep] != built:
            errors.append(f"{dep}: declared 6.{declared[dep]}, build requires 6.{built}")
    for program, output in programs.items():
        for dep, minor in elf_minors(output, program).items():
            if minor > declared[dep]:
                errors.append(f"{program}: {dep} declared 6.{declared[dep]}, ELF requires 6.{minor}")
    if errors:
        raise ValueError("\n".join(errors))


def check(assets):
    packages = list(assets.glob("*.pkg.tar.zst"))
    if len(packages) != 1:
        raise ValueError(f"expected one Arch package in {assets}, found {len(packages)}")

    def member(path):
        return subprocess.check_output(["bsdtar", "-xOf", packages[0], path])

    pkginfo = member(".PKGINFO").decode()
    buildinfo = member(".BUILDINFO").decode()
    programs = {}
    with tempfile.TemporaryDirectory() as directory:
        for program in PROGRAMS:
            path = Path(directory) / program
            path.write_bytes(member(f"usr/bin/{program}"))
            programs[program] = subprocess.check_output(
                ["readelf", "-WV", path], env={**os.environ, "LC_ALL": "C"}, text=True
            )
    verify(pkginfo, buildinfo, programs)


if __name__ == "__main__":
    try:
        check(Path(sys.argv[1]))
    except (OSError, subprocess.CalledProcessError, ValueError) as error:
        sys.exit(str(error))
