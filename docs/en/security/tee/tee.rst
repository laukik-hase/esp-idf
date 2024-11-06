***********************************
Trusted Execution Environment (TEE)
***********************************

{IDF_TARGET_SECURE_MODE:default="TEE mode", esp32s3="World0", esp32c6="Machine Mode"}

Introduction
============

- A Trusted Execution Environment (TEE) is a security framework that safeguards sensitive information on a system from unauthorized access Utilizing hardware and software components, the TEE establishes a parallel execution environment, distinct from the rest of the system - the Rich Execution Environment (REE).

- The TEE safeguards critical operations and information from unauthorized access even amidst potential threats in the rest of the system The TEE hosts and manages security-sensitive data and associated services, accessible by the REE through a provided interface.

- The ESP-TEE framework is designed to run in parallel with FreeRTOS-based ESP-IDF application functioning as the REE. Isolation between the TEE and REE is rooted in hardware mechanisms provided by the SoC and software components.

Architecture
============

.. only:: esp32s3

    TEE framework on the {IDF_TARGET_NAME} implemented using two peripherals, World Controller (WCL) and Permission Controller (PMS). World Controller manage two worlds: World0 associated with TEE and World1 associated with REE. Each Master (CPU/DMA) is assigned a world attribute, describing its access to memory and peripherals. Permission Controller plays a role in configuring various memory and peripheral access controls for both worlds (World0 and World1). It provides a mechanism to set and manage permissions, determining what each world can access in terms of memory and peripheral and ensure access is granted accordingly.

.. only:: esp32c6

  - The ESP-TEE framework on {IDF_TARGET_NAME} leverages the RISC-V architecture's inherent features and Espressif proprietary hardware peripheral (given below) to achieve system isolation.

      - Inherent RISC-V CPU features

          * Machine (M) and User (U) privilege levels
          * PMP (Physical Memory Protection)
          * PMA (Physical Memory Attributes)

      - Espressif proprietary hardware

          * APM (Access Permission Management) peripheral

  - Together, these can be used to assign the chip's hardware (internal memory, external memory and peripherals) and software resources into two modes - the Machine (M) mode and the User (U) mode and switch the CPU between running in these two modes. The TEE operates in the higher privilege M-mode, while the REE operates in the lower privilege U-mode.

    .. figure:: ../../../_static/esp_tee/{IDF_TARGET_PATH_NAME}/esp_tee_arch.png
        :align: center
        :scale: 90%
        :alt: ESP TEE Architecture for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP-TEE: Architecture for {IDF_TARGET_NAME}

  - After a reset, the stage II bootloader fetches and loads the TEE image and the application image from the boot device. Control is then handed over to the TEE, which sets up the memory, interrupts and peripheral access configurations before making the first switch to the REE in U-mode i.e. the application image.

    .. figure:: ../../../_static/esp_tee/esp_tee_boot_seq.png
        :align: center
        :scale: 100%
        :alt: ESP TEE Boot sequence for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP-TEE: Boot sequence for {IDF_TARGET_NAME}

Components: Hardware
====================

.. only:: esp32s3

    World Controller (WCL)
    ----------------------

    World Controller is a hardware peripheral designed to virtualize the two-execution environment: Trusted Execution Environment (TEE) and Rich Execution Environment (REE) on the same Hardware resources. World Controller also tags the system resources (internal and external memory, peripherals etc.) to TEE and REE based on their execution environment requirement. It also provides the mechanism to switch execution context between TEE and REE. For more details, see *{IDF_TARGET_NAME} Technical Reference Manual* > *World Controller (WCL)* [`PDF <{IDF_TARGET_TRM_EN_URL}#wcl>`__].

    Permission Controller (PMS)
    ---------------------------

    Permission Controller is a hardware peripheral responsible for access management of system resources in the context of TEE and REE. It is used to configure access permissions (Read/Write/Execute) from a master to a target in different scenarios. e.g., when master in TEE or REE state, when target is in TEE or REE state and access operation is Read, Write or Execution or combination of these. Permission Controller configurations help isolate system resources between TEE and REE according to the system's scheme and policy. For more details, see *{IDF_TARGET_NAME} Technical Reference Manual* > *Permission Control (PMS)* [`PDF <{IDF_TARGET_TRM_EN_URL}#pms>`__].

