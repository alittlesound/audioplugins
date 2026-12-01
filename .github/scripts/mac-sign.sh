#!/bin/bash
# Developer ID signing and Apple notarization for the Mac plug-ins, shared by every <plugin>-mac.yml.
#
#   mac-sign.sh setup                 import the certificate into a temporary keychain
#   mac-sign.sh sign <bundle>...      sign with Developer ID (hardened runtime, secure timestamp)
#   mac-sign.sh notarize <name> <bundle>...   send to Apple, wait, staple the tickets, check them
#   mac-sign.sh cleanup               delete the temporary keychain
#
# Secrets (GitHub > Settings > Secrets and variables > Actions): MACOS_CERT_P12 (base64 of the exported
# .p12), MACOS_CERT_PASSWORD, NOTARY_APPLE_ID, NOTARY_APP_PASSWORD, APPLE_TEAM_ID.
# Without them (for example in a fork) the plug-ins stay signed ad hoc and are not notarized.
set -euo pipefail
KC="${RUNNER_TEMP:-/tmp}/alts-signing.keychain-db"
IDFILE="${RUNNER_TEMP:-/tmp}/alts-signing-identity"   # setup writes the identity here for later commands

sign_id() { if [ -s "$IDFILE" ]; then cat "$IDFILE"; else echo -; fi; }

have_secrets() { [ -n "${MACOS_CERT_P12:-}" ] && [ -n "${MACOS_CERT_PASSWORD:-}" ]; }
notary_args() { echo --apple-id "$NOTARY_APPLE_ID" --password "$NOTARY_APP_PASSWORD" --team-id "$APPLE_TEAM_ID"; }

case "${1:-}" in
setup)
  if ! have_secrets; then
    echo "No signing secrets: the plug-ins stay signed ad hoc and are not notarized."
    echo "-" > "$IDFILE"; exit 0
  fi
  pw="$(uuidgen)"
  echo "$MACOS_CERT_P12" | base64 --decode > "$RUNNER_TEMP/cert.p12"
  security create-keychain -p "$pw" "$KC"
  security set-keychain-settings -lut 21600 "$KC"
  security unlock-keychain -p "$pw" "$KC"
  security import "$RUNNER_TEMP/cert.p12" -k "$KC" -P "$MACOS_CERT_PASSWORD" -T /usr/bin/codesign
  rm -f "$RUNNER_TEMP/cert.p12"
  security set-key-partition-list -S apple-tool:,apple: -s -k "$pw" "$KC" > /dev/null
  security list-keychains -d user -s "$KC" $(security list-keychains -d user | tr -d '"')
  id="$(security find-identity -v -p codesigning "$KC" | grep -o '"Developer ID Application[^"]*"' | head -1 | tr -d '"')"
  [ -n "$id" ] || { echo "No Developer ID Application identity in MACOS_CERT_P12"; exit 1; }
  echo "Signing as: Developer ID Application (team ${APPLE_TEAM_ID:0:2}...)"
  echo "$id" > "$IDFILE"
  ;;

sign)
  shift
  id="$(sign_id)"
  for b in "$@"; do
    if [ "$id" = "-" ]; then
      codesign --force --sign - "$b"
    else
      # nested code first (none today, but a future dylib or framework would need it), then the bundle
      find "$b/Contents" -depth \( -name "*.dylib" -o -name "*.framework" -o -name "*.bundle" \) -print0 2>/dev/null |
        while IFS= read -r -d '' n; do codesign --force --options runtime --timestamp --sign "$id" "$n"; done
      codesign --force --options runtime --timestamp --sign "$id" "$b"
    fi
    codesign --verify --deep --strict --verbose=1 "$b"
    if [ "$id" != "-" ]; then   # make sure it really is the Developer ID signature, with a secure timestamp
      info="$(codesign -dvv "$b" 2>&1)"
      echo "$info" | grep -q "^Authority=Developer ID Application" || { echo "$b is not signed with the Developer ID"; exit 1; }
      echo "$info" | grep -q "^Timestamp=" || { echo "$b has no secure timestamp"; exit 1; }
      echo "$info" | grep -q "flags=.*runtime" || { echo "$b is missing the hardened runtime"; exit 1; }
      echo "$b: Developer ID, timestamped, hardened runtime"
    fi
  done
  ;;

notarize)
  shift; name="$1"; shift
  if [ "$(sign_id)" = "-" ]; then echo "Not notarizing (no Developer ID)."; exit 0; fi
  zip="$RUNNER_TEMP/$name-notarize.zip"; dir="$RUNNER_TEMP/$name-notarize"
  rm -rf "$dir" && mkdir -p "$dir" && cp -R "$@" "$dir/"
  ditto -c -k --keepParent "$dir" "$zip"
  xcrun notarytool submit "$zip" $(notary_args) --wait --timeout 60m --output-format json > "$RUNNER_TEMP/notary.json" || true
  cat "$RUNNER_TEMP/notary.json"; echo
  sub="$(grep -o '"id" *: *"[^"]*"' "$RUNNER_TEMP/notary.json" | head -1 | cut -d'"' -f4 || true)"
  if ! grep -q '"status" *: *"Accepted"' "$RUNNER_TEMP/notary.json"; then
    echo "Apple did not accept the plug-ins."
    [ -n "$sub" ] && xcrun notarytool log "$sub" $(notary_args) || true
    exit 1
  fi
  [ -n "$sub" ] && xcrun notarytool log "$sub" $(notary_args) | grep -i '"issues"' -A3 || true
  for b in "$@"; do
    xcrun stapler staple "$b"
    xcrun stapler validate "$b"
    codesign --verify --deep --strict "$b"
    spctl --assess --type install --verbose=2 "$b" 2>&1 || echo "(spctl gave no verdict for this bundle type)"
  done
  echo "Notarized and stapled: $*"
  ;;

cleanup)
  security delete-keychain "$KC" 2>/dev/null || true; rm -f "$IDFILE"
  ;;

*) echo "usage: mac-sign.sh setup | sign <bundle>... | notarize <name> <bundle>... | cleanup"; exit 2 ;;
esac
