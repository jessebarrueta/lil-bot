#!/usr/bin/env python3
"""Package compiled bundles without flattening directories or executable modes."""
from __future__ import annotations

import argparse
import hashlib
import json
import os
from pathlib import Path
import platform
import re
import shutil
import stat
import subprocess
import tempfile
import zipfile


def source_provenance(project: Path) -> dict:
    """Record the checked-out revision and changes to this product's source."""
    github_sha = os.environ.get("GITHUB_SHA", "").strip()
    if github_sha and not re.fullmatch(r"(?:[0-9a-fA-F]{40}|[0-9a-fA-F]{64})", github_sha):
        raise RuntimeError("GITHUB_SHA is not a full Git commit hash")
    commit = github_sha or None
    origin = "github-actions" if github_sha else "unavailable"
    dirty = None
    try:
        revision = subprocess.check_output(
            ["git", "rev-parse", "HEAD"], cwd=project, stderr=subprocess.DEVNULL,
            text=True).strip()
        repo = Path(subprocess.check_output(
            ["git", "rev-parse", "--show-toplevel"], cwd=project,
            stderr=subprocess.DEVNULL, text=True).strip())
        if not commit:
            commit, origin = revision, "git"
        changes = subprocess.check_output(
            ["git", "status", "--porcelain", "--untracked-files=all", "--",
             project.relative_to(repo).as_posix(), ".github/workflows/amp-native.yml", ".gitattributes",
             "dist/amps/playground", "dist/vendor/mediapipe",
             "vendor-cache/mediapipe", "scripts/prepare-amp-runtime.mjs",
             ":(glob)scripts/amp-*.test.mjs", "scripts/amp-preset-interop.mjs"],
            cwd=repo, stderr=subprocess.DEVNULL)
        dirty = bool(changes.strip())
    except (OSError, subprocess.CalledProcessError, ValueError):
        pass
    return {"sourceCommit": commit, "sourceCommitOrigin": origin, "sourceDirty": dirty}


def binary_hashes(staging: Path) -> list[dict]:
    hashes = []
    for path in sorted(staging.rglob("*")):
        if path.is_symlink() or not path.is_file():
            continue
        relative = path.relative_to(staging)
        if (path.suffix.lower() not in (".so", ".dll", ".vst3")
                and not ("Contents" in relative.parts and "MacOS" in relative.parts)):
            continue
        digest = hashlib.sha256()
        with path.open("rb") as source:
            for block in iter(lambda: source.read(1024 * 1024), b""):
                digest.update(block)
        hashes.append({"path": relative.as_posix(), "bytes": path.stat().st_size,
                       "sha256": digest.hexdigest()})
    return hashes


def zip_tree(source: Path, destination: Path) -> None:
    with zipfile.ZipFile(destination, "w", zipfile.ZIP_DEFLATED) as archive:
        for path in sorted(source.rglob("*")):
            relative = path.relative_to(source.parent).as_posix()
            info = zipfile.ZipInfo(relative) if path.is_symlink() else zipfile.ZipInfo.from_file(path, relative)
            info.create_system = 3
            info.external_attr = path.lstat().st_mode << 16
            if path.is_symlink():
                info.external_attr = (stat.S_IFLNK | 0o777) << 16
                archive.writestr(info, os.readlink(path))
            elif path.is_file():
                info.compress_type = zipfile.ZIP_DEFLATED
                archive.writestr(info, path.read_bytes())
            elif path.is_dir():
                archive.writestr(info, b"")


