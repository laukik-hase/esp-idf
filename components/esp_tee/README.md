# ESP TEE

TEE solution on the ESP32S3 implemented with the help of two peripherals, Permission Controller and World Controller. World controller helps to implement Trusted (World0) and Untrusted (World1) worlds. Each Master (CPU/DMA) will be having world attribute attached to it which will describe its access to memory and peripherals.
Peripheral Controller on other hand will help to configure the various memory and peripheral access to control for both worlds.
After reset chip will boot into World0. As part of the regular boot, second stage bootloader will fetch and load the TEE image from boot device and handover control to it. TEE image will perform all the secure configuration and perform the first switch to World1 as part of the fetch and loading of the Application image. Application image will boot into World1.


## Internal SRAM Memory Map for TEE


![TEE Memory Map](docs/img/tee_memory_map.png)

SRAM configuration with the help of Permission Control


#### TEE IRAM:

- 16kB of Icache bank 1
- 16kB from the start of IDRAM

#### TEE DRAM:

- 32kB of Dcache bank 0


This memory segment carved out from the existing ESP-IDF memory map. Rest of the available memory managed as per the default memory map for the ESP-IDF.

## Trusted World Configuration

### Secure Hardware peripherals
- World Controller
- Permission Controller
- AES, SHA, RSA Accelerator
- HMAC module
- Digital Signature
- RNG
- eFuse

### Secure Peripheral HAL
Trusted world implements the HAL layer APIs for all the secure peripherals. TAs should be able to call these APIs but should not be exposed directly to Untrusted world. 

### Trusted Applications
Through Trusted Applications all the functionalities of the TEE exposed to the Untrusted world. Untrusted world maintain the index of all the TAs.

### TEE Interface
There are two interface TEE provides to Untrusted world
1.  Trusted Application call, At the interface sits a simple switch table which receive the request for Trusted Application execution from Untrusted world. On receiving the request, it identify the TA and dispatch the request to it. On completing the TA execution returns the execution back to the Untrusted world. Following is the TA call trace:

    ![TA Call Trace](docs/img/secure_service_call_trace.png)

    API to call TA from Untrusted application is defined as follows:

    `uint32_t esp_tee_service_call(int argc, ...)`

    API can except maximum `ESP_TEE_MAX_INPUT_ARG` number of arguments as described below:

    | Argument   | Type                   | Description                                               |
    |------------|------------------------|-----------------------------------------------------------|
    | arg1       | `uint_8`               | Input: Total number of input arguments, excluding itself. |
    | arg2       | `tee_secure_service_t` | Input: TA ID                                              |
    | arg3-arg10 | `uint32_t`             | Input: Input arguments to TA                              |
    | val        | `uint32_t`             | Output: Return value form the TA                          |

    For example, to call a test TA with ID 'TEE_TEST_SEC_SRV_ADD', following will be the service call:

    `val = esp_tee_service_call(3, TEE_TEST_SEC_SRV_ADD, a, b);`

    Here, return value `val` will be sum of input arguments `a` and `b`.
 
2.  Secure/Non-secure interrupt handling, Trusted and Untrusted World maintain the separate vector table. NMI interrupt number is dedicated for the secure peripheral’s interrupts. There are four scenarios of interrupts occurrences and the way they handled.
    - Secure interrupts when CPU is in Trusted World, traps in trusted world NMI interrupt vector.
    - Non-secure interrupts when CPU is in Untrusted World, traps in untrusted world by user exception vector.
    - Secure interrupt when CPU is in Untrusted World, traps in untrusted world NMI interrupt vector which contains the jump instruction to trusted world NMI vector.
    - Non-secure interrupt when CPU is in Trusted World, traps in trusted world user exception vector. Here user exception vector saves the secure context before jumping to the user exception vector in Untrusted World.

# How To Enable TEE
- Open the Project Configuration Menu, in “Security features” set “Enable Trusted Execution Environment (TEE)” to enable TEE.
- To build the TEE component in debug mode, set "ESP TEE Debug mode enable".
- To build the TEE with unit test support, set "ESP TEE Test mode enable".

