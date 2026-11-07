#!/usr/bin/env bash
# Publishes test notifications to the clock's MQTT topic.
#
# Usage:
#   tools/send_test_message.sh                       a random sample message
#   tools/send_test_message.sh 2 Your package has shipped
#                                                    icon code (0-9) and text
#   tools/send_test_message.sh "Just text"           text only (the clock uses the bell icon)
#   tools/send_test_message.sh "0[1r](?) Error on printer"
#                                                    corner status: icon in corner 1, label "?"
#   tools/send_test_message.sh "0[1]"                clears corner 1
#   tools/send_test_message.sh "0[1r](?) Error on printer"
#                                                    the same, with a red icon
#   tools/send_test_message.sh --burst 40            40 numbered messages at once
#
# Icon codes: 0 bell, 1 message, 2 mail, 3 calendar, 4 package, 5 phone, 6 lock,
#             7 wifi, 8 battery, 9 cloud.
# Corners: [0] top left, [1] top right, [2] bottom right, [3] bottom left.
# Colours (after the corner, or alone as [r]): r red, o orange, y yellow, g green,
#          b blue, p purple, w white.
#
# Environment (defaults match tools/start_mqtt.sh and the clock):
#   MQTT_HOST (localhost)  MQTT_PORT (1883)  MQTT_TOPIC (checkpoint/notify)
#   MQTT_USER / MQTT_PASS  (only if the broker needs a login)
#
# Needs mosquitto_pub: brew install mosquitto
set -euo pipefail

HOST="${MQTT_HOST:-localhost}"
PORT="${MQTT_PORT:-1883}"
TOPIC="${MQTT_TOPIC:-checkpoint/notify}"

PUB="$(command -v mosquitto_pub 2>/dev/null || true)"
for dir in /opt/homebrew/bin /usr/local/bin; do
  [ -z "$PUB" ] && [ -x "$dir/mosquitto_pub" ] && PUB="$dir/mosquitto_pub"
done
if [ -z "$PUB" ]; then
  echo "mosquitto_pub not found. Install it with: brew install mosquitto" >&2
  exit 1
fi

ARGS=(-h "$HOST" -p "$PORT" -t "$TOPIC" -q 1)
[ -n "${MQTT_USER:-}" ] && ARGS+=(-u "$MQTT_USER")
[ -n "${MQTT_PASS:-}" ] && ARGS+=(-P "$MQTT_PASS")
# Never retained: the clock ignores retained messages (the broker would replay them on
# every reconnect).

publish() {
  "$PUB" "${ARGS[@]}" -m "$1"
  echo "sent to $HOST:$PORT $TOPIC: $1"
}

SAMPLES=(
#  "1 Sam: Are we still on for dinner at 7?"
#  "3 Standup moved to 10:30 tomorrow morning"
#  "2 Your package has shipped and arrives Thursday"
#  "0 Front door opened"
#  "4 A package was delivered to the porch"
#  "5 Missed call from Mom"
#  "6 The back door was left unlocked"
#  "7 The guest WiFi went offline"
#  "8 Smoke detector battery is low"
  "9 Rain expected after 4 PM today"
  "4[0](23) 23 packages at front door"
  "0[1r](?) Error on printer"
  "3[2b](No) There is a no vote."
  "8[3] Garage sensor battery is low"
)

if [ $# -eq 0 ]; then
  publish "${SAMPLES[RANDOM % ${#SAMPLES[@]}]}"
elif [ "$1" = "--burst" ]; then
  count="${2:-20}"
  for i in $(seq 1 "$count"); do
    publish "$((i % 10)) Burst message $i of $count"
  done
elif [ "$1" = "-h" ] || [ "$1" = "--help" ]; then
  sed -n '2,26p' "$0" | sed 's/^# \{0,1\}//'
elif [ $# -ge 2 ] && [[ "$1" =~ ^[0-9]$ ]]; then
  code="$1"
  shift
  publish "$code $*"
else
  publish "$*"
fi
