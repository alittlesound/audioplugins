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
  # submit (retried if the upload itself fails), then wait for the verdict; a dropped connection
  # while waiting is retried against the same submission instead of failing the build
  sub=""
  for try in 1 2 3; do
    out="$(xcrun notarytool submit "$zip" $(notary_args) --output-format json 2>&1)" || true
    echo "$out"
    sub="$(echo "$out" | grep -o '"id" *: *"[^"]*"' | head -1 | cut -d'"' -f4 || true)"
    [ -n "$sub" ] && break
    echo "upload attempt $try failed, retrying in 30 s"; sleep 30
  done
  [ -n "$sub" ] || { echo "Could not upload to Apple."; exit 1; }
  echo "Submission $sub uploaded; waiting for Apple (first submissions from a new account can take 30+ minutes)."
  status=""; deadline=$(( $(date +%s) + 90 * 60 ))
  while [ "$(date +%s)" -lt "$deadline" ]; do
    info="$(xcrun notarytool info "$sub" $(notary_args) --output-format json 2>&1)" || true
    status="$(echo "$info" | grep -o '"status" *: *"[^"]*"' | head -1 | cut -d'"' -f4 || true)"
    case "$status" in
      Accepted|Invalid|Rejected) break ;;
      "") echo "$(date +%H:%M) could not reach Apple, trying again" ;;
      *) echo "$(date +%H:%M) $status" ;;
    esac
    sleep 30
  done
  echo "Apple's verdict: ${status:-none}"
  if [ "$status" != "Accepted" ]; then
    echo "Apple did not accept the plug-ins (or did not answer within 90 minutes)."
    xcrun notarytool log "$sub" $(notary_args) || true
    exit 1
  fi
  [ -n "$sub" ] && xcrun notarytool log "$sub" $(notary_args) | grep -i '"issues"' -A3 || true
  for b in "$@"; do
    for t in 1 2 3; do xcrun stapler staple "$b" && break; [ $t = 3 ] && exit 1; echo "stapling failed, retrying"; sleep 20; done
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