.. only:: esp32c6

    RISC-V: Privilege Levels
    ------------------------

    - At any given moment, a hardware thread (hart) in RISC-V operates at a certain privilege level, encoded as a mode within one or more Control Status Registers (CSRs). These privilege levels serve as a protective measure, segregating different components within the software stack. Any attempts to execute operations or access assets that are not permitted by the current privilege mode will trigger an exception.
    - The {IDF_TARGET_NAME} implements a two privilege level system: Machine mode (M) and User (U) mode. The Trusted Execution Environment (TEE) utilizes M-mode, while the Rich Execution Environment (REE) operates in the U-mode. For a comprehensive understanding of RISC-V privileges, please refer to the `The RISC-V Instruction Set Manual (Volume II) - Privileged Architecture 1.10 <https://riscv.org/wp-content/uploads/2017/05/riscv-privileged-v1.10.pdf>`_.

    Physical Memory Attributes (PMA) and Physical Memory Protection (PMP)
    ---------------------------------------------------------------------

    - The ESP-TEE framework for {IDF_TARGET_NAME} leverages the RISC-V architecture's inherent features, PMA (Physical Memory Attributes) and PMP (Physical Memory Protection) to manage access to the system resources (physical memory - SRAM, external Flash) within the context of TEE and REE.
    - The PMP unit provides M-mode control registers to specify access privileges (read, write, execute) for each memory region. Resource isolation between the TEE and the REE is governed by the system's scheme and policy. For more details on RISC-V PMP and PMA, please refer to the `The RISC-V Instruction Set Manual (Volume II) - Privileged Architecture 1.10 <https://riscv.org/wp-content/uploads/2017/05/riscv-privileged-v1.10.pdf>`_.

    Access Permission Management (APM)
    ----------------------------------

    The Access Permission Management (APM) is a {IDF_TARGET_NAME}-hardware peripheral used to achieve isolation (memory and peripherals) between the TEE and the REE. APM helps to enhance the system isolation where the PMP and PMA fall short. For more details, see *{IDF_TARGET_NAME} Technical Reference Manual* > *Permission Control (PMS)* [`PDF <{IDF_TARGET_TRM_EN_URL}#pms>`__].

.. note::

  For {IDF_TARGET_NAME}, the Access Permission Management (APM) and the Physical Memory Protection (PMP) together play the role of Permission Control (PMS).

Secure Memory
-------------

.. only:: esp32s3

    - Internal and external memory are partitioned with the assistance of World Controller and Permission Controller into secure and non-secure memory region.

.. only:: esp32c6

    - Internal and external memory are divided into secure and non-secure regions with the assistance of the PMA/PMP and the APM peripheral. The TEE has access to the entire memory region, whereas the REE is restricted from accessing the memory allocated to the TEE.

    - The Permission Controller is configured to further partition the memory within TEE and REE into read/execute-only memory for code sections and read/write-only memory for data sections.

Internal memory (SRAM)
^^^^^^^^^^^^^^^^^^^^^^

- A memory region is reserved for the TEE starting from the beginning of the HP SRAM which is utilized for the TEE code execution and run-time data storage. Permission management for all regions (TEE I/DRAM and REE I/DRAM) is facilitated through the PMP system. Additionally, the TEE is divided into IRAM (text - Read/Execute) and DRAM (data - Read/Write) sections using PMA.
- The TEE IRAM and DRAM regions are configurable using the options :ref:`CONFIG_SECURE_TEE_IRAM_SIZE` and :ref:`CONFIG_SECURE_TEE_DRAM_SIZE`. Note that the data section comprises of the secure service task stack, TEE interrupt stack and the secure heap.

    .. figure:: ../../../_static/esp_tee/{IDF_TARGET_PATH_NAME}/esp_tee_memory_map.png
        :align: center
        :scale: 90%
        :alt: ESP TEE Memory Map for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP-TEE: Memory Map for {IDF_TARGET_NAME}

