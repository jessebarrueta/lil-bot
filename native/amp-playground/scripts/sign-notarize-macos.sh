#!/usr/bin/env bash
# Developer ID distribution only. This script never falls back to ad-hoc signing.
set -euo pipefail

if [[ "$(uname -s)" != Darwin ]]; then
    echo "Signing and notarization require macOS with Xcode tools." >&2
    exit 1
fi
if [[ $# != 1 || ! -d "$1" ]]; then
    echo "Usage: bash sign-notarize-macos.sh build-directory" >&2
    exit 1
fi
BUILD_DIR="$(cd -- "$1" && pwd)"
: "${AMP_MACOS_SIGN_IDENTITY:?Set a Developer ID Application signing identity or certificate hash.}"

notary_auth=()
if [[ -n "${AMP_MACOS_NOTARY_PROFILE:-}" ]]; then
    if [[ -n "${AMP_MACOS_NOTARY_KEY_PATH:-}${AMP_MACOS_NOTARY_KEY_ID:-}${AMP_MACOS_NOTARY_ISSUER_ID:-}" ]]; then
        echo "Choose either a notary keychain profile or API key credentials, not both." >&2
        exit 1
    fi
    notary_auth+=(--keychain-profile "$AMP_MACOS_NOTARY_PROFILE")
    if [[ -n "${AMP_MACOS_KEYCHAIN:-}" ]]; then
        notary_auth+=(--keychain "$AMP_MACOS_KEYCHAIN")
    fi
else
    : "${AMP_MACOS_NOTARY_KEY_PATH:?Set a notary keychain profile or App Store Connect API key path.}"
    : "${AMP_MACOS_NOTARY_KEY_ID:?Set the App Store Connect API key ID.}"
    : "${AMP_MACOS_NOTARY_ISSUER_ID:?Set the App Store Connect API issuer ID.}"
    if [[ ! -f "$AMP_MACOS_NOTARY_KEY_PATH" ]]; then
        echo "Notary API key file is missing." >&2
        exit 1
    fi
    notary_auth+=(--key "$AMP_MACOS_NOTARY_KEY_PATH" --key-id "$AMP_MACOS_NOTARY_KEY_ID"
                  --issuer "$AMP_MACOS_NOTARY_ISSUER_ID")
fi

for command in codesign ditto xcrun python3; do
    command -v "$command" >/dev/null || { echo "Missing tool: $command" >&2; exit 1; }
done
xcrun --find notarytool >/dev/null
xcrun --find stapler >/dev/null

bundles=()
for product in 'Amp Playground Live' 'Amp Playground Studio'; do
    for format in component vst3; do
        matches=()
        while IFS= read -r bundle; do matches+=("$bundle"); done < <(
            find "$BUILD_DIR" -type d -name "$product.$format" -prune -print)
        if [[ "${#matches[@]}" != 1 ]]; then
            echo "Expected one $product.$format, found ${#matches[@]}; no signing started." >&2
            exit 1
        fi
        bundles+=("${matches[0]}")
    done
done

REPORT_DIR="${AMP_MACOS_NOTARY_REPORT_DIR:-$BUILD_DIR/validation}"
mkdir -p "$REPORT_DIR"
WORK_DIR="$(mktemp -d "${TMPDIR:-/tmp}/amp-notary.XXXXXX")"
trap 'rm -rf "$WORK_DIR"' EXIT
mkdir "$WORK_DIR/AmpPlayground"
sign_args=(--force --sign "$AMP_MACOS_SIGN_IDENTITY" --options runtime --timestamp)
if [[ -n "${AMP_MACOS_KEYCHAIN:-}" ]]; then sign_args+=(--keychain "$AMP_MACOS_KEYCHAIN"); fi

# Each product currently has one executable and no nested executable code.
# Do not use --deep for signing: new helpers must be reviewed and signed inside-out.
for bundle in "${bundles[@]}"; do
    codesign "${sign_args[@]}" "$bundle"
    codesign --verify --deep --strict --all-architectures "$bundle"
    details="$(codesign --display --verbose=4 "$bundle" 2>&1)"
    if [[ "$details" != *"Authority=Developer ID Application:"* ]]; then
        echo "The supplied identity did not produce a Developer ID Application signature." >&2
        exit 1
    fi
    ditto "$bundle" "$WORK_DIR/AmpPlayground/$(basename -- "$bundle")"
done
ditto -c -k --sequesterRsrc --keepParent "$WORK_DIR/AmpPlayground" "$WORK_DIR/submit.zip"

result="$REPORT_DIR/macos-notary-result.json"
log="$REPORT_DIR/macos-notary-log.json"
submit_status=0
xcrun notarytool submit "$WORK_DIR/submit.zip" "${notary_auth[@]}" --wait \
    --output-format json > "$result" || submit_status=$?
submission_id="$(python3 - "$result" <<'PY'
import json, sys
try:
    result = json.load(open(sys.argv[1]))
    print(result.get("id", ""))
except (OSError, ValueError):
    pass
PY
)"
if [[ -n "$submission_id" ]]; then
    xcrun notarytool log "$submission_id" "${notary_auth[@]}" "$log"
fi
if [[ "$submit_status" != 0 ]]; then
    echo "Notary submission failed. See $result and $log; no distribution package is ready." >&2
    exit "$submit_status"
fi
python3 - "$result" <<'PY'
import json, sys
result = json.load(open(sys.argv[1]))
if result.get("status") != "Accepted" or not result.get("id"):
    raise SystemExit("Apple did not accept this submission; no distribution package is ready.")
print("Apple accepted notarization submission " + result["id"])
PY

# ZIPs cannot be stapled. Staple each bundle, then package these exact bundles.
for bundle in "${bundles[@]}"; do
    xcrun stapler staple "$bundle"
    xcrun stapler validate "$bundle"
    codesign --verify --deep --strict --all-architectures "$bundle"
done
echo "All four bundles are Developer ID signed, notarized, and stapled."
echo "Next: package.py with --require-notarized, then validate the extracted package."
