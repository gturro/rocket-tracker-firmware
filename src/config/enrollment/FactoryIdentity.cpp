#include "FactoryIdentity.h"

#include <Preferences.h>
#include <esp_random.h>
#include <mbedtls/base64.h>
#include <psa/crypto.h>
#include <cstring>

namespace {
constexpr char kNamespace[] = "factory";
constexpr char kFactoryIdKey[] = "id";
constexpr char kPrivateKeyKey[] = "private-key";

size_t base64UrlEncode(const unsigned char* input, size_t length,
                       char* output, size_t capacity) {
    size_t encodedLength = 0;
    if (mbedtls_base64_encode(reinterpret_cast<unsigned char*>(output), capacity,
                              &encodedLength, input, length) != 0) return 0;
    char* end = output + encodedLength;
    while (end > output && end[-1] == '=') --end;
    *end = '\0';
    for (char* p = output; p < end; ++p) {
        if (*p == '+') *p = '-';
        else if (*p == '/') *p = '_';
    }
    return static_cast<size_t>(end - output);
}
}

bool FactoryIdentity::load() {
    available_ = false;
    factoryId_[0] = '\0';
    std::memset(privateKey_, 0, sizeof(privateKey_));
    Preferences preferences;
    if (!preferences.begin(kNamespace, false)) return false;
    const bool idPresent = preferences.isKey(kFactoryIdKey);
    const bool keyPresent = preferences.isKey(kPrivateKeyKey);
    const size_t idLength = preferences.getString(kFactoryIdKey, factoryId_, sizeof(factoryId_));
    const size_t keyLength = preferences.getBytesLength(kPrivateKeyKey);
    const bool keyRead = keyPresent &&
        keyLength == sizeof(privateKey_) &&
        preferences.getBytes(kPrivateKeyKey, privateKey_, sizeof(privateKey_)) == sizeof(privateKey_);
    preferences.end();
    if (!idPresent || idLength == 0 || idLength >= sizeof(factoryId_) ||
        keyRead == false) return false;
    for (const char* p = factoryId_; *p != '\0'; ++p) {
        if (static_cast<unsigned char>(*p) < 33 ||
            static_cast<unsigned char>(*p) > 126) return false;
    }
    bool allZero = true;
    for (uint8_t byte : privateKey_) allZero &= byte == 0;
    if (allZero) return false;
    available_ = true;
    return true;
}

bool FactoryIdentity::sign(const uint8_t* message, size_t messageLength,
                           char* proof, size_t proofCapacity) const {
    if (!available_ || message == nullptr || messageLength == 0 ||
        proof == nullptr || proofCapacity < 2) return false;

    unsigned char digest[32] = {};
    psa_status_t cryptoStatus = psa_crypto_init();
    if (cryptoStatus != PSA_SUCCESS) return false;
    psa_hash_operation_t hashOperation = PSA_HASH_OPERATION_INIT;
    size_t digestLength = 0;
    cryptoStatus = psa_hash_setup(&hashOperation, PSA_ALG_SHA_256);
    if (cryptoStatus == PSA_SUCCESS)
        cryptoStatus = psa_hash_update(&hashOperation, message, messageLength);
    if (cryptoStatus == PSA_SUCCESS)
        cryptoStatus = psa_hash_finish(&hashOperation, digest,
                                       sizeof(digest), &digestLength);
    if (cryptoStatus != PSA_SUCCESS || digestLength != sizeof(digest)) return false;
    psa_key_attributes_t attributes = PSA_KEY_ATTRIBUTES_INIT;
    psa_set_key_usage_flags(&attributes, PSA_KEY_USAGE_SIGN_HASH);
    psa_set_key_algorithm(&attributes, PSA_ALG_ECDSA(PSA_ALG_SHA_256));
    psa_set_key_type(&attributes,
                     PSA_KEY_TYPE_ECC_KEY_PAIR(PSA_ECC_FAMILY_SECP_R1));
    psa_set_key_bits(&attributes, 256);
    psa_key_id_t keyId = 0;
    cryptoStatus = psa_import_key(&attributes, privateKey_, sizeof(privateKey_),
                                  &keyId);
    psa_reset_key_attributes(&attributes);
    if (cryptoStatus != PSA_SUCCESS) return false;

    unsigned char signature[64] = {};
    size_t signatureLength = 0;
    cryptoStatus = psa_sign_hash(keyId, PSA_ALG_ECDSA(PSA_ALG_SHA_256),
                                 digest, sizeof(digest),
                                 signature, sizeof(signature), &signatureLength);
    psa_destroy_key(keyId);
    if (cryptoStatus != PSA_SUCCESS || signatureLength != sizeof(signature)) return false;
    return base64UrlEncode(signature, signatureLength, proof, proofCapacity) != 0;
}
