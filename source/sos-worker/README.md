# GLYPH SOS by satellite

Where no phone and no other GLYPH can hear you, a satellite modem can still
reach the sky. This is the server half of that path:

```
GLYPH --16 bytes--> satellite modem --> satellite --> network's webhook
      --> this Worker --> Telegram (and SMS)
```

The GLYPH half of the format is `Arduino/glyph_sat_core.h`: 12 bytes of report
(type, latitude and longitude to six decimals, battery, a GPS-fix flag, a
counter) and the check bytes `GLY1`, encrypted as one AES-128 block with a
key made from the team name. One block is the whole message, which matters
because satellite data is paid per message.

## Which satellite

The modem this is written for is **Iridium SBD through a RockBLOCK 9603**:
Iridium covers the whole planet, the RockBLOCK talks over a serial port, and
its web service calls a webhook with the bytes in hex. It costs about $300 for
the modem, about £12-18 a month for each month it's switched on, and one
credit per 50 bytes sent (one GLYPH report is one credit).

What doesn't work, and why this isn't LoRa straight to a satellite:
- TinyGS is a network of stations that *receive* satellites; it relays nothing
  you send, and doesn't call webhooks.
- The LoRa satellites it hears listen (if at all) on amateur bands around
  437 MHz, which need an amateur licence and forbid encryption.
- A 125 kHz LoRa packet at 22 dBm is too weak for a satellite 500-1,000 km
  away; satellite IoT services use their own hopping modulation (LR-FHSS)
  and a contract.

The GLYPH side of the modem (wiring, sending the SOS through it, retrying
until the network takes it) comes once there is a RockBLOCK to test it on.

## Setting it up

1. A Telegram bot: talk to @BotFather, `/newbot`, keep the token. Add the bot
   to the group that should get alerts, send a message there, and read the
   group's id (it starts with `-100`) from
   `https://api.telegram.org/bot<TOKEN>/getUpdates`.
2. The satellite key for your team (the team name is never stored here):
   ```
   node key.mjs "YOUR TEAM NAME"
   ```
3. Deploy and set the secrets, from this folder:
   ```
   npx wrangler deploy
   npx wrangler secret put GLYPH_SAT_KEY        # from step 2
   npx wrangler secret put WEBHOOK_TOKEN        # any long random text
   npx wrangler secret put TELEGRAM_BOT_TOKEN
   npx wrangler secret put TELEGRAM_CHAT_ID
   ```
   For SMS too: `TWILIO_ACCOUNT_SID`, `TWILIO_AUTH_TOKEN`, `TWILIO_FROM` and
   `SOS_SMS_TO` (numbers, comma-separated). `DEVICE_NAME` puts a name on the
   alerts.
4. Try it before any GLYPH sends: `node key.mjs "YOUR TEAM NAME" --sample`
   prints a sealed test SOS; post it and the alert should reach Telegram:
   ```
   curl -X POST "https://glyph-sos.<you>.workers.dev/?token=<WEBHOOK_TOKEN>" \
        -H "content-type: application/json" -d '{"payload_hex":"<sample SOS>"}'
   ```
5. On RockBLOCK's site, set the delivery group's webhook URL to the same
   address, with the token. Check the field names against the first real
   message (the Worker reads `data`, `imei`, `transmit_time` and the
   `iridium_*` position estimate).

The Worker answers 502 when no alert got out, so the network tries again
later, and 200 to anything it can't open, so foreign data isn't retried
forever. Tests: `npm test` (they also run in CI).