External memory (Flash)
^^^^^^^^^^^^^^^^^^^^^^^

- Designated partitions in the external flash are reserved for the TEE, serving various purposes, including TEE code execution via XIP, secure storage, and OTA data. The permission controller is configured to protect the TEE partition from any illegal access.

    .. figure:: ../../../_static/esp_tee/{IDF_TARGET_PATH_NAME}/esp_tee_flash.png
        :align: center
        :scale: 75%
        :alt: ESP TEE Flash Memory Map for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP-TEE: Flash Memory Map for {IDF_TARGET_NAME}

Secure Peripherals
------------------

Following are the protected peripherals (i.e. TEE only) - any access from the REE to these peripherals would result in a fault.

.. list::

    :esp32s3: - World Controller
    :esp32s3: - Permission Controller
    :esp32c6: - Access Permission Management (APM)
    - AES, SHA accelerators
    - RNG
    - eFuse Controller

.. note::

  -  The following peripherals will be secured in future releases -

     - MPI accelerator (RSA)
     - Hash-Based Message Authentication Code (HMAC) module
     - Digital Signature module


Components: Software
====================

TEE Firmware
------------

- The main TEE firmware load and execute form the internal secure SRAM. Due to limited available internal secure SRAM, some part of the TEE firmware may be executed out from external flash partition. The TEE firmware manages all secure hardware and software services.
- The functionalities that the TEE expose to the REE world are implemented as Secure Services. The REE can invoke Secure Service using the provided interface.
- Currently TEE does not support multitasking and only one session to TEE could be open at a time. It means only one Secure Service can be called at a time and subsequent Secure Service call will be in pending state until the first Secure Service Call returns form the TEE. Secure Service execution could be pre-empted by secure or non-secure interrupts but not by another Secure Service call.

.. only:: esp32s3

    Initialization routine
    ^^^^^^^^^^^^^^^^^^^^^^

    Initialization involves setting up the World Controller and Permission Controller to establish the isolation line between the TEE and REE. This includes configurations for memory and peripheral separation, initialize secure stacks and heaps, secure vector table and secure service table setup.

.. only:: esp32c6

    Initialization routine
    ^^^^^^^^^^^^^^^^^^^^^^

    Initialization involves setting up the PMA, PMA and APM to establish the isolation line between the TEE and REE. This includes configurations for memory and peripheral separation, initialize secure stacks and heaps, secure vector table and secure service table setup.

Dispatcher
^^^^^^^^^^

- The Dispatcher serves as the entry point to the TEE for any Secure Service call. When a Secure Service call is made, the Dispatcher is responsible for parsing the input arguments related to the requested Secure Service. Dispatcher passes control to the requested Secure Service call along with the input arguments.
- Upon completion of the Secure Service, the Dispatcher handles the return from the Secure Service. After returning from the Secure Service call, the Dispatcher initiates a context switch back to the REE at the calling point.

Interrupt Handlers
^^^^^^^^^^^^^^^^^^

- The TEE maintains a separate Vector Table for handling secure interrupts. The base address of this Vector Table can be configured using a TEE-specific vector table base address register. Secure interrupts always have higher priority than non-secure interrupts. The TEE provides APIs for registering secure peripheral-specific interrupt handlers.

