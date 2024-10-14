| Supported Targets | ESP32-C6 | ESP32-S3 |
| ----------------- | -------- | -------- |

# TEE: Secure Storage

## Overview

- This example demonstrates the ESP-TEE framework's Secure Storage with two workflows:
  - Signing and verification
    - Create and securely store an ECDSA `secp256r1` keypair in a protected memory space i.e. the secure storage partition
    - Sign a message in the TEE (given its digest) using the ECDSA keypair stored in the given slot ID
    - Retrieve the ECDSA public key associated with the private key for the given slot ID
    - Verify the generated signature in the REE
  - Encryption and decryption
    - Generate and securely store an AES-256 key in the secure storage partition
    - Encrypt a message in the TEE using the AES key stored in the given slot ID with the AES-256-GCM algorithm and generate an authentication tag
    - Decrypt the ciphertext using the same AES key and validate the authentication tag
    - Verify that the decrypted message matches the original

### Notes

- This example runs only in unicore mode because flash operations from TEE are not currently supported in dual-core mode.
- Secure Storage currently supports only the `ecdsa-secp256r1-sha256` algorithm for signing and the `aes-256-gcm` algorithm for encryption.

## How to use the example

### Hardware Required

This example can be executed on any development board with a Espressif SOC chip supporting the TEE framework (see Supported Targets table above).

### Configure the project

Before the project configuration and build, be sure to set the correct chip target using `idf.py set-target <chip_name>`.

Open the project configuration menu (`idf.py menuconfig`).

- Configure the secure storage slot ID for storing the ECDSA keypair at `Example Configuration → TEE: Secure Storage keypair slot ID`.

The TEE Secure Storage feature supports two modes for determining which eFuse block stores the encryption key:

- **Development** Mode: The encryption key is fetched from the eFuse BLK2 (which stores an unique Optional ID and ADC Calibration data).
- **Release** Mode: The encryption key is stored in eFuse BLK4 - BLK9, depending on the `SECURE_TEE_SEC_STG_KEY_EFUSE_BLK` Kconfig option.

#### Configure the eFuse Block ID for Encryption Key Storage

- Navigate to `Security features → Trusted Execution Environment → TEE: Secure Storage Mode` and enable the Release mode configuration.
- Set the eFuse block ID to store the encryption key in `Security features → Trusted Execution Environment → TEE: Secure Storage encryption key eFuse block`.

**Note:** Before running the example, users must program the encryption key into the configured eFuse block - refer to the snippet below. The TEE checks whether the specified eFuse block is empty or already programmed with a key. If the block is empty, an error will be returned; otherwise, the pre-programmed key will be used.

```shell
# Programming the user key (256-bit) in eFuse
# Here, BLOCK_KEYx is a free eFuse key-block between BLOCK_KEY0 and BLOCK_KEY5
espefuse.py -p PORT burn_key BLOCK_KEYx user_key.bin USER
```

### Build and Flash

Build the project and flash it to the board, then run the monitor tool to view the serial output:

```
idf.py -p PORT flash monitor
```

(To exit the serial monitor, type `Ctrl-]`.)

See the Getting Started Guide for full steps to configure and use ESP-IDF to build projects.

### Example Output

```log
I (424) main_task: Calling app_main()
I (424) example: TEE Secure Storage
I (436) secure_storage: Initializing secure storage...
I (434) example: Message-to-be-signed: Lorem ipsum dolor sit amet, consectetur adipiscing elit.
I (452) secure_storage: Generating ECDSA-SECP256R1 private key...
I (798) secure_storage: Generating ECDSA-SECP256R1 signature...
I (1074) Signature: d4 c6 1b a1 e0 a6 6a 0f 87 4e 6f b4 e3 9f 37 04
I (1074) Signature: 7f 5b 3c 2b e5 93 b1 0a 55 7b f3 93 12 5a bf 84
I (1074) Signature: 4d a2 fe 05 25 a8 71 1c e2 80 b7 6d 89 35 24 1f
I (1084) Signature: fd 57 79 7a f1 1c 2a ac b4 c0 88 26 ff 05 5c a1
I (1124) example: Signature verified successfully!
I (1124) Plaintext: 4c 6f 72 65 6d 20 69 70 73 75 6d 20 64 6f 6c 6f
I (1124) Plaintext: 72 20 73 69 74 20 61 6d 65 74 2c 20 63 6f 6e 73
I (1134) Plaintext: 65 63 74 65 74 75 72 20 61 64 69 70 69 73 63 69
I (1134) Plaintext: 6e 67 20 65 6c 69 74 2e
I (1202) secure_storage: Generating AES-256-GCM key...
I (1234) Encrypted data: be fb 67 29 a4 f8 be 4d 3a 99 58 ce 35 ac c3 1c
I (1234) Encrypted data: 87 cb a0 29 93 27 cc 28 01 0a cd 4a e6 2f 53 6a
I (1234) Encrypted data: 38 41 4b 74 b2 f4 bf 9d 0b 43 a2 c6 7a e2 72 0d
I (1244) Encrypted data: 84 be 3a 8f 2d 3b 2d 67
I (1244) Tag: 09 12 9e 2f fa 75 99 33 a7 54 86 21 9b a1 ae 83
I (1254) example: Done with encryption/decryption!
I (1264) main_task: Returned from app_main()
```
