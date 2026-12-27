import hashlib
import json
import pathlib
import sys
import tempfile
import unittest
import zipfile

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent.parent))
import make_repo  # noqa: E402


class MakeRepo(unittest.TestCase):
    def setUp(self):
        self.dir = pathlib.Path(tempfile.mkdtemp())
        self.index = json.loads((make_repo.ROOT / "repo/plugins.json").read_text())

    def build(self, name, library):
        folder = self.dir / name
        folder.mkdir()
        (folder / library).write_bytes(name.encode())
        return folder

    def make(self, builds):
        return make_repo.make(self.index, builds, self.dir / "out", "https://x/y",
                              "abc", "2026-01-01")

    def test_hashes_sizes_and_contents_match_the_zips(self):
        repo = self.make({"linux-x86_64": self.build("l", "Fallout4.so"),
                          "windows-x86_64": self.build("w", "Fallout4.dll")})
        files = repo["plugins"][0]["versions"][0]["files"]
        self.assertEqual([f["platform"] for f in files],
                         ["linux-x86_64", "windows-x86_64"])
        for f in files:
            zipped = self.dir / "out" / f["url"].rsplit("/", 1)[1]
            data = zipped.read_bytes()
            self.assertEqual(f["sha256"], hashlib.sha256(data).hexdigest())
            self.assertEqual(f["size"], len(data))
            with zipfile.ZipFile(zipped) as archive:
                names = archive.namelist()
            self.assertIn("Fallout4/wine.json", names)
            self.assertFalse([n for n in names if n.startswith("/") or ".." in n])

    def test_a_platform_that_did_not_build_is_not_offered(self):
        repo = self.make({"linux-x86_64": self.build("l", "Fallout4.so"),
                          "windows-x86_64": self.build("w", "other.dll")})
        files = repo["plugins"][0]["versions"][0]["files"]
        self.assertEqual([f["platform"] for f in files], ["linux-x86_64"])

    def test_nothing_built_is_an_error(self):
        with self.assertRaises(SystemExit):
            self.make({"linux-x86_64": self.build("l", "other.so")})


if __name__ == "__main__":
    unittest.main()