- With TEE enable, an interrupt could be handle in the current execution environment vector table or trigger the context switch and handle in the other execution environment vector table, depends on the interrupt state as explain below:

  - When TEE is executing:

    + Secure interrupts are trapped in the TEE vector table, and the corresponding peripheral interrupt handler within the TEE is called.
    + Non-secure interrupts are trapped in the TEE vector table and then trigger a context switch to the REE. The corresponding peripheral interrupt handler within the REE is invoked.

  - When REE is executing:

    + Non-secure interrupts are trapped in the REE vector table and are forwarded to the non-secure peripheral handler.
    + Secure interrupts trigger a context switch to the TEE. They are then trapped in the TEE vector table and forwarded to the secure peripheral's registered handler within the TEE.

- When interrupt cause the context switch between TEE and REE and handle by the other execution environment, after completing the interrupt handling execution returns to the original execution environment where the interrupt was initially triggered.

.. _Secure Services:

Secure Services
^^^^^^^^^^^^^^^

- The TEE maintains a table which lists the secure services along with their corresponding index (or service ID), service name, service type and number of input argument required by that service. This secure service table is shared with REE at build time.
- When the REE needs to request a secure service, it references this secure service table and identify the corresponding service ID.
- Then REE makes secure service call using this service ID and other required input argument and invoke the corresponding Secure Service in the TEE. For {IDF_TARGET_NAME}, list of Secure Service can be found at ``/components/esp_tee/scripts/{IDF_TARGET_PATH_NAME}/secure_service.tbl``. This table list two types of secure services.


.. _IDF Secure Service:

  - **ESP-IDF Secure services**: These are the basic secure services which were are part of the TEE firmware and provides the service to REE to carry out its routine functionalities - e.g. Interrupt handling, eFuse access, etc.

.. _Custom Secure Service:

  - **Custom Secure Services**: These are the optional secure services which are added as part of some configurable TEE feature added features, e.g., Secure Storage, Secure OTA, Attestation, etc.

    .. note::

        Refer to the :example:`tee_basic <security/tee/tee_basic>` example to know more about how to add custom secure services.

Cryptographic support
^^^^^^^^^^^^^^^^^^^^^

- TEE supports HAL and hardware specific implementations for all crypto and secure peripherals for all the supported SoCs as listed in `Secure Peripherals`_. HAL layer could be used by TEE firmware or Secure Service. Some of these HAL layer APIs are also exposed as :ref:`Basic Secure Service <IDF Secure Service>` to REE.
- TEE also supports mbed TLS cryptographic operations. If enable, all the cryptographic operation initiated by mbed TLS library will invoke TEE secure service.

Interface
---------

Secure Service Calls
^^^^^^^^^^^^^^^^^^^^

- The secure service call interface is used to submit requests for performing trusted (TEE) operations from the REE application. This invokes the secure service dispatcher function which parses the input parameters, identifies the appropriate service to be called, and dispatches the request to it. Once the execution completes, the dispatcher returns the execution flow back to the REE. Note that the privilege levels (or worlds) are switched as a part of the pre and post processing routines of the secure service dispatcher.

.. seqdiag::
    :caption: ESP-TEE: Secure service call trace
    :align: center

    seqdiag esp_tee_ss_call_trace {
        activation = none;
        node_width = 150;
        node_height = 75;
        edge_length = 550;
        default_shape = roundedbox;
        default_fontsize = 13;

        REE  [label = "REE"];
        TEE  [label = "TEE"];

        === Secure Service Call Interface ===
        REE -> REE[label = "Application\nexecution"];
        REE -> TEE [label = "Secure service call", rightnote = "Environment switch to TEE"];
        TEE -> TEE [label = "REE-TEE context\nswapping"];
        TEE -> TEE [label = "Secure service\nexecution"];
        TEE -> TEE [label = "TEE-REE context\nswapping"];
        TEE -> REE [label = "Return to REE", rightnote = "Environment switch to REE"];
        REE -> REE[label = "Application\nexecution"];
    }

