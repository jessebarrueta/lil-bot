#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
if [[ "${1:-}" == --help ]]; then
    echo "Usage: bash install-macos.sh [package-or-build-directory]"
    echo "       bash install-macos.sh --diagnose"
    echo "The diagnostic mode only reads the four installed Amp Playground bundles."
    exit 0
fi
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
if [[ "$SOURCE_DIR" != --diagnose && ! -d "$SOURCE_DIR" ]]; then
    echo "Build or extract the macOS package first: $SOURCE_DIR does not exist." >&2
    exit 1
fi

# Only the current user's plug-in folders are touched. Existing copies are kept
# in dated backups; no sudo, global plug-in scan reset, or quarantine edits.
INSTALL_ROOT="$HOME/Library/Audio/Plug-Ins"
BACKUP_ROOT="$HOME/Library/Application Support/Enormous Brain/Amp Playground/Backups/$(date +%Y%m%d-%H%M%S)-$$"
needs_approval=false

# Integrity and developer trust are different. An ad-hoc signature can pass
# codesign while a quarantined download still needs macOS approval.
inspect_bundle() {
    local bundle="$1" details quarantine
    echo "Checking $(basename -- "$bundle")"
    if [[ ! -d "$bundle" || ! -f "$bundle/Contents/Info.plist" ]]; then
        echo "  Missing bundle or Info.plist: $bundle" >&2
        return 1
    fi
    if ! plutil -lint "$bundle/Contents/Info.plist" >/dev/null; then
        echo "  Invalid bundle metadata. Download a fresh package; nothing was repaired." >&2
        return 1
    fi
    if ! codesign --verify --deep --strict --all-architectures "$bundle"; then
        echo "  Signature integrity failed. Download a fresh package; do not bypass this error." >&2
        return 1
    fi
    details="$(codesign --display --verbose=4 "$bundle" 2>&1)"
    case "$details" in
        *"Authority=Developer ID Application:"*)
            echo "  Signature integrity: valid Developer ID signature."
            echo "  Notarization is checked separately by macOS when the plug-in loads."
            ;;
        *)
            echo "  Signature integrity: valid local/development signature."
            echo "  This does not verify a developer identity or Apple notarization."
            needs_approval=true
            ;;
    esac
    quarantine="$(xattr -pr com.apple.quarantine "$bundle" 2>/dev/null || true)"
    if [[ -n "$quarantine" ]]; then
        echo "  Download quarantine: present; macOS may require approval."
        needs_approval=true
    else
        echo "  Download quarantine: not present."
    fi
}

approval_guidance() {
    cat <<'GUIDANCE'

If macOS says Apple could not verify the plug-in:
  Choose Done, then quit Logic. The files can remain installed.
  If you trust this exact download, use System Settings > Privacy & Security
  to approve the named plug-in with Open Anyway, when that option is offered.
  Reopen Logic > Settings > Plug-in Manager, select the Enormous Brain entries,
  then choose Reset & Rescan Selection. Approve each named plug-in if requested.
  If macOS offers no approval option, stop and use a signed/notarized build.

Logic's separate "lower security settings" prompt concerns the Audio Unit
sandbox; signing/notarization does not remove that separate host requirement.
Cancel if you do not want to allow the plug-in in that host.

This installer does not remove quarantine, change Gatekeeper/SIP, re-sign code,
reset other plug-ins, or decide whether you trust a development build.
GUIDANCE
}

if [[ "$SOURCE_DIR" == --diagnose ]]; then
    failed=0
    echo "Amp Playground installed-bundle diagnostics (read-only)"
    for product in 'Amp Playground Live' 'Amp Playground Studio'; do
        for format in component vst3; do
            if [[ "$format" == component ]]; then group=Components; else group=VST3; fi
            inspect_bundle "$INSTALL_ROOT/$group/$product.$format" || failed=1
        done
    done
    if [[ "$needs_approval" == true ]]; then approval_guidance; fi
    echo "AU validation, after approval: auval -v aufx AmLv EnBr && auval -v aufx AmSt EnBr"
    exit "$failed"
fi

bundle_sources=()
bundle_destinations=()
for product in 'Amp Playground Live' 'Amp Playground Studio'; do
    for format in component vst3; do
        if [[ "$format" == component ]]; then destination="$INSTALL_ROOT/Components"; else destination="$INSTALL_ROOT/VST3"; fi
        matches=()
        while IFS= read -r bundle; do matches+=("$bundle"); done < <(
            find "$SOURCE_DIR" -type d -name "$product.$format" -prune -print)
        if [[ "${#matches[@]}" != 1 ]]; then
            echo "Expected one $product.$format under $SOURCE_DIR; found ${#matches[@]}. Nothing was installed." >&2
            exit 1
        fi
        bundle_sources+=("${matches[0]}")
        bundle_destinations+=("$destination/$product.$format")
    done
done

# Preflight every source before changing any installed bundle. Never replace a
# working copy with an incomplete or damaged download just because it unzipped.
for bundle in "${bundle_sources[@]}"; do
    if ! inspect_bundle "$bundle"; then
        echo "Preflight failed. Nothing was installed; existing copies were left alone." >&2
        exit 1
    fi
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
if [[ "$needs_approval" == true ]]; then approval_guidance; fi
echo "Restart your DAW. In Logic, look under Audio Units > Enormous Brain."
echo "AU validation: auval -v aufx AmLv EnBr && auval -v aufx AmSt EnBr"
