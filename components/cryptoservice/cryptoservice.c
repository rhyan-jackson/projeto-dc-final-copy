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

// Internal definitions
#define AES_KEY_BIT_SIZE 256
#define AES_KEY_BYTES (AES_KEY_BIT_SIZE / 8)

// Static variable to hold the key in RAM after reading from eFuse
static uint8_t s_efuse_key[AES_KEY_BYTES] = {0};
static bool s_key_loaded = false;

// Select the correct block according to your Lab PDF (BLOCK_KEY5)
#define MY_EFUSE_BLOCK EFUSE_BLK_KEY5

esp_err_t crypto_init(void) {
    if (s_key_loaded) return ESP_OK;

    ESP_LOGI(TAG, "Reading key from eFuse (BLOCK_KEY5)...");

    // Read the key from hardware
    esp_err_t err =
        esp_efuse_read_block(MY_EFUSE_BLOCK, s_efuse_key, 0, AES_KEY_BIT_SIZE);

    if (err == ESP_OK) {
        // Simple check: if the key is all zeros, it might not have been burned
        // yet
        bool is_empty = true;
        for (int i = 0; i < AES_KEY_BYTES; i++) {
            if (s_efuse_key[i] != 0) is_empty = false;
        }
        if (is_empty) {
            ESP_LOGW(TAG,
                     "WARNING: The key read from eFuse is all ZERO. Check if "
                     "it was burned correctly.");
        }
        s_key_loaded = true;
    } else {
        ESP_LOGE(TAG, "Failed to read eFuse: %s", esp_err_to_name(err));
    }
    return err;
}

void crypto_generate_iv(uint8_t* iv_out) {
    // Fill the buffer with hardware-generated random numbers
    // AES CBC IV size is always 16 bytes
    esp_fill_random(iv_out, AES_BLOCK_SIZE);
}

int crypto_aes_encrypt(const uint8_t* iv,
                       const uint8_t* input,
                       size_t input_len,
                       uint8_t* output,
                       size_t output_cap) {
    if (!s_key_loaded) crypto_init();

    mbedtls_aes_context aes;
    unsigned char iv_temp[AES_BLOCK_SIZE];

    // PKCS#7 Padding Calculation
    uint8_t padding_len = AES_BLOCK_SIZE - (input_len % AES_BLOCK_SIZE);
    size_t padded_len = input_len + padding_len;

    if (padded_len > output_cap) {
        ESP_LOGE(TAG, "Output buffer too small for encryption");
        return -1;
    }

    // Copy input to output buffer
    memcpy(output, input, input_len);
    // Apply padding bytes (value equals the number of padding bytes)
    for (size_t i = 0; i < padding_len; i++) {
        output[input_len + i] = padding_len;
    }

    mbedtls_aes_init(&aes);
    mbedtls_aes_setkey_enc(&aes, s_efuse_key, AES_KEY_BIT_SIZE);
    memcpy(iv_temp, iv, AES_BLOCK_SIZE);  // Preserve the original IV

    // Encrypt in-place within the output buffer
    mbedtls_aes_crypt_cbc(
        &aes, MBEDTLS_AES_ENCRYPT, padded_len, iv_temp, output, output);

    mbedtls_aes_free(&aes);
    return padded_len;
}

int crypto_aes_decrypt(const uint8_t* iv,
                       const uint8_t* input,
                       size_t input_len,
                       uint8_t* output) {
    if (!s_key_loaded) crypto_init();

    if (input_len % AES_BLOCK_SIZE != 0) {
        ESP_LOGE(TAG,
                 "Invalid ciphertext length (not a multiple of block size)");
        return -1;
    }

    mbedtls_aes_context aes;
    unsigned char iv_temp[AES_BLOCK_SIZE];

    mbedtls_aes_init(&aes);
    mbedtls_aes_setkey_dec(&aes, s_efuse_key, AES_KEY_BIT_SIZE);
    memcpy(iv_temp, iv, AES_BLOCK_SIZE);

    mbedtls_aes_crypt_cbc(
        &aes, MBEDTLS_AES_DECRYPT, input_len, iv_temp, input, output);
    mbedtls_aes_free(&aes);

    // Remove PKCS#7 Padding
    uint8_t padding_val = output[input_len - 1];
    if (padding_val > 0 && padding_val <= AES_BLOCK_SIZE) {
        size_t original_len = input_len - padding_val;
        output[original_len] = '\0';  // Null-terminate to ensure a safe string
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

// --- HEX HELPERS ---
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