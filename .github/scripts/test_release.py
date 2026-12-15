"""Exercise release selection and GitHub CLI calls without contacting GitHub."""
import hashlib
import json
import os
from pathlib import Path
import tempfile
import unittest
import zipfile
from unittest.mock import patch

import release


BASE = release.version()
SHA = "abcdef0123456789" * 2 + "12345678"
MAIN = "refs/heads/main"


class ReleaseTests(unittest.TestCase):
    def setUp(self):
        Path(".tmp").mkdir(exist_ok=True)
        work = Path(self.enterContext(tempfile.TemporaryDirectory(dir=".tmp")))
        work = work / "assets"
        work.mkdir()
        self.files = release.filenames(BASE)
        self.enterContext(patch.object(release, "ASSETS", work))
        self.write_packages()
        self.enterContext(patch.dict(os.environ, GITHUB_REF=MAIN, GITHUB_SHA=SHA,
                                     GITHUB_REPOSITORY="owner/instrument",
                                     GITHUB_SERVER_URL="https://github.com",
                                     GITHUB_STEP_SUMMARY=str(work / "summary")))
        self.tags = {}
        self.enterContext(patch.object(release, "tag_commit", side_effect=self.tags.get))
        self.gh = self.enterContext(patch.object(release, "gh"))
        self.gh.side_effect = [SHA, "https://github.com/owner/instrument/releases"]
        self.view = self.enterContext(patch.object(release.subprocess, "run"))

    def write_packages(self, invalid=None, content=None):
        sums = []
        for name in self.files:
            path = release.ASSETS / name
            with zipfile.ZipFile(path, "w") as package:
                package.writestr("Licenses/CLAP.txt", b"dependency license")
                if name != invalid:
                    package.write("LICENSE")
                elif content is not None:
                    package.writestr("LICENSE", content)
            payload = path.read_bytes()
            sums.append(f"{hashlib.sha256(payload).hexdigest()}  {name}\n")
        (release.ASSETS / release.CHECKSUMS).write_text("".join(sums), encoding="ascii")

    def test_first_push(self):
        release.publish(BASE)
        args = self.gh.call_args.args
        self.assertEqual(args[:3], ("release", "create", BASE))
        self.assertEqual(args[args.index("--target") + 1], SHA)
        self.assertIn("--latest", args)
        self.assertEqual([Path(arg).name for arg in args[-3:]], self.files + [release.CHECKSUMS])
        body = Path(args[args.index("--notes-file") + 1]).read_text(encoding="utf-8")
        for name in self.files + [release.CHECKSUMS]:
            self.assertIn(f"/releases/download/{BASE}/{name}", body)
        for lang in ("en", "ru"):
            self.assertIn(f"/blob/{SHA}/docs/{lang}/physics.md", body)

    def test_release_links_and_media(self):
        tag = f"{BASE}-build.{SHA[:12]}"
        url = "https://github.com/owner/instrument"
        body = release.notes(BASE, tag, SHA, url)
        for name in self.files + [release.CHECKSUMS]:
            self.assertIn(f"{url}/releases/download/{tag}/{name}", body)
        player = Path("docs/listen.html").read_text(encoding="utf-8")
        for path in ["README.md", "README.ru.md"]:
            readme = Path(path).read_text(encoding="utf-8")
            self.assertIn(f"{url}/blob/{SHA}/{path}", body)
            for name in self.files + [release.CHECKSUMS]:
                self.assertIn(f"/releases/latest/download/{name}", readme)
            for name in ["concert", "velvet", "gallery"]:
                mp3 = f"docs/media/{name}.mp3"
                self.assertIn(f"{url}/raw/{SHA}/{mp3}", body)
                self.assertIn(f"media/{name}.mp3", player)
                self.assertIn(mp3, readme)
                self.assertTrue(Path(mp3).is_file())
                self.assertTrue(Path(mp3).with_suffix(".svg").is_file())

    def test_mac_versions_must_match_the_release(self):
        info = {"CFBundleVersion": "12.1.0", "CFBundleShortVersionString": "12.1.0",
                "AudioComponents": [{"version": 0x0C0100}]}
        release.check_bundle_version("component", info, "v12.1.0")
        for key in ("CFBundleVersion", "CFBundleShortVersionString"):
            with self.assertRaisesRegex(ValueError, key):
                release.check_bundle_version("app", {**info, key: "12.0.0"}, "v12.1.0")
        info["AudioComponents"][0]["version"] = 0x0C0000
        with self.assertRaisesRegex(ValueError, "Audio Unit"):
            release.check_bundle_version("component", info, "v12.1.0")

    def test_another_commit_keeps_version_tag(self):
        self.tags[BASE] = "1" * 40
        release.publish(BASE)
        self.assertEqual(self.gh.call_args.args[2], f"{BASE}-build.{SHA[:12]}")

    def test_repeated_push(self):
        self.tags[BASE] = SHA
        self.view.return_value.returncode = 0
        self.view.return_value.stdout = json.dumps({
            "url": "existing", "isDraft": False,
            "assets": [{"name": name} for name in self.files + [release.CHECKSUMS]],
        })
        release.publish(BASE)
        self.assertEqual(self.gh.call_count, 1)
        self.view.assert_called_once()

    def test_tag_on_earlier_commit_does_not_replace_latest(self):
        self.tags[BASE] = SHA
        os.environ["GITHUB_REF"] = f"refs/tags/{BASE}"
        self.view.return_value.returncode = 1
        self.view.return_value.stderr = "release not found"
        self.gh.side_effect = ["2" * 40, "tagged"]
        release.publish(BASE)
        self.assertIn("--latest=false", self.gh.call_args.args)

    def test_stale_main(self):
        self.gh.side_effect = ["2" * 40]
        release.publish(BASE)
        self.assertEqual(self.gh.call_count, 1)

    def test_reject_other_refs_or_tag_collision(self):
        for ref in ("refs/heads/feature", "refs/tags/v0.0.0", f"refs/tags/{BASE}"):
            with self.assertRaises(ValueError):
                release.select_tag(BASE, ref, SHA)
        self.tags[BASE] = self.tags[f"{BASE}-build.{SHA[:12]}"] = "2" * 40
        with self.assertRaises(ValueError):
            release.publish(BASE)
        self.gh.assert_not_called()

    def test_broken_archive_stops_before_publish(self):
        (release.ASSETS / self.files[0]).write_bytes(b"corrupt")
        with self.assertRaisesRegex(ValueError, "SHA256"):
            release.publish(BASE)
        self.gh.assert_not_called()

    def test_project_license_required_even_with_valid_checksums(self):
        for name in self.files:
            for content in (None, b"wrong license"):
                with self.subTest(archive=name, content=content):
                    self.write_packages(invalid=name, content=content)
                    with self.assertRaisesRegex(ValueError, name + ".*LICENSE"):
                        release.publish(BASE)
        self.gh.assert_not_called()
