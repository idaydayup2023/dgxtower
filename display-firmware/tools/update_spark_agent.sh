#!/usr/bin/env bash
# Copy the local SparkESP32 agent update to the FusionX Spark and install it there.
# Usage: tools/update_spark_agent.sh [user@host] [remote-repo-dir]
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
FW_ROOT="$(cd -- "$SCRIPT_DIR/.." && pwd)"
REMOTE="${1:-${SPARK_SSH_TARGET:-daibo@192.168.2.204}}"
REMOTE_DIR="${2:-${SPARK_REMOTE_DIR:-SparkESP32}}"

command -v ssh >/dev/null 2>&1 || {
    echo "error: ssh is required" >&2
    exit 1
}
command -v rsync >/dev/null 2>&1 || {
    echo "error: rsync is required (install it with: brew install rsync)" >&2
    exit 1
}

cd "$FW_ROOT"
for file in VERSION agent/sparkesp32_agent.py agent/sparkesp32.service CHANGELOG.md README.md \
            docs/protocol.md docs/troubleshooting.md; do
    [ -f "$file" ] || {
        echo "error: missing local file: $FW_ROOT/$file" >&2
        exit 1
    }
done

printf -v REMOTE_DIR_Q '%q' "$REMOTE_DIR"
echo "Checking $REMOTE:$REMOTE_DIR ..."
ssh "$REMOTE" "test -f $REMOTE_DIR_Q/install.sh" || {
    echo "error: SSH failed or $REMOTE_DIR/install.sh was not found; check connectivity, SSH access, and the remote repo directory" >&2
    exit 1
}

echo "Copying the Spark agent update (no ESP32 firmware files)..."
rsync -avR -- \
    VERSION \
    agent/sparkesp32_agent.py \
    agent/sparkesp32.service \
    CHANGELOG.md \
    README.md \
    docs/protocol.md \
    docs/troubleshooting.md \
    "$REMOTE:$REMOTE_DIR/"

echo "Installing the agent on the Spark; the display firmware will not be flashed."
ssh -t "$REMOTE" "cd $REMOTE_DIR_Q && sudo ./install.sh --no-flash --no-wifi"

echo "Checking the Spark agent's local RUN/QUE metrics status..."
ssh "$REMOTE" "curl -fsS --max-time 3 http://127.0.0.1:8787/healthz" | python3 -c '
import json, sys
d = json.load(sys.stdin)
m = d.get("inference_metrics") or {}
print("agent={} RUN={} QUE={} metrics_state={} metrics_error={}".format(
    d.get("version", "?"), d.get("requests_running", "--"),
    d.get("requests_waiting", "--"), m.get("state", "?"), m.get("error") or "none"))
'
echo "If metrics_state is error, check /etc/sparkesp32/inference.env for an explicit URL overriding the 8888 default."
