# rocket-tracker-firmware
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
