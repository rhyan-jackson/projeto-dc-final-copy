#ifndef CRYPTO_SERVICE_H
#define CRYPTO_SERVICE_H

#include <stddef.h>
#include <stdint.h>

#include "esp_err.h"

// Constants
#define AES_BLOCK_SIZE 16
#define HMAC_SHA256_SIZE 32

/**
 * @brief Initializes the cryptographic service.
 *
 * Securely loads the AES-256 key from the specific eFuse block (BLOCK_KEY5)
 * into RAM. This function should be called once at startup.
 *
 * @return esp_err_t ESP_OK on success, or an error code if the eFuse read
 * fails.
 */
esp_err_t crypto_init(void);

/**
 * @brief Generates a cryptographically secure random Initialization Vector
 * (IV).
 *
 * Uses the hardware Random Number Generator (RNG) to fill the buffer.
 *
 * @param[out] iv_out Buffer of at least 16 bytes (AES_BLOCK_SIZE) to receive
 * the IV.
 */
void crypto_generate_iv(uint8_t* iv_out);

/**
 * @brief Encrypts data using AES-256-CBC with PKCS#7 Padding.
 *
 * Encrypts the input buffer using the loaded eFuse key and the provided IV.
 * Automatically adds PKCS#7 padding to align with the block size.
 *
 * @param[in]  iv          Initialization Vector of 16 bytes (must be
 * random/unique).
 * @param[in]  input       Plaintext data to encrypt.
 * @param[in]  input_len   Length of the plaintext data in bytes.
 * @param[out] output      Buffer to receive the encrypted data (ciphertext).
 * @param[in]  output_cap  Maximum capacity of the output buffer (should be
 * input_len + 16).
 *
 * @return int Total size of encrypted bytes (including padding), or -1 on
 * error.
 */
int crypto_aes_encrypt(const uint8_t* iv,
                       const uint8_t* input,
                       size_t input_len,
                       uint8_t* output,
                       size_t output_cap);

/**
 * @brief Decrypts data using AES-256-CBC and removes PKCS#7 Padding.
 *
 * Decrypts the input buffer using the loaded eFuse key.
 *
 * @param[in]  iv          The same IV used during encryption.
 * @param[in]  input       Encrypted data (ciphertext).
 * @param[in]  input_len   Length of the encrypted data in bytes (must be
 * multiple of 16).
 * @param[out] output      Buffer to receive the plaintext (will be
 * null-terminated).
 *
 * @return int Length of the original message (padding removed), or -1 on error.
 */
int crypto_aes_decrypt(const uint8_t* iv,
                       const uint8_t* input,
                       size_t input_len,
                       uint8_t* output);

/**
 * @brief Generates an HMAC-SHA256 signature using the eFuse key.
 *
 * Creates a keyed-hash message authentication code (HMAC) to verify data
 * integrity and authenticity. Useful for signing log lines.
 *
 * @param[in]  message     Data to be signed.
 * @param[in]  message_len Length of the message in bytes.
 * @param[out] mac_out     Buffer of exactly 32 bytes to receive the hash.
 */
void crypto_hmac_sha256(const uint8_t* message,
                        size_t message_len,
                        uint8_t* mac_out);

// --- Helpers ---

/**
 * @brief Converts a byte array to a hex string.
 * @param[in]  src Source byte array.
 * @param[in]  len Length of the source array.
 * @param[out] dst Destination string buffer (size must be len*2 + 1).
 */
void crypto_bytes_to_hex(const uint8_t* src, size_t len, char* dst);

/**
 * @brief Converts a hex string to a byte array.
 * @param[in]  src Null-terminated hex string.
 * @param[out] dst Destination byte array.
 */
void crypto_hex_to_bytes(const char* src, uint8_t* dst);

#endif