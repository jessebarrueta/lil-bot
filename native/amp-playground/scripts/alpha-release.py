#!/usr/bin/env python3
"""Prepare verified alpha downloads; publish only from the explicit CI gate."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import zipfile


VERSION = "0.1.0"
ALPHA = "0.1.0-alpha.8"
TAG = f"amp-playground-v{ALPHA}"
TITLE = f"Amp Playground {ALPHA} — pre-release"
PLATFORMS = ("macOS", "Windows", "Linux")
PROJECT = Path(__file__).resolve().parents[1]


def sha256(path: Path) -> str:
    with path.open("rb") as stream:
        return stream_sha256(stream)


def stream_sha256(stream) -> str:
    digest = hashlib.sha256()
    for block in iter(lambda: stream.read(1024 * 1024), b""):
        digest.update(block)
    return digest.hexdigest()


def verify_macos_distribution(manifest: dict) -> None:
    """Future public downloads must pass the real Mac signing/package gates."""
    distribution = manifest.get("macOSDistribution", {})
    if not isinstance(distribution, dict):
        raise RuntimeError("macOS distribution evidence must be an object")
    if distribution.get("signature") != "developer-id":
        raise RuntimeError("Public macOS downloads require Developer ID Application signing")
    for key in ("notarizationVerified", "stapled", "archiveRoundTripVerified"):
        if distribution.get(key) is not True:
            raise RuntimeError(f"Public macOS downloads require verified {key}")
    submission = distribution.get("notarizationSubmissionId")
    if not isinstance(submission, str) or not re.fullmatch(
            r"[0-9a-fA-F]{8}(?:-[0-9a-fA-F]{4}){3}-[0-9a-fA-F]{12}", submission):
        raise RuntimeError("Public macOS downloads require an accepted notarization submission ID")


def verify_package(path: Path, platform: str, commit: str) -> None:
    root = f"Amp_Playground_{VERSION}_{platform}/"
    with zipfile.ZipFile(path) as archive:
        for notice in ("README.md", "LICENSE_ALPHA.md", "THIRD_PARTY_NOTICES.md",
                       "docs/ALPHA_RELEASE_NOTES.md", "docs/PRESET_FILES.md"):
            packaged = archive.read(root + notice).decode("utf-8").replace("\r\n", "\n")
            if packaged != (PROJECT / notice).read_text(encoding="utf-8"):
                raise RuntimeError(f"{path.name}: missing or different release notice: {notice}")
        if not archive.read(root + "Licenses/JUCE-LICENSE.md").strip():
            raise RuntimeError(f"{path.name}: empty upstream JUCE licence")
        vendor = PROJECT.parents[1] / "dist/vendor/mediapipe"
        for source, packaged in (("LICENSE", "MediaPipe-LICENSE.txt"),
                                 ("NOTICE.md", "MediaPipe-NOTICE.md"),
                                 ("manifest.json", "MediaPipe-manifest.json")):
            actual = archive.read(root + "Licenses/" + packaged).decode("utf-8").replace("\r\n", "\n")
            if actual != (vendor / source).read_text(encoding="utf-8"):
                raise RuntimeError(f"{path.name}: missing or different MediaPipe notice: {packaged}")
        manifest = json.loads(archive.read(root + "BuildManifest.json"))
        if platform == "macOS":
            verify_macos_distribution(manifest)
        expected = {"version": VERSION, "platform": platform,
                    "sourceCommit": commit, "sourceCommitOrigin": "github-actions",
                    "sourceDirty": False}
        for key, value in expected.items():
            if manifest.get(key) != value or (key == "sourceDirty" and manifest[key] is not False):
                raise RuntimeError(f"{path.name}: unexpected {key}: {manifest.get(key)!r}")
        pin = re.search(r'set\(AMP_JUCE_COMMIT\s+"([0-9a-f]{40})"\)',
                        (PROJECT / "cmake/JuceDependency.cmake").read_text()).group(1)
        if manifest.get("juceCommit") != pin:
            raise RuntimeError(f"{path.name}: unexpected JUCE source revision")
        if manifest.get("cameraCompanion", {}).get("visionVersion") != "1.2.3":
            raise RuntimeError(f"{path.name}: missing the reviewed offline camera companion")
        binaries = manifest.get("binaries", [])
        if len(binaries) != (4 if platform == "macOS" else 2):
            raise RuntimeError(f"{path.name}: missing plug-in modules")
        for entry in binaries:
            name = root + entry["path"]
            info = archive.getinfo(name)
            with archive.open(name) as stream:
                digest = stream_sha256(stream)
            if info.file_size != entry["bytes"] or digest != entry["sha256"]:
                raise RuntimeError(f"{path.name}: binary hash/size mismatch: {entry['path']}")


def asset_paths(output: Path) -> list[Path]:
    return [output / f"Amp_Playground_{ALPHA}_{platform}.zip" for platform in PLATFORMS]


def checksums(assets: list[Path]) -> str:
    return "".join(f"{sha256(path)}  {path.name}\n" for path in assets)


def prepare(artifact_dir: Path, output: Path, commit: str) -> None:
    output.mkdir(parents=True, exist_ok=True)
    for platform, destination in zip(PLATFORMS, asset_paths(output)):
        source = artifact_dir / platform / f"Amp_Playground_{VERSION}_{platform}.zip"
        verify_package(source, platform, commit)
        shutil.copyfile(source, destination)
    (output / "SHA256SUMS.txt").write_text(checksums(asset_paths(output)))
    notes = (PROJECT / "docs/ALPHA_RELEASE_NOTES.md").read_text().rstrip()
    repo = os.environ["GITHUB_REPOSITORY"]
    run = os.environ["GITHUB_RUN_ID"]
    notes += (f"\n\nSource commit: `{commit}`\n\n"
              f"[Source at this revision](https://github.com/{repo}/tree/{commit}/native/amp-playground)"
              f" · [CI validation run](https://github.com/{repo}/actions/runs/{run})\n")
    (output / "ReleaseNotes.md").write_text(notes)
    print(f"Verified all three platforms at {commit}; prepared {ALPHA} downloads.")


def api(endpoint: str, allow_missing: bool = False):
    result = subprocess.run(["gh", "api", endpoint], capture_output=True, text=True)
    if result.returncode:
        if allow_missing and "(HTTP 404)" in result.stderr:
            return None
        raise RuntimeError(f"GitHub API request failed: {result.stderr.strip()}")
    return json.loads(result.stdout)


def tag_commit(repo: str):
    reference = api(f"repos/{repo}/git/ref/tags/{TAG}", allow_missing=True)
    if reference is None:
        return None
    obj = reference["object"]
    for _ in range(8):
        if obj["type"] == "commit":
            return obj["sha"]
        if obj["type"] != "tag":
            break
        obj = api(f"repos/{repo}/git/tags/{obj['sha']}")["object"]
    raise RuntimeError(f"Cannot resolve {TAG} to a commit; leaving it unchanged")


def publish(output: Path, commit: str) -> None:
    if (os.environ.get("GITHUB_ACTIONS") != "true"
            or os.environ.get("GITHUB_EVENT_NAME") != "push"
            or os.environ.get("GITHUB_REF") != "refs/heads/feat/amp-native-plugin"):
        raise RuntimeError("Publication requires the authorized push workflow context")
    event = json.loads(Path(os.environ["GITHUB_EVENT_PATH"]).read_text())
    if "[publish-alpha]" not in event.get("head_commit", {}).get("message", ""):
        raise RuntimeError("The triggering commit did not request [publish-alpha]")
    checked_out = subprocess.check_output(["git", "rev-parse", "HEAD"], text=True).strip()
    if checked_out != commit:
        raise RuntimeError("Checked-out source does not match the triggering revision")
    assets = asset_paths(output)
    for platform, path in zip(PLATFORMS, assets):
        verify_package(path, platform, commit)
    sums = output / "SHA256SUMS.txt"
    if sums.read_text() != checksums(assets):
        raise RuntimeError("Prepared download checksums changed before publication")
    notes = output / "ReleaseNotes.md"
    marker = f"Source commit: `{commit}`"
    if marker not in notes.read_text():
        raise RuntimeError("Release notes do not identify the exact source revision")
    repo = os.environ["GITHUB_REPOSITORY"]
    existing_commit = tag_commit(repo)
    if existing_commit is not None and existing_commit != commit:
        raise RuntimeError(f"{TAG} already points to {existing_commit}; refusing to replace it with {commit}")
    release = api(f"repos/{repo}/releases/tags/{TAG}", allow_missing=True)
    if release is not None:
        expected_assets = {path.name for path in assets} | {sums.name}
        actual_assets = {entry["name"] for entry in release.get("assets", [])}
        if (existing_commit != commit or release.get("name") != TITLE
                or not release.get("prerelease") or release.get("draft")
                or marker not in (release.get("body") or "")
                or actual_assets != expected_assets):
            raise RuntimeError(f"Existing {TAG} release is unrelated or incomplete; leaving it unchanged")
        print(f"This revision is already published; leaving its assets unchanged: {release['html_url']}")
        return
    subprocess.run(["gh", "release", "create", TAG,
                    *[str(path) for path in assets], str(sums),
                    "--repo", repo, "--prerelease", "--latest=false",
                    "--target", commit, "--title", TITLE,
                    "--notes-file", str(notes)], check=True)
    if tag_commit(repo) != commit:
        raise RuntimeError("Published tag did not resolve to the expected source revision")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("command", choices=("prepare", "publish"))
    parser.add_argument("--artifact-dir", type=Path, default=Path("release-downloads"))
    parser.add_argument("--output-dir", type=Path, default=Path("release-assets"))
    args = parser.parse_args()
    commit = os.environ.get("GITHUB_SHA", "")
    if not re.fullmatch(r"[0-9a-f]{40}", commit):
        raise RuntimeError("GITHUB_SHA must identify the full tested source commit")
    if args.command == "prepare":
        prepare(args.artifact_dir, args.output_dir, commit)
    else:
        publish(args.output_dir, commit)


if __name__ == "__main__":
    main()
