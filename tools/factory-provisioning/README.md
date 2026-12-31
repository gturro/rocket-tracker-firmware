# Factory provisioning

This tool uses temporary ESP32-C3 firmware to generate a P-256 identity on the
device. The private key is never sent over USB or to the backend and is not
stored on the workstation. The CLI verifies a fresh device signature before
registering the factory ID and public key.

## Prerequisites

- Python 3.10 or later and PlatformIO.
- A trusted workstation, an ESP32-C3 connected over USB, and a manufacturing
  administrator bearer token.
- An HTTPS factory registration endpoint that accepts `POST` with
  `factory_id` and `public_key`, where `public_key` is the unpadded base64url
  encoding of a 65-byte uncompressed SEC1 P-256 point. A successful response
  is HTTP 201 with matching `factory_id` and a nonempty `device_id`.
- The backend must enforce unique IDs **and public keys** in its database.
  Verify that the deployed endpoint supports this P-256 contract before use;
  backend changes, enrollment interoperability and deployment readiness are
  independent of this tool.

The CLI generates a random UUID locally because the current endpoint does not
allocate IDs; the backend remains responsible for rejecting duplicates. The
current endpoint does not support a pending/verified provisioning state or lot
metadata. A successful registration is not proof of end-to-end enrollment.

## Procedure

From the repository root in PowerShell:

```powershell
.\tools\factory-provisioning\provision.ps1 -Port COM3 -BackendUrl "https://your-backend.example/api/v1/admin/factory-devices"
```

The script requires the HTTPS factory registration endpoint. It creates or repairs the Python environment, asks for the admin token
(unless `FACTORY_ADMIN_TOKEN` is already set), uploads the provisioning
firmware, registers the device and uploads the normal firmware. It stops at the
first failure, so normal firmware is uploaded only after registration succeeds.

Replace the example backend URL and `COM3` with your endpoint and device port.
Optional parameters are `-CaFile` (a trusted CA bundle), `-PioPath` and `-Resume`. TLS certificate and
hostname verification cannot be disabled. The token is passed through the
environment rather than a command-line argument, but other processes running as
the same user may be able to read it.

The temporary firmware replaces the running application. Both firmware images
must use the same `min_spiffs.csv` partition layout. Normal firmware must be
flashed after provisioning. Verify the actual upload procedure and reset
survival on the hardware before production; do not erase or reformat NVS.
The provisioning firmware enables the ESP32-C3's ADC entropy source because
its Wi-Fi and Bluetooth radios are disabled. Do not combine this firmware
with radio or ADC use.

## Failure and recovery

- The firmware refuses to overwrite an existing or partial factory identity.
  It does not erase the NVS partition, which also contains operational data.
- If initialization succeeds but its response is lost, or registration fails
  before reaching the server, inspect the device and rerun with `-Resume`.
  This reuses the device's existing ID and key, verifies a new proof, and
  attempts registration; it does not generate another key.
- A timeout, malformed response or HTTP 409 can leave registration status
  ambiguous. Reconcile the printed factory ID with the backend before retrying.
  A 409 is never treated as proof that the registered public key matches.
- A partial NVS write is reported as an invalid identity and is not repaired
  automatically. Follow an approved device recovery process; never erase the
  shared NVS partition without explicitly accounting for all of its contents.

The key is exported briefly inside the device to write the format required by
the current firmware. NVS is not a hardware-protected key store: flash
encryption, secure boot, workstation controls, physical access, reset
survival, and manufacturing procedures require separate verification.
Temporary provisioning firmware exposes a serial signing interface; restrict
physical access and replace that firmware immediately after provisioning.