def main() -> None:
    parser = argparse.ArgumentParser()
    parser.add_argument("build_dir", type=Path)
    parser.add_argument("--output-dir", type=Path, default=Path("packages"))
    parser.add_argument("--platform", choices=("macOS", "Windows", "Linux"))
    parser.add_argument("--juce-source", type=Path)
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[1]
    version_match = re.search(r"project\(\s*AmpPlayground\s+VERSION\s+(\d+\.\d+\.\d+)",
                              (project / "CMakeLists.txt").read_text())
    if not version_match:
        raise RuntimeError("Cannot identify the version in CMakeLists.txt")
    version = version_match.group(1)
    dependency_text = (project / "cmake/JuceDependency.cmake").read_text()
    juce_commit_match = re.search(r'set\(AMP_JUCE_COMMIT\s+"([0-9a-f]{40})"\)', dependency_text)
    if not juce_commit_match:
        raise RuntimeError("Cannot identify the pinned JUCE commit")
    system = args.platform or {"Darwin": "macOS"}.get(platform.system(), platform.system())
    formats = ("vst3", "component") if system == "macOS" else ("vst3",)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    package_name = f"Amp_Playground_{version}_{system}"
    output = args.output_dir.resolve() / f"{package_name}.zip"
    with tempfile.TemporaryDirectory(prefix="amp-package-") as temporary:
        staging = Path(temporary) / package_name
        staging.mkdir()
        for product in ("Amp Playground Live", "Amp Playground Studio"):
            for extension in formats:
                matches = [p for p in args.build_dir.rglob(f"{product}.{extension}") if p.is_dir()]
                if len(matches) != 1:
                    raise RuntimeError(f"Expected one {product}.{extension}; found {matches}")
                group = "Audio_Units" if extension == "component" else "VST3"
                shutil.copytree(matches[0], staging / group / matches[0].name, symlinks=True)
        for name in ("README.md", "THIRD_PARTY_NOTICES.md", "LICENSE_ALPHA.md"):
            if (project / name).exists():
                shutil.copy2(project / name, staging / name)
        if (project / "docs").is_dir():
            shutil.copytree(project / "docs", staging / "docs")
        if system == "macOS":
            shutil.copy2(project / "scripts/install-macos.sh", staging / "install-macos.sh")
        juce = args.juce_source or args.build_dir / "_deps/juce-src"
        if not (juce / "LICENSE.md").exists():
            raise RuntimeError("Pass --juce-source with the exact JUCE checkout used for this build")
        licenses = staging / "Licenses"
        licenses.mkdir()
        shutil.copy2(juce / "LICENSE.md", licenses / "JUCE-LICENSE.md")
        sdk = juce / "modules/juce_audio_processors_headless/format_types/VST3_SDK"
        for name in ("LICENSE.txt", "LICENSE", "README.md"):
            if (sdk / name).is_file():
                shutil.copy2(sdk / name, licenses / f"VST3-{name}")
        vendor = project.parents[1] / "dist/vendor/mediapipe"
        for source, destination in (("LICENSE", "MediaPipe-LICENSE.txt"),
                                    ("NOTICE.md", "MediaPipe-NOTICE.md"),
                                    ("manifest.json", "MediaPipe-manifest.json")):
            shutil.copy2(vendor / source, licenses / destination)
        vision_manifest = json.loads((vendor / "manifest.json").read_text())
        if (vision_manifest.get("package") != "@mediapipe/tasks-vision"
                or vision_manifest.get("version") != "1.2.3"):
            raise RuntimeError("Unexpected camera companion runtime version")
        camera_assets = {}
        for name in ("vision_bundle.mjs", "wasm/vision_wasm_internal.js",
                     "wasm/vision_wasm_internal.wasm", "hand_landmarker.task"):
            data = (vendor / name).read_bytes()
            actual = {"bytes": len(data), "sha256": hashlib.sha256(data).hexdigest()}
            if actual != vision_manifest["assets"][name]:
                raise RuntimeError(f"Camera asset changed from its reviewed manifest: {name}")
            camera_assets[name] = actual
        classifier = project.parents[1] / "dist/amps/playground/camera.js"
        camera = {"transport": "loopback-http", "visionPackage": "@mediapipe/tasks-vision",
                  "visionVersion": "1.2.3", "runtimeAssets": camera_assets,
                  "classifierSha256": hashlib.sha256(classifier.read_bytes()).hexdigest()}
        modules = binary_hashes(staging)
        expected_modules = 4 if system == "macOS" else 2
        if len(modules) != expected_modules:
            raise RuntimeError(f"Expected {expected_modules} executable modules; found {len(modules)}")
        manifest = {"schemaVersion": 1, "product": "Amp Playground", "version": version,
                    "platform": system, **source_provenance(project),
                    "juceCommit": juce_commit_match.group(1), "cameraCompanion": camera,
                    "binaries": modules}
        (staging / "BuildManifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
        zip_tree(staging, output)
    print(output)


if __name__ == "__main__":
    main()
