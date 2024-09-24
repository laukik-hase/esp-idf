| Supported Targets | ESP32-C6 | ESP32-S3 |
| ----------------- | -------- | -------- |

# TEE: Secure Storage

## Overview

- This example demonstrates the ESP-TEE framework's Secure Storage - following is the workflow:
    - Create and securely store a ECDSA `secp256r1` keypair in a protected memory space i.e. the secure storage partition
    - Sign a message in the TEE (given its digest) using the ECDSA keypair stored in the given slot ID
    - Retrieve the ECDSA public key associated with the private key for the given slot ID
    - Verify the generated signature in the REE

### Notes

- This example runs only in unicore mode because flash operations from TEE are not currently supported in dual-core mode.
- Secure Storage currently supports only the `ecdsa-secp256r1-sha256` algorithm for signing.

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
I (419) app_start: Starting scheduler on CPU0
I (424) main_task: Started on CPU0
I (424) main_task: Calling app_main()
I (424) example: TEE Secure Storage
I (434) example: Message-to-be-signed: Lorem ipsum dolor sit amet, consectetur adipiscing elit.
I (446) secure_storage: Initializing secure storage...
I (452) secure_storage: Generating ECDSA-SECP256R1 private key...
I (746) secure_storage: Generating ECDSA-SECP256R1 signature...
I (934) example: Generated signature -
I (934) example: e2 ab 8f f8 a2 6a 7d bb c0 c2 b8 e7 55 22 31 59
I (934) example: d1 11 bb a9 11 57 a9 5e f3 07 9d 3a ab dc e4 91
I (944) example: 66 c3 aa e5 0e 87 62 98 f3 4b 60 8d a2 4f 9a 34
I (944) example: ae e4 d0 e5 13 fc 8b 7b c3 74 4f b2 7a a5 72 4e
I (1094) example: Signature verified successfully!
I (1094) main_task: Returned from app_main()
```
