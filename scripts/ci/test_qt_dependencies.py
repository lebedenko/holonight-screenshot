# SPDX-License-Identifier: GPL-3.0-or-later
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from check_qt_dependencies import PROGRAMS, check, verify


def metadata(base=12, declarative=12):
    return f"""depend = qt6-base>=6.{base}
depend = qt6-declarative>=6.{declarative}
depend = qt6-svg
"""


def buildinfo(minor=12):
    return f"""installed = qt6-base-6.{minor}.1-2-x86_64
installed = qt6-declarative-6.{minor}.1-1-x86_64
"""


def elf(minor=12, module="Quick", version="6"):
    return f"""Version needs section '.gnu.version_r' contains 2 entries:
  0x0000: Version: 1  File: libQt6Core.so.6  Cnt: 2
  0x0010:   Name: Qt_6.{minor}  Flags: none  Version: 24
  0x0020:   Name: Qt_6  Flags: none  Version: 2
  0x0030: Version: 1  File: libQt6{module}.so.6  Cnt: 1
  0x0040:   Name: Qt_{version}  Flags: none  Version: 15
"""


class QtDependencies(unittest.TestCase):
    def test_recipe(self):
        recipe = Path(__file__).resolve().parents[2] / "packaging/arch/PKGBUILD.in"
        script = r"""
            source "$1"
            core=$2
            pkg-config() {
                case "$2" in
                    Qt6Core) echo "$core" ;;
                    Qt6Qml) echo 6.13.2 ;;
                    *) return 1 ;;
                esac
            }
            cmake() { :; }
            package || exit 1
            printf '%s\n' "${depends[@]}"
        """
        for version in ("6.11.0", "6.12.1", "", "6.12.x", "6.10.9", "7.0.0"):
            with self.subTest(version=version):
                result = subprocess.run(["bash", "-c", script, "test", recipe, version],
                                        capture_output=True, text=True)
                if version in ("6.11.0", "6.12.1"):
                    self.assertEqual(result.returncode, 0, result.stderr)
                    deps = result.stdout.splitlines()
                    self.assertIn(f"qt6-base>={version.rsplit('.', 1)[0]}", deps)
                    self.assertIn("qt6-declarative>=6.13", deps)
                    self.assertIn("qt6-svg", deps)
                else:
                    self.assertNotEqual(result.returncode, 0)

    def test_matching_builds(self):
        for minor in (11, 12, 13):
            verify(metadata(minor, minor), buildinfo(minor), dict.fromkeys(PROGRAMS, elf(minor)))

    def test_build_mismatch(self):
        for pkg, build, dep in (
            (metadata(11, 11), buildinfo(), "qt6-base"),
            (metadata(), buildinfo(13), "qt6-base"),
            (metadata(12, 11), buildinfo(), "qt6-declarative"),
            (metadata(13), buildinfo(), "qt6-base"),
        ):
            with self.assertRaisesRegex(ValueError, dep):
                verify(pkg, build, dict.fromkeys(PROGRAMS, elf(11)))

    def test_elf_mismatch(self):
        for program in PROGRAMS:
            programs = dict.fromkeys(PROGRAMS, elf())
            programs[program] = elf(13)
            with self.assertRaisesRegex(ValueError, f"{program}: qt6-base.*6.12.*6.13"):
                verify(metadata(), buildinfo(), programs)
        for module in ("Quick", "Qml"):
            output = elf(module=module, version="6.100")
            with self.assertRaisesRegex(ValueError, "qt6-declarative.*6.100"):
                verify(metadata(), buildinfo(), {PROGRAMS[0]: output})

    def test_bad_metadata(self):
        for constraint in ("", "=6.12", ">=6.12.1", ">=6.x", ">=7.0", ">=6.10"):
            with self.assertRaisesRegex(ValueError, "PKGINFO"):
                verify(metadata().replace(">=6.12", constraint), buildinfo(), {})
        for pkg, build in (("", buildinfo()), (metadata(), ""), (metadata(), buildinfo("x"))):
            with self.assertRaises(ValueError):
                verify(pkg, build, {})

    def test_missing_program_or_failed_readelf(self):
        failure = subprocess.CalledProcessError(1, "inspection")
        with tempfile.TemporaryDirectory() as directory:
            assets = Path(directory)
            (assets / "test.pkg.tar.zst").touch()
            for last in ([failure], [b"binary", failure]):
                results = [metadata().encode(), buildinfo().encode(), b"binary", elf(), *last]
                with patch("subprocess.check_output", side_effect=results):
                    with self.assertRaises(subprocess.CalledProcessError):
                        check(assets)
        with self.assertRaisesRegex(ValueError, PROGRAMS[0]):
            verify(metadata(), buildinfo(), {PROGRAMS[0]: "No version information found"})


if __name__ == "__main__":
    unittest.main()
