| Supported Targets | ESP32-S3 |
| ----------------- | -------- |

# Basic TEE example

## Overview

- This example illustrates the Trusted Execution Environment (TEE) framework to encrypt/decrypt data using AES within a secure environment.
- The non-secure world i.e. the Rich Execution Environment (REE) raises a request for AES operation in TEE through the secure service call interface. The TEE performs encrypts/decrypts the given buffer with the AES-256-CBC mode using the key protected by TEE. If the operation is successful, the result of the AES operation is returned in the output buffer provided in the secure service call by the REE.
- This example also demonstrates how to add custom service calls to TEE. You can refer to `components/example_service` for more information - see the structure below.

```
└── example_secure_service       # Component parent directory
    ├── CMakeLists.txt
    ├── example_service.c        # Custom secure service APIs
    ├── example.tbl              # Custom secure service table, which is appended to the default one provided by TEE
    ├── include
    │   └── example_service.h
    └── tee_project.cmake        # To be manually included in the project's top level CMakeLists.txt before project(...)
                                 # Processes the custom service table
```

## How to use the example

### Hardware Required

This example can be executed on any development board with a Espressif SOC chip supporting the TEE framework (see Supported Targets table above).

### Build and Flash

Before building the example, be sure to set the correct chip target using idf.py set-target <chip_name>.

Build the project and flash it to the board, then run the monitor tool to view the serial output:

```
idf.py -p PORT flash monitor
```

(To exit the serial monitor, type `Ctrl-]`.)

See the Getting Started Guide for full steps to configure and use ESP-IDF to build projects.

### Example Output

```log
...

I (55) boot: Partition Table:
I (59) boot: ## Label            Usage          Type ST Offset   Length
I (66) boot:  0 tee              TEE app          02 00 00010000 00020000
I (74) boot:  1 secure_enclave   TEE Secure enclave 01 91 00030000 00010000
I (81) boot:  2 nvs              WiFi data        01 02 00040000 00006000
I (89) boot:  3 phy_init         RF data          01 01 00046000 00001000
I (96) boot:  4 factory          factory app      00 00 00050000 00100000
I (104) boot: End of partition table
I (108) esp_image: segment 0: paddr=00010020 vaddr=3c410020 size=04328h ( 17192) map
I (119) esp_image: segment 1: paddr=00014350 vaddr=3fcf2bc8 size=00e24h (  3620) load
I (126) esp_image: segment 2: paddr=0001517c vaddr=40374000 size=07600h ( 30208) load
I (140) esp_image: segment 3: paddr=0001c784 vaddr=00000000 size=03894h ( 14484)
I (144) esp_image: segment 4: paddr=00020020 vaddr=42400020 size=0afa8h ( 44968) map
I (161) boot: Loaded TEE app from partition at offset 0x10000
I (161) esp_image: segment 0: paddr=00050020 vaddr=3c020020 size=09710h ( 38672) map
I (172) esp_image: segment 1: paddr=00059738 vaddr=3fc99400 size=0285ch ( 10332) load
I (175) esp_image: segment 2: paddr=0005bf9c vaddr=4037c000 size=0407ch ( 16508) load
I (185) esp_image: segment 3: paddr=00060020 vaddr=42000020 size=15c94h ( 89236) map
I (206) esp_image: segment 4: paddr=00075cbc vaddr=4038007c size=092b8h ( 37560) load
I (220) boot: Loaded app from partition at offset 0x50000
I (221) boot: Disabling RNG early entropy source...
I (232) boot: WORLD register value: 0x1
I (232) boot: Starting TEE, entry point is 0x40374f80

...

I (378) app_start: Starting scheduler on CPU0
I (383) app_start: Starting scheduler on CPU1
I (383) main_task: Started on CPU0
I (393) main_task: Calling app_main()
I (393) tee_basic: AES-256-CBC operations in TEE
TEE: Secure service call for AES-256-CBC operation from World 0
I (403) tee_basic: AES encryption successful!
TEE: Secure service call for AES-256-CBC operation from World 0
I (413) tee_basic: AES decryption successful!
I (423) main_task: Returned from app_main()
```
