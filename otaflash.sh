#!/usr/bin/env bash
# otaflash.sh — build, enable OTA via API, then upload via HTTP
# Usage: ./otaflash.sh [release|debug]  (default: release)
set -euo pipefail

GW_IP="192.168.2.188"
ENV_RELEASE="esp32_devkitc_ota_release"
ENV_DEBUG="esp32_devkitc_ota_debug"

MODE="${1:-release}"
if [[ "$MODE" == "debug" ]]; then
  ENV="$ENV_DEBUG"
else
  ENV="$ENV_RELEASE"
fi

FIRMWARE=".pio/build/$ENV/firmware.bin"

echo "==> Building $ENV ..."
pio run -e "$ENV"

echo ""
echo "==> Enabling OTA window on $GW_IP ..."
RESPONSE=$(curl -sf --max-time 5 -X POST "http://$GW_IP/api/web-settings" \
  -d "ota=1" || true)
echo "    API response: ${RESPONSE:-(no response body)}"

echo ""
echo "==> Uploading $FIRMWARE via HTTP ..."
curl -f --max-time 120 \
  -F "firmware=@$FIRMWARE;type=application/octet-stream" \
  "http://$GW_IP/update"

echo ""
echo "==> Done. Gateway is rebooting."
