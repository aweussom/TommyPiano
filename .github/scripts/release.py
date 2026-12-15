"""Stage the two archive outputs and publish only verified builds."""
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import shutil
import subprocess
import sys
import zipfile


ASSETS = Path("release/assets")
CHECKSUMS = "SHA256SUMS.txt"


def version():
    cmake = Path("CMakeLists.txt").read_text(encoding="utf-8")
    match = re.search(r"project\(ResonantGrand\s+VERSION\s+(\d+\.\d+\.\d+)\b", cmake)
    if not match:
        raise ValueError("Expected project version X.Y.Z in CMakeLists.txt")
    value = match[1]
    header = Path("plugins/common/engine.hpp").read_text(encoding="utf-8")
    if f'version[]="{value}"' not in header:
        raise ValueError("CMake and plug-in versions differ")
    resources = Path("app/studio/studio.rc").read_text(encoding="utf-8").splitlines()
    for field in ("FILEVERSION", "PRODUCTVERSION"):
        if f"{field} {value.replace('.', ',')},0" not in resources:
            raise ValueError(f"{field} does not match CMake")
    return "v" + value


def filenames(base):
    series = base.split(".")[0]
    return [f"Resonant-Grand-{series}-{platform}.zip" for platform in ("Windows", "macOS")]


def verify_files(folder, base):
    names = filenames(base)
    rows = []
    for name in names:
        with (folder / name).open("rb") as file:
            rows.append(f"{hashlib.file_digest(file, 'sha256').hexdigest()}  {name}")
    if (folder / CHECKSUMS).read_text(encoding="ascii").splitlines() != rows:
        raise ValueError("SHA256SUMS.txt does not match the two release ZIPs")
    license_text = Path("LICENSE").read_bytes()
    for name in names:
        with zipfile.ZipFile(folder / name) as package:
            if package.namelist().count("LICENSE") != 1 or package.read("LICENSE") != license_text:
                raise ValueError(f"{name}: missing, duplicate or incorrect project LICENSE")
    return [*names, CHECKSUMS]


def check_bundle_version(suffix, info, base):
    for key in ("CFBundleVersion", "CFBundleShortVersionString"):
        if info[key] != base[1:]:
            raise ValueError(f"{suffix} {key} differs from {base}")
    if suffix == "component":
        major, minor, patch = map(int, base[1:].split("."))
        if info["AudioComponents"][0]["version"] != (major << 16 | minor << 8 | patch):
            raise ValueError(f"Audio Unit version differs from {base}")


def stage(base):
    folder = Path("release") / base.split(".")[0]
    files = verify_files(folder, base)
    with zipfile.ZipFile(folder / files[1]) as mac:
        for suffix in ("app", "component", "clap", "vst3"):
            info = plistlib.loads(mac.read(f"Resonant Grand.{suffix}/Contents/Info.plist"))
            check_bundle_version(suffix, info, base)
    ASSETS.mkdir(exist_ok=True)
    for name in files:
        shutil.copyfile(folder / name, ASSETS / name)
    if set(p.name for p in ASSETS.iterdir()) != set(files):
        raise ValueError(f"Unexpected files in {ASSETS}")


def tag_commit(tag):
    result = subprocess.run(
        ["git", "rev-parse", "--verify", "--quiet", f"refs/tags/{tag}^{{commit}}"],
        capture_output=True, text=True,
    )
    if result.returncode == 1:
        return None
    result.check_returncode()
    return result.stdout.strip()


def select_tag(base, ref, sha):
    if ref == "refs/heads/main":
        if tag_commit(base) in (None, sha):
            return base
        return f"{base}-build.{sha[:12]}"
    if ref == f"refs/tags/{base}" and tag_commit(base) == sha:
        return base
    raise ValueError(f"Expected main or the matching version tag {base}")


def notes(base, tag, sha, url):
    template = Path(".github/release.md").read_text(encoding="utf-8")
    return template.format(version=base, series=base.split(".")[0], tag=tag,
                           repo=url, sha=sha, short=sha[:12])


def gh(*args):
    return subprocess.check_output(["gh", *args], text=True, encoding="utf-8").strip()


def publish(base):
    ref = os.environ["GITHUB_REF"]
    sha = os.environ["GITHUB_SHA"]
    repo = os.environ["GITHUB_REPOSITORY"]
    url = f"{os.environ['GITHUB_SERVER_URL']}/{repo}"
    files = verify_files(ASSETS, base)
    tag = select_tag(base, ref, sha)
    target = tag_commit(tag)
    if target and target != sha:
        raise ValueError(f"Refusing to reuse {tag} from another commit")

    current = gh("api", f"repos/{repo}/commits/main", "--jq", ".sha") == sha
    if ref == "refs/heads/main" and not current:
        print("A newer commit is on main. Keeping only the workflow artifact.")
        return

    if target:
        # A pushed tag can exist before its release. Never move a tag or replace assets.
        existing = subprocess.run(
            ["gh", "release", "view", tag, "--repo", repo, "--json", "url,isDraft,assets"],
            capture_output=True, text=True, encoding="utf-8",
        )
        if existing.returncode == 0:
            release = json.loads(existing.stdout)
            assets = {item["name"] for item in release["assets"]}
            if release["isDraft"] or not set(files).issubset(assets):
                raise ValueError(f"Review the incomplete release for {tag} before rerunning")
            print("Already published", release["url"])
            return
        if "release not found" not in existing.stderr.lower():
            existing.check_returncode()

    title = f"Resonant Grand {base}"
    if tag != base:
        title += f" · {sha[:12]}"
    body = ASSETS.parent / "release.md"
    body.write_text(notes(base, tag, sha, url), encoding="utf-8")
    link = gh("release", "create", tag, "--repo", repo, "--title", title,
              "--notes-file", str(body), "--target", sha,
              "--latest" if current else "--latest=false",
              *(str(ASSETS / name) for name in files))
    print(link)
    with open(os.environ["GITHUB_STEP_SUMMARY"], "a", encoding="utf-8") as summary:
        print(f"[{title}]({link})", file=summary)


if __name__ == "__main__":
    base = version()
    if sys.argv[1:] == ["check"]:
        ref = os.environ.get("GITHUB_REF", "")
        if ref.startswith("refs/tags/") and ref != f"refs/tags/{base}":
            raise ValueError(f"Expected tag {base} for this source tree")
        print(f"Resonant Grand {base}")
    elif sys.argv[1:] == ["stage"]:
        stage(base)
    elif sys.argv[1:] == ["publish"]:
        publish(base)
    else:
        raise SystemExit("Usage: release.py check | stage | publish")
