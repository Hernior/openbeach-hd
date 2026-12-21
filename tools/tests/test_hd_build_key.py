"""Regression tests for HD Windows build-cache invalidation."""
import importlib.util
import unittest
from pathlib import Path

SCRIPT = Path(__file__).resolve().parents[1] / "ci" / "hd_build_key.py"
SPEC = importlib.util.spec_from_file_location("hd_build_key", SCRIPT)
key = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(key)


def entry(path, revision):
    return f"100644 blob {revision}\t{path}\0".encode()


class BuildKeyTest(unittest.TestCase):
    def test_runtime_test_and_docs_edits_reuse_build(self):
        for path in ("tests/l0_window_linear_filter.txt", "tests/l0_mod_hd_sprites.golden", "docs/build/ci.md"):
            with self.subTest(path=path):
                self.assertEqual(key.fingerprint(entry(path, "a"), b"runner"),
                                 key.fingerprint(entry(path, "b"), b"runner"))

    def test_compiled_inputs_invalidate_build(self):
        for path in ("src/platform/sdl_present.cpp", "tests/unit/test.cpp", "version.txt", "CMakeLists.txt",
                     "cmake/lua.cmake", "tools/ci/windows_release.ps1", "assets/logo/openbeach.ico",
                     ".github/workflows/hd-alpha.yml"):
            with self.subTest(path=path):
                self.assertNotEqual(key.fingerprint(entry(path, "a"), b"runner"),
                                    key.fingerprint(entry(path, "b"), b"runner"))

    def test_added_removed_and_renamed_files_invalidate_build(self):
        a = entry("tests/l0_a.txt", "a")
        self.assertNotEqual(key.fingerprint(a, b"runner"), key.fingerprint(b"", b"runner"))
        self.assertNotEqual(key.fingerprint(a, b"runner"),
                            key.fingerprint(entry("tests/l0_b.txt", "a"), b"runner"))

    def test_runner_change_invalidates_build(self):
        tree = entry("src/a.cpp", "a")
        self.assertNotEqual(key.fingerprint(tree, b"runner1"), key.fingerprint(tree, b"runner2"))


if __name__ == "__main__":
    unittest.main()
