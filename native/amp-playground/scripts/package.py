#!/usr/bin/env python3
"""Package compiled bundles without flattening directories or executable modes."""
from __future__ import annotations

import argparse
import os
from pathlib import Path
import platform
import shutil
import stat
import tempfile
import zipfile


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
    system = args.platform or {"Darwin": "macOS"}.get(platform.system(), platform.system())
    formats = ("vst3", "component") if system == "macOS" else ("vst3",)
    args.output_dir.mkdir(parents=True, exist_ok=True)
    package_name = f"Amp_Playground_0.1.0_{system}"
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
        for name in ("README.md", "THIRD_PARTY_NOTICES.md"):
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
        zip_tree(staging, output)
    print(output)


if __name__ == "__main__":
    main()
