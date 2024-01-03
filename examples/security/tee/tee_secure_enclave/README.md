| Supported Targets | ESP32-C6 | ESP32-S3 |
| ----------------- | -------- | -------- |

# TEE: Secure Enclave

## Overview

- This example demonstrates the ESP-TEE framework's Secure Enclave - following is the workflow:
    - Create and securely store a ECDSA `secp256r1` keypair in a protected memory space i.e. the secure enclave partition
    - Sign a message in the TEE (given its digest) using the ECDSA keypair stored in the given slot ID
    - Retrieve the ECDSA public key associated with the private key for the given slot ID
    - Verify the generated signature in the REE

### Notes

- This example runs only in unicore mode because flash operations from TEE are not currently supported in dual-core mode.
- Secure Enclave currently supports only the `ecdsa-secp256r1-sha256` algorithm for signing.

## How to use the example

### Hardware Required

This example can be executed on any development board with a Espressif SOC chip supporting the TEE framework (see Supported Targets table above).

### Configure the project

Before the project configuration and build, be sure to set the correct chip target using `idf.py set-target <chip_name>`.

Open the project configuration menu (`idf.py menuconfig`).

- Configure the secure enclave slot ID for storing the ECDSA keypair at `(Top) → Example Configuration → TEE: Secure Enclave keypair slot ID`.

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
I (424) example: TEE Secure Enclave
I (434) example: Message-to-be-signed: Lorem ipsum dolor sit amet, consectetur adipiscing elit.
I (446) secure_enclave: Initializing secure enclave...
I (452) secure_enclave: Generating ECDSA-SECP256R1 private key...
I (746) secure_enclave: Generating ECDSA-SECP256R1 signature...
I (934) example: Generated signature -
I (934) example: e2 ab 8f f8 a2 6a 7d bb c0 c2 b8 e7 55 22 31 59
I (934) example: d1 11 bb a9 11 57 a9 5e f3 07 9d 3a ab dc e4 91
I (944) example: 66 c3 aa e5 0e 87 62 98 f3 4b 60 8d a2 4f 9a 34
I (944) example: ae e4 d0 e5 13 fc 8b 7b c3 74 4f b2 7a a5 72 4e
I (1094) example: Signature verified successfully!
I (1094) main_task: Returned from app_main()
```
