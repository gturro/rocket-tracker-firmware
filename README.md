# rocket-tracker-firmware

## Modular display development

The new display subsystem is under development and is excluded from the
default firmware. The current OLED screens continue to use the existing
display manager. The `display-check` PlatformIO environment builds the new
code independently as an OLED hardware test.

### OLED hardware check

Uploading `display-check` replaces the tracker firmware on the board, so a
spare board is preferable. Do not erase the whole flash, which would also
remove saved settings. It expects the SH1106 at address `0x3C` with SDA on
GPIO 6 and SCL on GPIO 9.

```text
pio run -e display-check -t upload
pio device monitor -b 115200
```

Four patterns rotate every five seconds, and the serial monitor describes what
each should look like: orientation markers, page-boundary steps, shapes, and
all pixels on. The pattern set has been confirmed on physical hardware without
mirroring, shifting, wrapping, or page errors. To restore the tracker firmware,
run `pio run -e esp32-c3 -t upload`.

### Rendering architecture

The new stack is isolated under `src\display` and `src\modes`. Dependency
direction is mode -> UI -> text/graphics/primitive renderers -> framebuffer.
The OLED driver is only used at the presentation boundary. Modes receive cached
fixtures and monotonic timestamps; they never access Wire, the framebuffer, or
network services.

The UI provides a safe 4 px horizontal and 3 px vertical margin, shared
header/footer regions, text, icons, statuses and progress bars, plus standard,
metric, and notification layouts. Available isolated modes are Clock, Weather,
Rocket Tracker, Countdown/Stopwatch, and Notifications. Rocket Tracker here is
a cached-data preview only; the existing application has not been migrated.

The frame uses 128x64 vertical pages: each byte holds eight pixels in one
column, with the top pixel in bit 0. Bitmap rows are byte-aligned with the
leftmost pixel in bit 7. The original 5x7 font and icon bitmaps are part of
this repository; no third-party asset is copied or required.

### Host tests

The focused tests can be built independently with a C++17 compiler:

```text
g++ -std=c++17 -I src test\test_modular_framebuffer\test_framebuffer.cpp src\display\driver\framebuffer.cpp -o framebuffer-test
g++ -std=c++17 -I src test\test_modular_renderer\test_renderer.cpp src\display\driver\framebuffer.cpp src\display\renderer\renderer.cpp -o renderer-test
g++ -std=c++17 -I src test\test_modular_graphics\test_graphics.cpp src\display\driver\framebuffer.cpp src\display\renderer\renderer.cpp src\display\renderer\graphics_renderer.cpp -o graphics-test
g++ -std=c++17 -I src test\test_modular_oled\test_oled.cpp src\display\driver\framebuffer.cpp src\display\driver\oled_driver.cpp -o oled-test
g++ -std=c++17 -I src -I test\test_modular_wire\fakes test\test_modular_wire\test_wire_transport.cpp src\display\driver\wire_transport.cpp -o wire-test
```

The `test_modular_text`, `test_modular_ui`, and `test_modular_modes` tests use
the same source hierarchy for text/layout, timer, mode selection, and
notification queue verification. Run the resulting executables to perform the
tests. The tests report failures with assertions and allocate no display
buffers on the heap.

### Browser simulator

The browser simulator compiles the same framebuffer, renderers, UI, assets and
modes used by firmware to WebAssembly. Build it with an activated Emscripten
SDK:

```text
.\simulator\build.ps1
```

If Emscripten is unavailable but Docker is installed, build with the pinned
SDK image instead:

```text
.\simulator\build-docker.ps1
```

Serve `simulator\dist` over HTTP, for example with
`python -m http.server 8080 --directory simulator\dist`, then open
`http://localhost:8080`. The page provides mode and fixture selection, timer
controls, and a four-entry notification queue. It draws the exact 128x64
vertical-page framebuffer with nearest-neighbor canvas scaling.

`simulator\verify-fixtures.js` prints framebuffer hashes for the six mode
fixtures. Build `simulator\src\native_fixture.cpp` against the same shared
sources to compare against them; native and WebAssembly hashes are required to
match.

## Wi-Fi setup

On first boot, connect to the device's `ESP32-Setup-XXXXXX` Wi-Fi network
using password `setup1234`. The OLED shows the network name and portal address
(normally `192.168.4.1`). Open that address in a browser if the setup page
does not appear automatically. Select a scanned network or enter its name
manually, then submit its password; leave the password blank for an open network.

The device keeps one network in NVS and saves new credentials only after a
successful connection. If the saved network cannot connect within 15 seconds,
including after a disconnect, the setup portal opens. While it is open, the
device retries the saved network every 60 seconds; the portal closes if it
reconnects. Wi-Fi scanning and retries may briefly interrupt setup clients.
Failed submissions do not replace the saved credentials.

The setup password is shared by all devices and is not secret. Anyone nearby
can access the portal while it is active.

Remote configuration supports display timezone, time/date formats, brightness,
scheduled night brightness and Wi-Fi network changes. A new Wi-Fi network is
saved only after a successful connection; on failure the previous network is
retried, followed by the setup portal if it cannot reconnect. See
[remote configuration requirements](remote-configuration-requirements.md)
for the server and dashboard contract and current limitations.

## Device enrollment

An un-enrolled device starts enrollment only after Wi-Fi provisioning and
clock synchronization. It keeps Wi-Fi setup higher priority while disconnected.
The OLED shows the server-issued code and the customer enrollment address.

Production images require a registered P-256 factory key pair provisioned into
the `factory` NVS namespace, plus a matching public key and factory
ID registered with the server. The private key is never included in firmware,
returned by enrollment responses, or written to logs.
Register the uncompressed 65-byte SEC1 P-256 public point as unpadded
base64url. Firmware and backend use enrollment protocol 2 with raw 64-byte
ECDSA signatures. Configure `MQTT_SUBSCRIBE_TOPIC` to the topic authorized by
the broker; it is not supplied in the credential-delivery response.
Set `ENROLLMENT_BASE_URL` to the HTTPS backend URL ending in
`/api/v1/enrollment` (without a trailing slash), and `ENROLLMENT_SITE_URL` to
the customer-facing address displayed on the device.
Protection of that namespace and reset survival require hardware-specific
provisioning and verification; the namespace alone is not a protected partition.

The device durably stores a 256-bit enrollment verifier before requesting
enrollment. Pending, credential-delivery, and acknowledged active states are
stored in one versioned NVS record. The API, MQTT, and OTA services remain
disabled until the server-confirmed active state is durable. Enrollment is not
yet validated end to end; see [firmware enrollment plan](firmware-enrollment-plan.md).

## Remote device release

An owner can request release of their device, and an administrator can request
release of any eligible device. The backend must enable
`DEVICE_RELEASE_ENABLED` and enrollment. On the next heartbeat, the device
stores the release ID in place of its API and MQTT credentials and restarts.
It preserves Wi-Fi, display settings, and factory identity; this is not a full
factory reset. It then proves its factory identity to acknowledge the release.
The release remains pending across restarts and network or broker failures;
after acknowledgment, the device starts a new enrollment with a new verifier.
Until acknowledgment succeeds, authenticated services remain disabled.
Replacing the NVS record removes the credentials logically, but does not
guarantee physical erasure of older flash pages; provision and protect storage
according to the device's security requirements.