#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
if [[ -d "$SCRIPT_DIR/Audio_Units" ]]; then
    DEFAULT_SOURCE_DIR="$SCRIPT_DIR"
else
    DEFAULT_SOURCE_DIR="$SCRIPT_DIR/../build-macos"
fi
SOURCE_DIR="${1:-$DEFAULT_SOURCE_DIR}"
if [[ "$(uname -s)" != Darwin ]]; then
    echo "This installer requires macOS." >&2
    exit 1
fi
if [[ ! -d "$SOURCE_DIR" ]]; then
    echo "Build or extract the macOS package first: $SOURCE_DIR does not exist." >&2
    exit 1
fi

# Only the current user's plug-in folders are touched. Existing copies are kept
# in dated backups; no sudo, global plug-in scan reset, or quarantine edits.
INSTALL_ROOT="$HOME/Library/Audio/Plug-Ins"
BACKUP_ROOT="$HOME/Library/Application Support/Enormous Brain/Amp Playground/Backups/$(date +%Y%m%d-%H%M%S)-$$"
bundle_sources=()
bundle_destinations=()
for product in 'Amp Playground Live' 'Amp Playground Studio'; do
    for format in component vst3; do
        if [[ "$format" == component ]]; then destination="$INSTALL_ROOT/Components"; else destination="$INSTALL_ROOT/VST3"; fi
        bundle="$(find "$SOURCE_DIR" -type d -name "$product.$format" -prune -print -quit)"
        if [[ -z "$bundle" ]]; then
            echo "Missing $product.$format under $SOURCE_DIR. Nothing was installed." >&2
            exit 1
        fi
        bundle_sources+=("$bundle")
        bundle_destinations+=("$destination/$product.$format")
    done
done

for index in "${!bundle_sources[@]}"; do
    destination="${bundle_destinations[$index]}"
    mkdir -p "$(dirname -- "$destination")"
    if [[ -e "$destination" ]]; then
        mkdir -p "$BACKUP_ROOT"
        mv "$destination" "$BACKUP_ROOT/"
    fi
    ditto "${bundle_sources[$index]}" "$destination"
    echo "Installed $destination"
done
echo "Restart your DAW. In Logic, look under Audio Units > Enormous Brain."
echo "AU validation: auval -v aufx AmLv EnBr && auval -v aufx AmSt EnBr"
