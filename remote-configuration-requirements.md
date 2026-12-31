# Remote configuration: server and dashboard requirements

## Scope and compatibility

Remove remote NVS/factory reset from server APIs, queued actions and dashboard
controls. Reject and safely discard any previously queued `resetNvs` action;
do not reinterpret it as a different operation. Firmware no longer executes
this action. The separate authenticated device-release protocol removes
account credentials while preserving Wi-Fi and factory identity; it is not an
NVS or factory reset. Advanced connectivity settings such as DNS, static IP
and NTP configuration are out of scope.

The current firmware retrieves an action through its existing authenticated
device-config fetch after enrollment is acknowledged and activation is saved,
or after a heartbeat indicates configuration is pending. The response must
be a JSON object with exactly one action below. Existing
`{"brightness":128}` actions remain supported. These payloads are the
firmware-side contract; server and dashboard implementation and integration
tests are still required.

| Action | JSON example | Validation |
| --- | --- | --- |
| Day brightness | `{"brightness":128}` | Integer 0-255. |
| Timezone | `{"timezone":{"name":"Europe/Madrid","posix":"CET-1CEST,M3.5.0/2,M10.5.0/3"}}` | `name`: IANA ID, 1-64 ASCII bytes. `posix`: corresponding POSIX TZ rule, 1-96 ASCII bytes. |
| Time format | `{"timeFormat":"24h"}` | `12h` or `24h`. |
| Date format | `{"dateFormat":"DD/MM"}` | `DD/MM`, `MM/DD`, or `YYYY-MM-DD`. |
| Night brightness | `{"nightMode":{"enabled":true,"start":"22:00","end":"07:00","brightness":32}}` | Times are local `HH:MM` (00:00-23:59), different start/end; brightness integer 0-255. Start is inclusive, end exclusive; crossing midnight is supported. |
| Wi-Fi | `{"wifi":{"ssid":"network-name","password":"example-password"}}` | SSID 1-32 bytes, no control bytes; password empty for open network, or 8-63 bytes without controls, or 64 hexadecimal characters. |
| Device release | `{"releaseCredentials":"12345678-1234-1234-1234-123456789abc"}` | Server-issued lowercase UUID; retained by the server until signed acknowledgment. |

Firmware rejects unknown actions, malformed types, embedded NULs, out-of-range
values and invalid lengths. It retains the previous settings if persistence
fails. Old brightness and auto-update settings are preserved when the settings
record is upgraded. Scheduled night brightness uses synchronized local time;
without usable time the day brightness applies.

## Timezone responsibilities

The dashboard presents IANA timezone names. The server validates the selected
ID against its maintained timezone database and supplies the matching POSIX
rule. The firmware does not contain an IANA database or verify that the name
and rule match; it uses the supplied rule for local time and DST. The server
must update affected devices when timezone rules change, and must not send
rules that cannot accurately represent the relevant current and future
transitions. Validate the rule's compatibility with the deployed ESP32 C
library and reject unsupported zones rather than silently using an offset.

## Wi-Fi and command delivery

Restrict all device configuration operations to the owning authorized user or
an authorized administrator. Use verified HTTPS end to end and prevent
caching, redirects, logging and unnecessary retention of Wi-Fi passwords.
Protect any short-lived server-side queued secret, restrict access, expire it
and remove it promptly after delivery. Never return the password to the
dashboard after submission.

The firmware accepts a Wi-Fi change only while connected and no other Wi-Fi
attempt or setup portal is active. It tests the new network and saves it only
after a successful connection. On failure or save error it retries the previous
network; if that also fails, the local setup portal opens. The server must
expect the device to disconnect during the test and must not show a request as
applied merely because it was submitted or fetched.

**Current limitation:** the firmware only logs whether settings were persisted
and Wi-Fi changes were queued or failed; it does not send command IDs or
application results back to the server. The existing GET/heartbeat protocol
therefore cannot reliably distinguish delivered, pending, applied, failed or
interrupted changes, or safely retry a Wi-Fi command after an ambiguous
delivery. Do not present an applied status until a separate, idempotent
acknowledgment/result protocol and matching firmware support are implemented.
Design that protocol with per-command identifiers, durable states, bounded
retries and expiry, including reboot and disconnection handling. The
post-enrollment fetch is not persisted across a reboot. A fetch that cannot be
queued remains pending, but a failed HTTP fetch is not automatically retried;
subsequent delivery depends on the heartbeat.

## Dashboard

Provide a timezone selector, 12/24-hour and date-format selectors, day and
night brightness controls, and a local-time night schedule. Provide a Wi-Fi
form that warns about temporary disconnection and never redisplays a saved
password. Validate inputs for immediate feedback, while the server performs
authoritative validation. Show delivery/application state only when supported
by the result protocol. Do not expose the old NVS reset action; device release
must use its separate authorization and acknowledgment protocol.
