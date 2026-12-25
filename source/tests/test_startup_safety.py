"""Defensive startup regression tests; portable host binaries, never a DLL build."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

SOURCE = Path(__file__).resolve().parents[1]

@unittest.skipUnless(shutil.which("g++"), "g++ required")
class StartupSafety(unittest.TestCase):
    def test_refusal_precedes_patched_fallback_and_search_waits(self):
        with tempfile.TemporaryDirectory() as temp:
            binary = str(Path(temp) / "rva_safety")
            subprocess.run(["g++", "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-pthread",
                            "-I", str(SOURCE / "tests/windows_stub"), str(SOURCE / "tests/startup_rva_safety.cpp"),
                            "-o", binary], check=True)
            for args in ([], ["concurrent"]):
                with self.subTest(args=args):
                    subprocess.run([binary, *args], check=True, timeout=10)

    def test_hook_error_returns_thread_owned_snapshot(self):
        with tempfile.TemporaryDirectory() as temp:
            binary = str(Path(temp) / "hook_error")
            subprocess.run(["g++", "-std=c++20", "-O1", "-Wall", "-Wextra", "-Werror", "-pthread",
                            "-I", str(SOURCE / "tests/windows_stub"), str(SOURCE / "tests/startup_hook_error.cpp"),
                            "-o", binary], check=True)
            subprocess.run([binary], check=True, timeout=10)

    def test_branding_is_installed_after_accepted_self_check(self):
        feature = (SOURCE / "client/FeatureAdapter.cpp").read_text()
        startup = (SOURCE / "client/MyClientData.cpp").read_text()
        self.assertFalse(__import__("re").search(r"MYCLIENT_AUTO_TYPE_INSTANCE_HOOK\(\s*TitleVersionHook", feature), "title hook must not auto-install")
        load = startup[startup.index("bool MyClientStart::Load()") : startup.index("bool MyClientStart::Enable()")]
        self.assertIn("MyClientGame::InstallTitleVersionHook();", load)
        self.assertLess(load.index("if (!verdict.start)"), load.index("MyClientGame::InstallTitleVersionHook();"))

    def test_standalone_signals_on_failed_start(self):
        startup = (SOURCE / "client/Standalone.cpp").read_text()
        self.assertRegex(startup, r"catch \(\.\.\.\)\s*\{\s*SignalLoadComplete\(\)")
        self.assertIn("else SignalLoadComplete();", startup)

if __name__ == "__main__":
    unittest.main()
