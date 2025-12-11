#include "cryptoservice.h"

#include <stdio.h>
#include <string.h>

#include "esp_efuse.h"
#include "esp_efuse_table.h"
#include "esp_log.h"
#include "esp_random.h"
#include "mbedtls/aes.h"
#include "mbedtls/md.h"

static const char* TAG = "CRYPTO";

// Configuration
#define AES_KEY_BIT_SIZE 256
#define AES_KEY_BYTES (AES_KEY_BIT_SIZE / 8)

// Key Storage (RAM)
// We read this from eFuse once at startup to avoid repeated slow hardware
// reads.
static uint8_t s_efuse_key[AES_KEY_BYTES] = {0};
static bool s_key_loaded = false;

// Target eFuse Block (Adjust based on your ESP32 model/fuse map)
#define MY_EFUSE_BLOCK EFUSE_BLK_KEY5

/*
 * Reads the secure key from the hardware eFuse block into RAM.
 * This key is never exposed outside this module.
 */
esp_err_t crypto_init(void) {
    if (s_key_loaded) return ESP_OK;

    ESP_LOGI(TAG, "Reading key from eFuse (BLOCK_KEY5)...");

    esp_err_t err =
        esp_efuse_read_block(MY_EFUSE_BLOCK, s_efuse_key, 0, AES_KEY_BIT_SIZE);

    if (err == ESP_OK) {
        // Sanity Check: Warn if the key is empty (all zeros)
        bool is_empty = true;
        for (int i = 0; i < AES_KEY_BYTES; i++) {
            if (s_efuse_key[i] != 0) is_empty = false;
        }
        if (is_empty) {
            ESP_LOGW(TAG,
                     "WARNING: eFuse key is empty (all zeros). Encryption will "
                     "be insecure.");
        }
        s_key_loaded = true;
    } else {
        ESP_LOGE(TAG, "Failed to read eFuse: %s", esp_err_to_name(err));
    }
    return err;
}

void crypto_generate_iv(uint8_t* iv_out) {
    // Hardware RNG is preferred for IV generation
    esp_fill_random(iv_out, AES_BLOCK_SIZE);
}

/*
 * Encrypts payload using AES-256-CBC.
 * Handles PKCS#7 padding manually to ensure compatibility with standard tools.
 */
int crypto_aes_encrypt(const uint8_t* iv,
                       const uint8_t* input,
                       size_t input_len,
                       uint8_t* output,
                       size_t output_cap) {
    if (!s_key_loaded) crypto_init();

    mbedtls_aes_context aes;
    unsigned char iv_temp[AES_BLOCK_SIZE];

    // 1. Calculate Padding (PKCS#7)
    // The value of the padding bytes is equal to the number of padding bytes
    // added.
    uint8_t padding_len = AES_BLOCK_SIZE - (input_len % AES_BLOCK_SIZE);
    size_t padded_len = input_len + padding_len;

    if (padded_len > output_cap) {
        ESP_LOGE(TAG, "Output buffer too small for encryption");
        return -1;
    }

    // 2. Prepare Buffer
    memcpy(output, input, input_len);
    for (size_t i = 0; i < padding_len; i++) {
        output[input_len + i] = padding_len;
    }

    // 3. Encrypt
    mbedtls_aes_init(&aes);
    mbedtls_aes_setkey_enc(&aes, s_efuse_key, AES_KEY_BIT_SIZE);

    // IV is modified by the CBC function, so we use a copy
    memcpy(iv_temp, iv, AES_BLOCK_SIZE);

    mbedtls_aes_crypt_cbc(
        &aes, MBEDTLS_AES_ENCRYPT, padded_len, iv_temp, output, output);

    mbedtls_aes_free(&aes);
    return padded_len;
}

/*
 * Decrypts payload using AES-256-CBC.
 * Validates and removes PKCS#7 padding.
 */
int crypto_aes_decrypt(const uint8_t* iv,
                       const uint8_t* input,
                       size_t input_len,
                       uint8_t* output) {
    if (!s_key_loaded) crypto_init();

    if (input_len % AES_BLOCK_SIZE != 0) {
        ESP_LOGE(TAG, "Invalid ciphertext length (must be multiple of 16)");
        return -1;
    }

    mbedtls_aes_context aes;
    unsigned char iv_temp[AES_BLOCK_SIZE];

    // 1. Decrypt
    mbedtls_aes_init(&aes);
    mbedtls_aes_setkey_dec(&aes, s_efuse_key, AES_KEY_BIT_SIZE);
    memcpy(iv_temp, iv, AES_BLOCK_SIZE);

    mbedtls_aes_crypt_cbc(
        &aes, MBEDTLS_AES_DECRYPT, input_len, iv_temp, input, output);
    mbedtls_aes_free(&aes);

    // 2. Remove Padding
    uint8_t padding_val = output[input_len - 1];

    // Sanity check on padding value
    if (padding_val > 0 && padding_val <= AES_BLOCK_SIZE) {
        size_t original_len = input_len - padding_val;
        output[original_len] = '\0';  // Null-terminate for string safety
        return original_len;
    }

    ESP_LOGE(TAG, "Invalid padding detected during decryption");
    return -1;
}

void crypto_hmac_sha256(const uint8_t* message,
                        size_t message_len,
                        uint8_t* mac_out) {
    if (!s_key_loaded) crypto_init();

    const mbedtls_md_info_t* md_info =
        mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
    if (md_info) {
        mbedtls_md_hmac(
            md_info, s_efuse_key, AES_KEY_BYTES, message, message_len, mac_out);
    } else {
        ESP_LOGE(TAG, "Failed to initialize HMAC context");
    }
}

// --- Hex Helpers ---

void crypto_bytes_to_hex(const uint8_t* src, size_t len, char* dst) {
    for (size_t i = 0; i < len; i++) {
        sprintf(dst + (i * 2), "%02x", src[i]);
    }
    dst[len * 2] = '\0';
}

void crypto_hex_to_bytes(const char* src, uint8_t* dst) {
    while (*src && src[1]) {
        sscanf(src, "%02hhx", dst);
        src += 2;
        dst++;
    }
}