#ifndef CRYPTO_SERVICE_H
#define CRYPTO_SERVICE_H

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

// AES CBC Block Size is always 16 bytes (128 bits)
#define AES_BLOCK_SIZE 16
#define HMAC_SHA256_SIZE 32

/**
 * @brief Initializes the service and loads the eFuse key into RAM (securely).
 * @return ESP_OK on success, or an error code otherwise.
 */
esp_err_t crypto_init(void);

/**
 * @brief Generates a cryptographically secure random Initialization Vector
 * (IV).
 * @param iv_out [Output] Buffer of at least 16 bytes (AES_BLOCK_SIZE) to
 * receive the IV.
 */
void crypto_generate_iv(uint8_t* iv_out);

/**
 * @brief Encrypts data using AES-256-CBC with PKCS#7 Padding.
 * @param iv [Input] Initialization Vector of 16 bytes (must be random).
 * @param input [Input] Plaintext data (password, etc.).
 * @param input_len [Input] Length of the plaintext data.
 * @param output [Output] Buffer to receive the encrypted data.
 * @param output_cap [Input] Maximum capacity of the output buffer.
 * @return int Total size of encrypted bytes (including padding) or -1 on error.
 */
int crypto_aes_encrypt(const uint8_t* iv,
                       const uint8_t* input,
                       size_t input_len,
                       uint8_t* output,
                       size_t output_cap);

/**
 * @brief Decrypts data using AES-256-CBC and removes PKCS#7 Padding.
 * @param iv [Input] The same IV used during encryption.
 * @param input [Input] Encrypted data (ciphertext).
 * @param input_len [Input] Length of the encrypted data.
 * @param output [Output] Buffer to receive the plaintext (will be
 * null-terminated).
 * @return int Length of the original message or -1 on error.
 */
int crypto_aes_decrypt(const uint8_t* iv,
                       const uint8_t* input,
                       size_t input_len,
                       uint8_t* output);

/**
 * @brief Generates an HMAC-SHA256 signature using the eFuse key.
 * @param message [Input] Data to be signed (e.g., a log line).
 * @param message_len [Input] Length of the message.
 * @param mac_out [Output] Buffer of exactly 32 bytes to receive the hash.
 */
void crypto_hmac_sha256(const uint8_t* message,
                        size_t message_len,
                        uint8_t* mac_out);

// Helpers for Hex conversion (useful for JSON and CSV storage)
void crypto_bytes_to_hex(const uint8_t* src, size_t len, char* dst);
void crypto_hex_to_bytes(const char* src, uint8_t* dst);

#endif