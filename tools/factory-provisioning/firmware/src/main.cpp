#include "FactoryIdentity.h"

#include <Arduino.h>
#include <Preferences.h>
#include <bootloader_random.h>
#include <mbedtls/base64.h>
#include <mbedtls/platform_util.h>
#include <psa/crypto.h>
#include <cstring>

namespace {
constexpr char kNamespace[] = "factory";
constexpr char kIdKey[] = "id";
constexpr char kPrivateKey[] = "private-key";
constexpr size_t kPrivateKeySize = 32;

bool validId(const char* id) {
    const size_t length = strnlen(id, 129);
    if (length == 0 || length > 128) return false;
    for (size_t i = 0; i < length; ++i) {
        const char c = id[i];
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
              (c >= '0' && c <= '9') || c == '-' || c == '_' || c == '.'))
            return false;
    }
    return true;
}

bool encodeBase64Url(const uint8_t* input, size_t length, char* output, size_t capacity) {
    size_t written = 0;
    if (mbedtls_base64_encode(reinterpret_cast<unsigned char*>(output), capacity,
                              &written, input, length) != 0) return false;
    while (written > 0 && output[written - 1] == '=') --written;
    output[written] = '\0';
    for (size_t i = 0; i < written; ++i) {
        if (output[i] == '+') output[i] = '-';
        else if (output[i] == '/') output[i] = '_';
    }
    return true;
}

psa_key_attributes_t keyAttributes() {
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_type(&attributes, PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attributes, 256);
    psa_set_key_algorithm(&attributes, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_EXPORT | PSA_KEY_USAGE_SIGN_HASH);
    return attributes;
}

bool storedPublicKey(Preferences& preferences, char* output, size_t capacity) {
    uint8_t privateKey[kPrivateKeySize] = {};
    unsigned char publicKey[65] = {};
    size_t publicKeyLength = 0;
    psa_key_id_t key = 0;
    psa_key_attributes_t attributes = keyAttributes();
    bool ok = preferences.getBytesLength(kPrivateKey) == sizeof(privateKey) &&
              preferences.getBytes(kPrivateKey, privateKey, sizeof(privateKey)) == sizeof(privateKey) &&
              psa_crypto_init() == PSA_SUCCESS &&
              psa_import_key(&attributes, privateKey, sizeof(privateKey), &key) == PSA_SUCCESS;
    mbedtls_platform_zeroize(privateKey, sizeof(privateKey));
    psa_reset_key_attributes(&attributes);
    if (ok) {
        ok = psa_export_public_key(key, publicKey, sizeof(publicKey), &publicKeyLength) == PSA_SUCCESS &&
             publicKeyLength == sizeof(publicKey) && publicKey[0] == 4 &&
             encodeBase64Url(publicKey, publicKeyLength, output, capacity);
        if (psa_destroy_key(key) != PSA_SUCCESS) ok = false;
    }
    return ok;
}

void status() {
    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) {
        Serial.println("ERR storage");
        return;
    }
    const bool hasId = preferences.isKey(kIdKey);
    const bool hasKey = preferences.isKey(kPrivateKey);
    if (!hasId && !hasKey) {
        preferences.end();
        Serial.println("OK EMPTY");
        return;
    }
    char id[129] = {};
    char publicKey[90] = {};
    const bool valid = hasId && hasKey &&
        preferences.getString(kIdKey, id, sizeof(id)) > 0 && validId(id) &&
        storedPublicKey(preferences, publicKey, sizeof(publicKey));
    preferences.end();
    if (!valid) {
        Serial.println("ERR invalid-identity");
        return;
    }
    Serial.printf("OK PRESENT %s %s\n", id, publicKey);
}

void initialize(const char* id) {
    if (!validId(id)) {
        Serial.println("ERR invalid-id");
        return;
    }
    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) {
        Serial.println("ERR storage");
        return;
    }
    if (preferences.isKey(kIdKey) || preferences.isKey(kPrivateKey)) {
        preferences.end();
        Serial.println("ERR identity-exists");
        return;
    }

    uint8_t privateKey[kPrivateKeySize] = {};
    size_t keyLength = 0;
    psa_key_id_t key = 0;
    psa_key_attributes_t attributes = keyAttributes();
    bool generated = psa_crypto_init() == PSA_SUCCESS &&
        psa_generate_key(&attributes, &key) == PSA_SUCCESS;
    psa_reset_key_attributes(&attributes);
    if (generated) {
        generated = psa_export_key(key, privateKey, sizeof(privateKey), &keyLength) == PSA_SUCCESS &&
                    keyLength == sizeof(privateKey);
        if (psa_destroy_key(key) != PSA_SUCCESS) generated = false;
    }
    if (!generated) {
        mbedtls_platform_zeroize(privateKey, sizeof(privateKey));
        preferences.end();
        Serial.println("ERR key-generation");
        return;
    }
    const bool keyStored = preferences.putBytes(kPrivateKey, privateKey, sizeof(privateKey)) == sizeof(privateKey);
    mbedtls_platform_zeroize(privateKey, sizeof(privateKey));
    const bool idStored = keyStored && preferences.putString(kIdKey, id) == strlen(id);
    preferences.end();
    if (!keyStored || !idStored) {
        Serial.println("ERR storage-incomplete");
        return;
    }
    status();
}

void prove(const char* nonce) {
    if (strlen(nonce) != 64) {
        Serial.println("ERR invalid-challenge");
        return;
    }
    for (size_t i = 0; i < 64; ++i) {
        if (!((nonce[i] >= '0' && nonce[i] <= '9') ||
              (nonce[i] >= 'a' && nonce[i] <= 'f'))) {
            Serial.println("ERR invalid-challenge");
            return;
        }
    }
    FactoryIdentity identity;
    if (!identity.load() || !validId(identity.factoryId())) {
        Serial.println("ERR invalid-identity");
        return;
    }
    const String message = String("factory-provision-v1\n") + identity.factoryId() + "\n" + nonce;
    char proof[90] = {};
    if (!identity.sign(reinterpret_cast<const uint8_t*>(message.c_str()), message.length(),
                       proof, sizeof(proof))) {
        Serial.println("ERR signing");
        return;
    }
    Serial.printf("OK PROOF %s\n", proof);
}

void handleCommand(char* command) {
    if (strcmp(command, "STATUS") == 0) status();
    else if (strncmp(command, "INIT ", 5) == 0) initialize(command + 5);
    else if (strncmp(command, "PROVE ", 6) == 0) prove(command + 6);
    else Serial.println("ERR command");
}
}

void setup() {
    bootloader_random_enable();
    Serial.begin(115200);
}

void loop() {
    static char command[192] = {};
    static size_t length = 0;
    static bool overflow = false;
    while (Serial.available() > 0) {
        const char c = static_cast<char>(Serial.read());
        if (c == '\r') continue;
        if (c == '\n') {
            command[length] = '\0';
            if (overflow) Serial.println("ERR command-too-long");
            else handleCommand(command);
            length = 0;
            overflow = false;
        } else if (length + 1 < sizeof(command)) {
            command[length++] = c;
        } else {
            overflow = true;
        }
    }
}
