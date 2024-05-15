# Trusted Execution Environment (TEE) Examples

(See the README.md file in the upper level 'examples' directory for more information about examples.)

## Overview

A Trusted Execution Environment (TEE) serves as a isolated processing environment where applications can run and data can be stored __securely__. This environment ensures the confidentiality and integrity of sensitive information, safeguarding it from unauthorized access, even in the presence of potential threats in the rest of the system.

### Implementation

#### ESP32-S3
- The hardware isolation for the TEE framework on ESP32-S3 is achieved with the help of the World Controller (WCL) and Permission Controller (PMS) peripherals.
- Together, these can be used to allocate the chip’s hardware (internal memory, external memory and peripherals) and software resources into Secure World (World0) and Non-secure World (World1), and can switch the CPU between running from the Secure World or Non-secure World.
- After a reset, the stage II bootloader fetches and loads the TEE image and the application image from the boot device. Control is then handed over to TEE, which sets up configurations for the world, memory, and peripheral access before making the first switch to World1 i.e. the application image (Rich Execution Environment - REE).

## Examples

### `tee_basic`

- In this example, the REE raises a request for AES operation in TEE through the secure service call interface. The TEE performs encrypts/decrypts the given buffer with the AES-256-CBC mode using the key protected by TEE.
- The result of the AES operation is returned in the output buffer provided in the secure service call by the REE. It also demonstrates how to create and add a custom service call to the ESP-TEE framework.

### `tee_secure_storage`

- This example demonstrates the ESP-TEE framework's Secure Storage - following is the workflow:
    - Create and securely store a ECDSA `secp256r1` keypair in a protected memory space i.e. the secure storage partition
    - Sign a given message in the TEE using the ECDSA keypair stored in the given slot ID
    - Retrieve the ECDSA public key associated with the private key for the given slot ID
    - Verify the generated signature in the REE

### `tee_secure_ota`

This example illustrates a secure Over-The-Air (OTA) update for the TEE app with rollback support. The REE fetches the new TEE image from the HTTP/S server and securely writes it to the TEE passive partition using the secure service call interface. It also updates the TEE OTA data partition for switching the active TEE partition for subsequent boots.

### `tee_attestation`

- In this example, the REE initiates a request to generate an entity attestation token in the TEE through the secure service call interface. The TEE creates the token, including information like image and ESP-IDF versions, along with SHA256 digests of the bootloader, active TEE, and app images.
- The token is signed using the ECDSA key stored in the designated slot ID of the TEE's Secure Storage. Subsequently, the resulting token is handed back to the REE within the output buffer specified in the secure service call.