- The secure service call interface API is defined as follows -

  .. code-block:: c

      #define ESP_TEE_MAX_INPUT_ARG  (10)

      /* For example, to call a secure service with ID TEE_SEC_SRV_ADD [c = a + b]:
        * uint32_t val = esp_tee_service_call(3, TEE_SEC_SRV_ADD, a, b);
        * Here, the return value ``val`` will be sum of input arguments a and b.
        */
      uint32_t esp_tee_service_call(int argc, ...)

.. list-table:: Secure Service calling convention
         :widths: 15 20 40
         :header-rows: 1

         * - **Argument**
           - **Type**
           - **Description**
         * - ``arg0``
           - ``uint8_t``
           - Input: Number of input arguments to the secure service
         * - ``arg1``
           - ``tee_secure_service_t``
           - Input: Secure Service ID
         * - ``arg2`` - ``arg9``
           - ``uint32_t``
           - Input: Arguments to the secure service
         * - ``val``
           - ``uint32_t``
           - Output: Return value from the secure service

.. note::

    - A IRAM-safe variant of the above API is also available which suspends the scheduler and disables all non-IRAM resident interrupts before switching the execution enviroments - ``uint32_t esp_tee_service_call_with_noniram_intr_disabled(int argc, ...)``.

    - This is necessary when performing operations where the flash cache could be disabled - e.g. flash operations through the SPI1 bus.

Secure/Non-secure Interrupts
^^^^^^^^^^^^^^^^^^^^^^^^^^^^

.. only:: esp32s3

    TEE and REE World maintain the separate vector table. NMI interrupt number is dedicated for the secure peripheral's interrupts. There are four scenarios of interrupts occurrences and the way they handled.

    * Secure interrupts when CPU is in TEE, traps in TEE NMI interrupt vector.
    * Non-secure interrupts when CPU is in REE, traps in REE by user exception vector.
    * Secure interrupt when CPU is in REE, traps in REE NMI interrupt vector which contains the jump instruction to TEE NMI vector.
    * Non-secure interrupt when CPU is in TEE, traps in TEE user exception vector. Here user exception vector saves the secure context before jumping to the user exception vector in REE.

.. only:: esp32c6

    The TEE and the REE maintain separate vector tables, with one interrupt pin reserved for secure interrupts. There are four scenarios for interrupt occurrences and their handling:

    - Secure interrupts when the CPU is in TEE: These interrupts trap in TEE at the M-mode exception handler.
    - Non-secure interrupts when the CPU is in REE: These interrupts trap in REE at the U-mode exception handler.
    - Secure interrupts when the CPU is in REE: These interrupts trap in TEE at the M-mode exception handler and return to REE after processing is complete.
    - Non-secure interrupts when the CPU is in TEE: These interrupts trap in TEE at the M-mode exception handler, save the secure context and jump to the U-mode exception handler in REE.

Secure Boot
===========

- When Secure Boot is enabled, a signed TEE image is generated during the build process, alongside the signed REE image. There is no provision to enable secure boot selectively for the TEE application.

- The stage II bootloader reads the TEE binary image from the flash one segment at a time and loads it into the appropriate memory. If Secure Boot is enabled, the bootloader also verifies the integrity of the TEE application, given the appended signature.

- Note that the signing scheme and key are the same for both the applications. For more details about Secure Boot, please refer to the :doc:`Secure Boot <../secure-boot-v2>`.

    .. figure:: ../../../_static/esp_tee/esp_tee_secure_boot.png
        :align: center
        :alt: ESP TEE Secure Boot for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP-TEE: Secure Boot routine for {IDF_TARGET_NAME}

TEE: Secure Services
====================

Please refer to the corresponding guides for more details about the secure services -

#. :doc:`Secure Storage <tee_sec_storage>`
#. :doc:`Attestation <tee_attestation>`
#. :doc:`Over-the-Air Updates (OTA) <tee_ota>`

Enabling the TEE framework
==========================

* Open the :ref:`project-configuration-menu`, navigate to :ref:`security-features` and select the option :ref:`CONFIG_SECURE_ENABLE_TEE` to enable the TEE framework.

