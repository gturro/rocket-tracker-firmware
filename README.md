# rocket-tracker-firmware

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