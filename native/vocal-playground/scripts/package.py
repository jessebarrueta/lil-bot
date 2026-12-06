#!/usr/bin/env python3
"""Package development bundles without implying signing/notarization."""
import argparse
import hashlib
import json
import os
import platform
import shutil
import stat
import subprocess
import tempfile
import zipfile
from pathlib import Path


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('build', type=Path)
    parser.add_argument('--output', type=Path, default=Path('packages'))
    args = parser.parse_args()
    source = Path(__file__).resolve().parents[1]
    system = {'Darwin': 'macOS'}.get(platform.system(), platform.system())
    signed = system == 'macOS' and os.environ.get('VOCAL_SIGNED') == 'true'
    label = 'signed' if signed else 'development'
    root_name = f'Vocal_Playground_0.2.0-alpha.1_{system}_{label}'
    artifacts = args.build.resolve() / 'VocalPlaygroundStudio_artefacts' / 'Release'
    formats = ['VST3', 'AU'] if system == 'macOS' else ['VST3']
    bundles = []
    for fmt in formats:
        suffix = 'component' if fmt == 'AU' else 'vst3'
        bundle = artifacts / fmt / f'Vocal Playground Studio.{suffix}'
        if not bundle.is_dir():
            raise SystemExit(f'Missing {bundle}')
        if system == 'macOS':
            subprocess.run(['codesign', '--verify', '--deep', '--strict', '--all-architectures', str(bundle)], check=True)
        bundles.append((fmt, bundle))
    juce = args.build.resolve() / '_deps' / 'juce-src'
    if not (juce / 'LICENSE.md').is_file():
        raise SystemExit('Pinned JUCE license is missing from build dependency directory')
    commit = subprocess.check_output(['git', '-C', str(source), 'rev-parse', 'HEAD'], text=True).strip()
    dirty = bool(subprocess.check_output(['git', '-C', str(source), 'status', '--porcelain', '--', '.', '../amp-playground/core', '../../.github/workflows/vocal-native.yml'], text=True).strip())
    args.output.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory() as temporary:
        root = Path(temporary) / root_name
        root.mkdir()
        for fmt, bundle in bundles:
            if signed:
                subprocess.run(['ditto', str(bundle), str(root / fmt / bundle.name)], check=True)
            else:
                shutil.copytree(bundle, root / fmt / bundle.name, symlinks=True)
        for name in ['README.md', 'LICENSE_ALPHA.md', 'THIRD_PARTY_NOTICES.md']:
            shutil.copy2(source / name, root / name)
        licenses = root / 'Licenses'
        licenses.mkdir()
        shutil.copy2(juce / 'LICENSE.md', licenses / 'JUCE-LICENSE.md')
        for sdk in juce.glob('modules/**/VST3_SDK'):
            for license_file in sdk.glob('LICENSE*'):
                if license_file.is_file():
                    shutil.copy2(license_file, licenses / ('VST3-' + license_file.name))
        manifest = {
            'product': 'Vocal Playground Studio', 'version': '0.2.0-alpha.1',
            'platform': system, 'sourceCommit': commit, 'sourceDirty': dirty,
            'distribution': 'Developer ID signed and notarized' if signed else 'development',
            'juceCommit': '654bdbc7a9db0dae90849b44abe91f339e9f0768',
            'files': {str(path.relative_to(root)): hashlib.sha256(path.read_bytes()).hexdigest()
                      for path in root.rglob('*') if path.is_file() and not path.is_symlink()},
        }
        (root / 'BuildManifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
        destination = args.output / f'{root_name}.zip'
        if signed:
            subprocess.run(['ditto', '-c', '-k', '--sequesterRsrc', '--keepParent', str(root), str(destination)], check=True)
            verify = Path(temporary) / 'verify'
            subprocess.run(['ditto', '-x', '-k', str(destination), str(verify)], check=True)
            for fmt, bundle in bundles:
                path = str(verify / root_name / fmt / bundle.name)
                subprocess.run(['codesign', '--verify', '--strict', '--all-architectures', path], check=True)
                subprocess.run(['xcrun', 'stapler', 'validate', path], check=True)
            print(destination, hashlib.sha256(destination.read_bytes()).hexdigest())
            return
        with zipfile.ZipFile(destination, 'w', zipfile.ZIP_DEFLATED) as archive:
            for path in sorted(root.rglob('*')):
                relative = str(path.relative_to(root.parent))
                if path.is_symlink():
                    info = zipfile.ZipInfo(relative)
                    info.create_system = 3
                    info.external_attr = (stat.S_IFLNK | 0o777) << 16
                    archive.writestr(info, os.readlink(path))
                elif path.is_file():
                    archive.write(path, relative)
        print(destination)


if __name__ == '__main__':
    main()
