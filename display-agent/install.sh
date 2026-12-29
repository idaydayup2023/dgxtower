#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
[[ $EUID -eq 0 ]] || { echo "Run with sudo on target Spark";exit 1; }
spark_ip="" display_ip=""
while (($#));do
 case "$1" in
 --spark-ip) spark_ip="${2:?Spark IP}";shift 2;;
 --display-ip) display_ip="${2:?ESP32 IP}";shift 2;;
 *) echo "Usage: sudo ./install.sh --spark-ip <local Spark IPv4> --display-ip <paired ESP32 IPv4>";exit 2;;
 esac
done
python3 - "$spark_ip" "$display_ip" <<'PY'
import ipaddress,sys
for ip in sys.argv[1:]:
    a=ipaddress.IPv4Address(ip)
    if not any(a in ipaddress.IPv4Network(n) for n in ("10.0.0.0/8","172.16.0.0/12","192.168.0.0/16")) or a.is_unspecified:
        raise SystemExit("private IPv4 required")
if sys.argv[1]==sys.argv[2]:raise SystemExit("Spark and ESP32 addresses must be distinct")
PY
ip -o -4 addr show | awk '{print $4}' | cut -d/ -f1 | grep -Fxq "$spark_ip" || { echo "Spark IP not assigned to this host";exit 1; }
if systemctl is-active --quiet sparkesp32;then echo "Legacy sparkesp32 already runs. Stop it deliberately before installing this separate service; no changes made.";exit 1;fi
if ! systemctl is-active --quiet dgxtower-display && ss -ltn 'sport = :8787' | grep -q LISTEN;then echo "Port 8787 occupied; no changes made";exit 1;fi
install -d -m755 /opt/dgxtower-display /etc/dgxtower-display
install -m755 sparkesp32_agent.py /opt/dgxtower-display/sparkesp32_agent.py
sed -e "s|@SPARK_IP@|$spark_ip|g" -e "s|@DISPLAY_IP@|$display_ip|g" dgxtower-display.service > /etc/systemd/system/dgxtower-display.service
if command -v ufw >/dev/null && LC_ALL=C ufw status | grep -q '^Status: active';then
    ufw allow from "$display_ip" to "$spark_ip" port 8787 proto tcp
fi
systemctl daemon-reload
systemctl enable --now dgxtower-display
systemctl restart dgxtower-display
systemctl is-active --quiet dgxtower-display
curl -fsS --max-time 5 "http://$spark_ip:8787/stat?v=3"
echo "Confirm ESP32 receives fresh data. Only the paired IP and this host are allowed."
