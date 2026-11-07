#!/usr/bin/env bash
# Runs a local Mosquitto MQTT broker for testing the clock's notifications. It listens on
# all interfaces so the clock can reach it over WiFi, logs connections and subscriptions,
# and keeps nothing on disk. Ctrl-C stops it.
#
# Usage:
#   tools/start_mqtt.sh                                     anonymous access
#   MQTT_USER=clock MQTT_PASS=secret tools/start_mqtt.sh    require this login
#   MQTT_PORT=1884 tools/start_mqtt.sh                      another port (default 1883)
#
# Needs Mosquitto: brew install mosquitto
set -euo pipefail

PORT="${MQTT_PORT:-1883}"
USER_NAME="${MQTT_USER:-}"
PASS="${MQTT_PASS:-}"
TOPIC="${MQTT_TOPIC:-checkpoint/notify}"

# Homebrew puts the broker in sbin, which often isn't on PATH.
find_tool() {
  command -v "$1" 2>/dev/null && return
  for dir in /opt/homebrew/sbin /opt/homebrew/bin /usr/local/sbin /usr/local/bin /usr/sbin; do
    [ -x "$dir/$1" ] && { echo "$dir/$1"; return; }
  done
  return 1
}

MOSQUITTO="$(find_tool mosquitto)" || {
  echo "Mosquitto not found. Install it with: brew install mosquitto" >&2
  exit 1
}

if [ -n "$USER_NAME" ] && [ -z "$PASS" ]; then
  echo "MQTT_USER is set but MQTT_PASS is empty." >&2
  exit 1
fi

DIR="$(mktemp -d -t checkpoint-mqtt)"
trap 'rm -rf "$DIR"' EXIT
CONF="$DIR/mosquitto.conf"

cat > "$CONF" <<EOF
listener $PORT 0.0.0.0
persistence false
log_dest stdout
log_type error
log_type warning
log_type notice
log_type information
log_type subscribe
connection_messages true
EOF

if [ -n "$USER_NAME" ]; then
  PASSWD_TOOL="$(find_tool mosquitto_passwd)" || { echo "mosquitto_passwd not found." >&2; exit 1; }
  "$PASSWD_TOOL" -b -c "$DIR/passwd" "$USER_NAME" "$PASS" >/dev/null
  chmod 600 "$DIR/passwd"
  printf 'allow_anonymous false\npassword_file %s\n' "$DIR/passwd" >> "$CONF"
else
  echo "allow_anonymous true" >> "$CONF"
fi

# The address the clock should use: this machine's LAN IP.
IP=""
for iface in en0 en1 en2; do
  IP="$(ipconfig getifaddr "$iface" 2>/dev/null || true)"
  [ -n "$IP" ] && break
done
[ -z "$IP" ] && IP="$(hostname -I 2>/dev/null | awk '{print $1}' || true)"  # Linux

echo "MQTT broker starting on port $PORT."
echo
echo "On the clock: Settings > Notifications > Configure"
echo "  Host:  ${IP:-<the IP address of this computer>}"
echo "  Port:  $PORT"
echo "  Topic: $TOPIC"
if [ -n "$USER_NAME" ]; then
  echo "  User:  $USER_NAME"
  echo "  Pwd:   (MQTT_PASS)"
else
  echo "  User / Pwd: leave empty"
fi
echo
echo "Send a test message with: tools/send_test_message.sh"
echo "(If macOS asks whether mosquitto may accept incoming connections, allow it.)"
echo
"$MOSQUITTO" -c "$CONF"
