#!/usr/bin/env bash
# Build a board firmware bundle locally, then reflash the firmware and install the agent on a Spark.
# Usage: tools/deploy_spark_display.sh [user@host] [board] [default|nativeusb] [remote-dir]
set -Eeuo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
FW_ROOT="$(cd -- "$SCRIPT_DIR/.." && pwd)"
export IDF_COMPONENT_CACHE_PATH="${IDF_COMPONENT_CACHE_PATH:-${TMPDIR:-/tmp}/sparkesp32-component-cache}"
REMOTE="${1:-${SPARK_SSH_TARGET:-daibo@192.168.2.204}}"
BOARD="${2:-waveshare-esp32c6-lcd-1.47}"
VARIANT="${3:-nativeusb}"
REMOTE_DIR="${4:-SparkESP32}"

die() { printf 'error: %s\n' "$*" >&2; exit 1; }

[[ -d "$FW_ROOT/firmware/boards/$BOARD" ]] || die "unknown board: $BOARD"
[[ "$BOARD" =~ ^[A-Za-z0-9._-]+$ ]] || die "invalid board name: $BOARD"
case "$VARIANT" in
    default) ;;
    nativeusb)
        [[ -f "$FW_ROOT/firmware/boards/$BOARD/sdkconfig.nativeusb" ]] ||
            die "$BOARD has no nativeusb variant"
        ;;
    *) die "variant must be default or nativeusb" ;;
esac
[[ "$REMOTE_DIR" =~ ^[A-Za-z0-9._/-]+$ ]] || die "remote-dir may contain only letters, numbers, '.', '_', '/', and '-'"
[[ "$REMOTE_DIR" != /* ]] || die "remote-dir must be relative to the Spark login home"
[[ ! "$REMOTE_DIR" =~ (^|/)\.\.?(/|$) ]] || die "remote-dir must not contain . or .. path components"

for tool in make ssh rsync; do
    command -v "$tool" >/dev/null 2>&1 || die "$tool is required"
done
command -v idf.py >/dev/null 2>&1 ||
    die "activate ESP-IDF 5.5.x first (source <esp-idf>/export.sh)"

VERSION="$(head -n1 "$FW_ROOT/VERSION")"
[[ "$VERSION" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] || die "invalid firmware VERSION: $VERSION"
PKG="sparkesp32-$BOARD-firmware-$VERSION"
DEPLOY_REL=".sparkesp32-deploy/$VERSION-$BOARD-$VARIANT"
BUNDLE="$FW_ROOT/dist/$PKG"

echo "Building SparkESP32 $VERSION for $BOARD ($VARIANT)..."
make -C "$FW_ROOT" bundle BOARD="$BOARD" VARIANT="$VARIANT"
[[ -s "$BUNDLE/sparkesp32.bin" && -s "$BUNDLE/flash_args" && -s "$BUNDLE/SHA256SUMS" ]] ||
    die "firmware bundle is incomplete: $BUNDLE"
if command -v sha256sum >/dev/null 2>&1; then
    (cd "$BUNDLE" && sha256sum --quiet -c SHA256SUMS)
else
    (cd "$BUNDLE" && shasum -a 256 -c SHA256SUMS)
fi

printf -v REMOTE_DIR_Q '%q' "$REMOTE_DIR"
printf -v DEPLOY_REL_Q '%q' "$DEPLOY_REL"
printf -v PKG_Q '%q' "$PKG"
printf -v BOARD_Q '%q' "$BOARD"
printf -v VERSION_Q '%q' "$VERSION"

echo "Checking SSH access to $REMOTE..."
ssh "$REMOTE" "mkdir -p $REMOTE_DIR_Q/$DEPLOY_REL_Q/$PKG_Q"

echo "Copying the installer, agent, board definitions, and split firmware images..."
cd "$FW_ROOT"
rsync -avR -- \
    VERSION install.sh \
    agent/99-sparkesp32.rules agent/requirements.txt agent/sparkesp32.service agent/sparkesp32_agent.py \
    tools/devctl.py tools/provision.py tools/sparklink.py \
    firmware/boards \
    "$REMOTE:$REMOTE_DIR/"
rsync -av -- "$BUNDLE/" "$REMOTE:$REMOTE_DIR/$DEPLOY_REL/$PKG/"

echo "Verifying the transferred firmware checksum on the Spark..."
ssh "$REMOTE" "cd $REMOTE_DIR_Q/$DEPLOY_REL_Q/$PKG_Q && sha256sum --quiet -c SHA256SUMS"

echo "Installing on the Spark; its existing NVS settings are retained..."
ssh -t "$REMOTE" "cd $REMOTE_DIR_Q && sudo ./install.sh --yes --no-wifi --reflash --board $BOARD_Q --firmware $DEPLOY_REL_Q/$PKG_Q"

echo "Checking agent version and the display's protocol handshake..."
ssh "$REMOTE" "bash -s -- $VERSION_Q" <<'REMOTE_VERIFY'
set -Eeuo pipefail
expected_version="$1"
health_file="$(mktemp)"
trap 'rm -f "$health_file"' EXIT
ready=""
for _ in $(seq 1 30); do
    if curl -fsS --max-time 2 http://127.0.0.1:8787/healthz >"$health_file"; then
        ready=1
        break
    fi
    sleep 1
done
[[ -n "$ready" ]] || { echo "error: Spark agent did not answer /healthz" >&2; exit 1; }
python3 - "$health_file" "$expected_version" <<'PY'
import json
import sys

with open(sys.argv[1], encoding="utf-8") as f:
    data = json.load(f)
expected = sys.argv[2]
display = data.get("display", {})
if data.get("version") != expected:
    raise SystemExit(f"error: agent version is {data.get('version')!r}, expected {expected!r}")
if display.get("state") != "streaming" or display.get("proto") != 3:
    raise SystemExit(f"error: display is not streaming protocol 3: {display}")
print("OK agent={} display={} proto={} running={} queued={} metrics={}".format(
    data["version"], display.get("port", "USB"), display["proto"],
    data.get("requests_running", "--"), data.get("requests_waiting", "--"),
    (data.get("inference_metrics") or {}).get("state", "disabled")))
PY
REMOTE_VERIFY

echo "Remote firmware and Spark agent update completed."
