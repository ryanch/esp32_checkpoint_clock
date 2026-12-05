# Notifications

[← Back to the README](../README.md)

Send short messages to the clock from Home Assistant, a shell script, or anything that can publish to MQTT. "Package delivered", "Front door opened", "Printer finished". They show up as icons on the clock face and in a list you can tap through.

**[See what they look like → live preview](https://ryanch.github.io/esp32_checkpoint_clock/notifications_preview.html)**: type a message and watch it render on a mock clock.

## Setup

You need an MQTT broker on your network (Home Assistant users can use the Mosquitto add-on). The clock subscribes to one MQTT topic and shows each message published to it as a notification. Set the broker in Settings → Notifications → Configure: host, port (default 1883), topic (default `checkpoint/notify`) and, if the broker needs a login (Home Assistant's Mosquitto add-on does by default), username and password. An empty host turns notifications off.

Message format: a single digit for the icon, a space, then the text (up to 100 characters; longer text is cut off). A message without the leading digit uses the bell icon.

```
2 Your package has shipped
```

| Code | Icon | Label |
| --- | --- | --- |
| 0 | bell | Alert |
| 1 | message | Message |
| 2 | mail | Mail |
| 3 | calendar | Calendar |
| 4 | package | Delivery |
| 5 | phone | Phone |
| 6 | lock | Security |
| 7 | wifi | Network |
| 8 | battery | Battery |
| 9 | cloud | Weather |

## Reading and clearing

- A notification without a corner puts a red dot on the clock face while unread. Tap it to open the list, which is newest first with four per page.
- Opening a notification marks it read, as does leaving the list with Back for those that were shown. Delete removes it.
- The clock keeps the newest 16. After that, each new one replaces the oldest.
- Notifications are held in memory only, so a restart clears them.

## Corner statuses

For up to four at-a-glance statuses, put a corner number in brackets after the icon digit, and optionally a 1–2 character label in parentheses:

```
4[0](23) 23 packages at front door
0[1](?) Error on printer
3[2](No) There is a no vote.
8[3] Garage sensor battery is low
```

Corners: `0` top left, `1` top right, `2` bottom right, `3` bottom left. The clock face shows just the icon in that corner on a black box, with the label (if any) on a white chip at the box's inner corner. The label only appears on the clock face, and only with a corner (`4(23) text` is a plain notification).

- Corner notifications are also in the notifications list. Tapping the corner icon opens the notification, and Back or Delete returns to the clock. The icon goes away once the notification is opened or deleted. Just seeing it in the list doesn't clear it.
- A new message for a corner replaces the previous one for that corner (the old one is deleted).
- A corner with no text clears it: `0[1]` deletes whatever corner 1 shows.
- The red dot is only for notifications without a corner. If every unread notification is a corner status, there's no dot.

## Icon colours

A colour letter in the brackets colours the icon on the clock face, the list and the detail view: after the corner (`0[1r](?) Error on printer`), or on its own for a normal notification (`8[o] Smoke detector battery is low`).

| Letter | Colour | Letter | Colour |
| --- | --- | --- | --- |
| r | red | b | blue |
| o | orange | p | purple |
| y | yellow | w | white |
| g | green | | |

Without a letter, corner icons are white and the list and detail view use the theme's colour. An unknown letter makes the whole message plain text, like any malformed prefix.

## Text limits

The fonts are ASCII only: curly quotes, dashes and ellipses are converted, newlines become spaces and other characters (emoji, accents) are dropped.

## Sending messages

Publish with `retain: false`. The clock ignores retained messages, because the broker replays them on every reconnect. For example, a Home Assistant action:

```yaml
action: mqtt.publish
data:
  topic: checkpoint/notify
  payload: "0 Front door opened"
  retain: false
```

From a shell: `mosquitto_pub -h <broker> -u <user> -P <password> -t checkpoint/notify -m "1 Dinner at 7?"`.

## Delivery and connection

- The clock speaks MQTT 3.1.1 over plain TCP. TLS isn't supported.
- It subscribes to the one configured topic, and its client ID is `checkpoint-clock-` followed by six hex digits from its MAC address.
- Messages sent while the clock is off or disconnected are not delivered later.
- It reconnects by itself. Payloads over 256 bytes are cut before parsing, and a very large burst can drop messages.

## Troubleshooting

Settings shows the connection status: Not configured, Waiting for WiFi, Connecting, Connected, Login failed or Error. Connection problems also arrive as notifications (Network icon, starting with `MQTT:`) that explain what failed, such as an unknown host, a refused login or no answer from the broker.

If it says Connected but nothing appears, check that the topic matches exactly and that you're publishing with `retain: false`.

## Testing without Home Assistant

To test without Home Assistant (needs `brew install mosquitto`):

```sh
tools/start_mqtt.sh                 # local broker; prints the Host/Port/Topic to enter on the clock
tools/send_test_message.sh          # a random sample notification
tools/send_test_message.sh 2 Your package has shipped
tools/send_test_message.sh --burst 40
```

Both scripts read `MQTT_PORT`, `MQTT_TOPIC`, `MQTT_USER` and `MQTT_PASS` (set a user and password on both to test a login), and `send_test_message.sh` also reads `MQTT_HOST` (default `localhost`).

