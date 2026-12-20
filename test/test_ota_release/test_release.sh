#!/usr/bin/env bash
set -euo pipefail

source_script="$(cd "$(dirname "$0")/../../scripts" && pwd)/release-ota.sh"
test_dir="$(mktemp -d)"
if command -v shasum >/dev/null 2>&1; then
    device_key="$(printf '%s' test-device | shasum -a 256 | awk '{print $1}')"
else
    device_key="$(printf '%s' test-device | sha256sum | awk '{print $1}')"
fi
release_dir="$test_dir/ota-releases/$device_key"
cleanup() {
    rm -f "$test_dir/firmware/scripts/release-ota.sh" \
        "$test_dir/firmware/secrets/config.h" \
        "$test_dir/firmware/.pio/build/esp32-c3/firmware.bin" \
        "$test_dir/bin/pio" "$release_dir/2.bin" "$release_dir/3.bin" "$release_dir/4.bin" \
        "$release_dir/version.txt"
    rmdir "$test_dir/firmware/.pio/build/esp32-c3" "$test_dir/firmware/.pio/build" \
        "$test_dir/firmware/.pio" "$test_dir/firmware/scripts" \
        "$test_dir/firmware/secrets" "$test_dir/firmware" "$test_dir/bin" \
        "$release_dir" "$test_dir/ota-releases" "$test_dir" 2>/dev/null || true
}
trap cleanup EXIT

mkdir -p "$test_dir/firmware/scripts" "$test_dir/firmware/secrets" "$test_dir/bin"
cp "$source_script" "$test_dir/firmware/scripts/release-ota.sh"
cat > "$test_dir/firmware/secrets/config.h" <<'EOF'
#define OTA_AUTHENTICATED 1
inline constexpr const char* API_DEVICE_ID = "test-device";
inline constexpr const char* OTA_MANIFEST_URL = "https://example.com/api/v1/ota/manifest";
inline constexpr const char* OTA_CA_CERT = "test-ca";
inline constexpr const char* API_DEVICE_TOKEN = "test-token";
inline constexpr const int OTA_FIRMWARE_VERSION = 1; // release version
EOF
cat > "$test_dir/bin/pio" <<'EOF'
#!/usr/bin/env bash
set -euo pipefail
[[ "${FAKE_PIO_FAIL:-0}" == 0 ]] || exit 1
[[ "$1" == run && "$2" == -d && "$4" == -e && "$5" == esp32-c3 ]]
if [[ "${FAKE_PIO_CHANGE:-0}" == 1 ]]; then
    printf '// edited during build\n' >> "$3/secrets/config.h"
fi
version="$(sed -nE -e 's/.*OTA_FIRMWARE_VERSION[[:space:]]*=[[:space:]]*([0-9]+);.*/\1/p' \
    -e 's/^#define OTA_FIRMWARE_VERSION[[:space:]]+([0-9]+).*$/\1/p' "$3/secrets/config.h")"
mkdir -p "$3/.pio/build/esp32-c3"
printf 'firmware-%s' "$version" > "$3/.pio/build/esp32-c3/firmware.bin"
EOF
chmod +x "$test_dir/bin/pio"
export PATH="$test_dir/bin:$PATH"
script="$test_dir/firmware/scripts/release-ota.sh"

bash "$script" 2
[[ "$(cat "$release_dir/2.bin")" == firmware-2 ]]
[[ "$(cat "$release_dir/version.txt")" == 2 ]]
grep -q 'OTA_FIRMWARE_VERSION = 2; // release version' "$test_dir/firmware/secrets/config.h"

if bash "$script" 2; then
    echo "Existing version was accepted" >&2
    exit 1
fi
if bash "$script" 01; then
    echo "Noncanonical version was accepted" >&2
    exit 1
fi
if bash "$script" 4294967296; then
    echo "Out-of-range version was accepted" >&2
    exit 1
fi
if bash "$script" 4294967295; then
    echo "Version outside the configured int range was accepted" >&2
    exit 1
fi
if FAKE_PIO_CHANGE=1 bash "$script" 3; then
    echo "Changed configuration was published" >&2
    exit 1
fi
[[ "$(cat "$release_dir/version.txt")" == 2 && ! -e "$release_dir/3.bin" ]]
if FAKE_PIO_FAIL=1 bash "$script" 3; then
    echo "Failed build was published" >&2
    exit 1
fi
[[ "$(cat "$release_dir/version.txt")" == 2 && ! -e "$release_dir/3.bin" ]]
[[ ! -e "$test_dir/firmware/.ota-release.lock" ]]
grep -q 'OTA_FIRMWARE_VERSION = 3;' "$test_dir/firmware/secrets/config.h"

bash "$script" 3
[[ "$(cat "$release_dir/3.bin")" == firmware-3 ]]
[[ "$(cat "$release_dir/version.txt")" == 3 ]]
[[ "$(cat "$release_dir/2.bin")" == firmware-2 ]]

cat > "$test_dir/firmware/secrets/config.h" <<'EOF'
#define OTA_AUTHENTICATED 1
#define API_DEVICE_ID "test-device"
#define OTA_MANIFEST_URL "https://example.com/api/v1/ota/manifest"
#define OTA_CA_CERT "test-ca"
#define API_DEVICE_TOKEN "test-token"
#define OTA_FIRMWARE_VERSION 3
EOF
bash "$script" 4
[[ "$(cat "$release_dir/4.bin")" == firmware-4 ]]
[[ "$(cat "$release_dir/version.txt")" == 4 ]]
grep -q '^#define OTA_FIRMWARE_VERSION 4$' "$test_dir/firmware/secrets/config.h"