* Select :ref:`CONFIG_SECURE_TEE_DEBUG_MODE` to enable logging from the TEE module - you could further select the logging level with :ref:`CONFIG_SECURE_TEE_LOG_LEVEL`.

* You could also modify the TEE memory management related config options as per your requirements.

.. list-table::
  :header-rows: 1
  :widths: 35 65
  :align: center

  * - **Option**
    - **Description**
  * - :ref:`CONFIG_SECURE_TEE_IRAM_SIZE`
    - TEE IRAM region size
  * - :ref:`CONFIG_SECURE_TEE_DRAM_SIZE`
    - TEE DRAM region size
  * - :ref:`CONFIG_SECURE_TEE_STACK_SIZE`
    - TEE Task stack size
  * - :ref:`CONFIG_SECURE_TEE_INTR_STACK_SIZE`
    - TEE Interrupt stack size

.. warning::

    Modify the above values at your own risk as it might cause build as well as runtime failures.

* The partition table must be configured with at least one TEE app slot partition (i.e., type ``tee`` and subtype ``tee_0``) of size at least 192 KB.

Example partition table is given below: ::

  # ESP-IDF Partition Table
  # Name,         Type, SubType,     Offset,   Size, Flags
  tee_0,          tee,  tee_0,       0x10000,  192K,
  secure_storage, data, tee_sec_stg, 0x40000,  64K,
  factory,        app,  factory,     0x50000,  1M,
  nvs,            data, nvs,         0x150000, 24K,
  phy_init,       data, phy,         0x156000, 4K,

.. note::

    The partition following the TEE app must be aligned to the configured MMU page size. This alignment is required to prevent secure boot verification failures when validating the user application (REE) image.

Application Examples
====================

The table below describes the code examples available in the directory :example:`security/tee`. Please refer to the specific example ``README.md`` for more details.

.. list-table::
   :widths: 25 75
   :header-rows: 1

   * - Code Example
     - Description
   * - :example:`tee_basic <security/tee/tee_basic>`
     - Perform data encryption and decryption within a secure environment using the AES-256-CBC algorithm
   * - :example:`tee_secure_storage <security/tee/tee_secure_storage>`
     - Generate ECDSA key pairs in a secure storage and use them for signing messages
   * -  :example:`tee_secure_ota <security/tee/tee_secure_ota>`
     - Demonstrate the Over-the-Air update process for the TEE image
   * - :example:`tee_attestation <security/tee/tee_attestation>`
     - Generate an entity attestation token containing validation details for all active firmware components (bootloader, TEE, and non-secure app)


Unit Testing
============

- The ESP-TEE framework utilizes the :doc:`pytest in ESP-IDF <../../contribute/esp-idf-tests-with-pytest>` framework for executing the dedicated unit tests on the target. The test application includes cases spanning the modules listed below and can be located in the ``components`` directory at :component:`esp_tee/test_apps`.

  - Secure service call interface
  - Interrupts and exception handling
  - Privilege violation
  - Cryptographic operations
  - TEE OTA updates
  - Secure storage
  - Attestation

- Please follow the steps given :ref:`here <run_the_tests_locally>` for running the tests locally.
- For example, if you want to execute the TEE test suite for {IDF_TARGET_NAME} with all the available ``sdkconfig`` files (assuming you have ESP-IDF setup), run the following steps -

.. code-block:: bash

  $ cd components/esp_tee/test_apps
  $ idf.py build
  $ pytest --target {IDF_TARGET_NAME}

Limitations
===========

#. Supported only with unicore mode
#. Multitasking is not yet supported and thus, the secure service calls are serialized. If a secure service is already in progress, subsequent service calls will be pending until the ongoing one completes.
#. During flash access operations from TEE, it is necessary to suspend the scheduler and disable all non-IRAM resident interrupts. This precaution is taken to prevent concurrent access to flash from multiple entities.
