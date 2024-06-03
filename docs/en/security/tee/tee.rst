***********************************
Trusted Execution Environment (TEE)
***********************************

{IDF_TARGET_SECURE_MODE:default="TEE mode", esp32s3="World0", esp32c6="Machine Mode"}

Introduction
============

Trusted Execution Environment (TEE) is a security framework designed to protect security sensitive information on a system from unauthorized access. It creates a parallel execution environment on the system using both Hardware and Software components. The parallel execution environment is known as the Trusted Execution Environment (TEE), while the rest of the system referred as Rich Execution Environment (REE). TEE is responsible for hosting and maintaining security-sensitive information and security services related to this information. The REE can access the functionality of security services through the TEE-provided interface without directly accessing the security-sensitive information.

The ESP TEE framework is designed to run in parallel with FreeRTOS based IDF running as REE. Isolation between TEE and REE is rooted in hardware mechanisms provided by ESP SoC and implemented using software components.


Architecture
============

.. only:: esp32s3

    TEE framework on the {IDF_TARGET_NAME} implemented using two peripherals, World Controller (WCL) and Permission Controller (PMS). World Controller manage two worlds: World0 associated with TEE and World1 associated with REE. Each Master (CPU/DMA) is assigned a world attribute, describing its access to memory and peripherals. Permission Controller plays a role in configuring various memory and peripheral access controls for both worlds (World0 and World1). It provides a mechanism to set and manage permissions, determining what each world can access in terms of memory and peripheral and ensure access is granted accordingly.

.. only:: esp32c6

    TEE framework on the {IDF_TARGET_NAME} implemented using RISCV architecture’s inherent features and ESP chips provided proprietary hardware peripheral. In {IDF_TARGET_NAME} RISCV CPU implements two privilege levels, i.e., Machine mode and User mode. Machine mode host the TEE and User mode used for REE. Permission Controller which is the combination of proprietary hardware peripheral Access Permission Management (APM) and RISCV provided PMP and PMA plays a role in configuring various peripheral and memory access controls for both worlds (TEE and REE). It provides a mechanism to set and manage permissions, determining what each world can access in terms of memory and peripheral and ensure access is granted accordingly.

    .. figure:: ../../../_static/esp_tee/{IDF_TARGET_PATH_NAME}/esp_tee_arch.png
        :align: center
        :scale: 90%
        :alt: ESP TEE Architecture for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP TEE Architecture for {IDF_TARGET_NAME}

After reset, chip will boot into {IDF_TARGET_SECURE_MODE}. As part of the regular boot sequence, second stage bootloader will fetch and load the TEE image from boot device and handover control to it. TEE image will perform all the secure configuration and perform the first switch to REE as part of the fetch and loading of the Application image. Application image will boot into REE.

    .. figure:: ../../../_static/esp_tee/esp_tee_boot_seq.png
        :align: center
        :scale: 90%
        :alt: ESP TEE Boot sequence for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP TEE Boot sequence for {IDF_TARGET_NAME}

TEE Components
==============

Hardware Component
------------------

.. only:: esp32s3

    World Controller (WCL)
    ^^^^^^^^^^^^^^^^^^^^^^

    World Controller is a hardware peripheral designed to virtualize the two-execution environment: Trusted Execution Environment (TEE) and Rich Execution Environment (REE) on the same Hardware resources. World Controller also tags the system resources (internal and external memory, peripherals etc.) to TEE and REE based on their execution environment requirement. It also provides the mechanism to switch execution context between TEE and REE. For more details, see *{IDF_TARGET_NAME} Technical Reference Manual* > *World Controller (WCL)* [`PDF <{IDF_TARGET_TRM_EN_URL}#wcl>`__].

    Permission Controller (PMS)
    ^^^^^^^^^^^^^^^^^^^^^^^^^^^

    Permission Controller is a hardware peripheral responsible for access management of system resources in the context of TEE and REE. It is used to configure access permissions (Read/Write/Execute) from a master to a target in different scenarios. e.g., when master in TEE or REE state, when target is in TEE or REE state and access operation is Read, Write or Execution or combination of these. Permission Controller configurations help isolate system resources between TEE and REE according to the system's scheme and policy. For more details, see *{IDF_TARGET_NAME} Technical Reference Manual* > *Permission Control (PMS)* [`PDF <{IDF_TARGET_TRM_EN_URL}#pms>`__].

.. only:: esp32c6

    RISCV Privilege Levels
    ^^^^^^^^^^^^^^^^^^^^^^

    At any given moment, a hardware thread (hart) in RISC-V operates at a certain privilege level. This level is encoded as a mode within one or more Control Status Registers (CSRs). These privilege levels serve as a protective measure, segregating different components within the software stack. Any attempts to execute operations that are not permitted by the current privilege mode will trigger an exception.
    The {IDF_TARGET_NAME} implements two such privilege levels: Machine mode and User mode. The Trusted Execution Environment (TEE) utilizes Machine mode, while the Rich Execution Environment (REE) employs User mode. For a comprehensive understanding of RISC-V privileges, please refer to the Privileged Architecture Version 1.10 documentation.

    Physical Memory Attribute(PMA) and Physical Memory Protection(PMP)
    ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

    ESP-TEE for {IDF_TARGET_NAME} uses RISV architecture inherent properties like PMA and PMP for access management of system resources in the context of TEE and REE. It is used to configure access permissions (Read/Write/Execute) from a master to a target in different scenarios. e.g., when master in TEE or REE state, when target is in TEE or REE state and access operation is Read, Write or Execution or combination of these. Resource isolation between TEE and REE happens according to the system's scheme and policy. For more detail on RISCV PMP and PMA, please refer Privileged Architecture Version 1.10.

    Access Permission Management(APM)
    ^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

    This is the {IDF_TARGET_NAME} hardware peripheral which also use to achieve the system resource isolation between TEE and REE. APM extend the PMP and PMA capabilities and helps to achieve the system resource isolation between TEE and REE where PMP and PMA falls short. For more details, see *{IDF_TARGET_NAME} Technical Reference Manual* > *Permission Control (PMS)* [`PDF <{IDF_TARGET_TRM_EN_URL}#pms>`__].

.. note::

  For {IDF_TARGET_NAME}, Access Permission Management (APM) and Physical Memory Protection (PMP) together play the role of Permission Control (PMS).

Secure Memory
^^^^^^^^^^^^^

.. only:: esp32s3

    Internal and external memory are partitioned with the assistance of World Controller and Permission Controller into secure and non-secure memory region.

.. only:: esp32c6

    Internal and external memory are partitioned with the assistance of PMA/PMP and APM into secure and non-secure memory region.

    TEE is granted access to the entire memory region, while REE is restricted from accessing the memory allocated to TEE. Permission Controller is configured to further partition the memory within TEE and REE into Read/Execute only memory for code sections and Read/Write only memory for data sections.


    - **SRAM**

      Secure SRAM is primarily utilized for the execution of TEE code and for run-time data. Permission Controller is configured to further partition secure SRAM into Read/Execute only memory region for the TEE code sections and Read/Write only memory region for TEE data sections. Total size of secure SRAM is divided into code section and data section. The code section size is configurable using the configuration macro ``CONFIG_SECURE_TEE_IRAM_SIZE`` in bytes. Similarly the data section size is configurable using the configuration macro ``CONFIG_SECURE_TEE_DRAM_SIZE`` in bytes. Data section includes secure service task stack, secure interrupt stack and secure heap.

    .. figure:: ../../../_static/esp_tee/{IDF_TARGET_PATH_NAME}/esp_tee_memory_map.png
        :align: center
        :scale: 90%
        :alt: ESP TEE Memory Map for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP TEE Memory Map for {IDF_TARGET_NAME}

    - **Flash**

      A specific partition in external flash is reserved for TEE. This TEE partition used for various purpose - TEE code XIP execution, secure storage, TEE OTA partition. Permission Controller is configured to protect the TEE partition from access by the REE.

    .. figure:: ../../../_static/esp_tee/esp_tee_flash.png
        :align: center
        :scale: 70%
        :alt: ESP TEE Flash Memory Map for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP TEE Flash Memory Map for {IDF_TARGET_NAME}

Secure Peripherals
^^^^^^^^^^^^^^^^^^

Following peripherals will be secure only peripherals.

.. list::

    :esp32s3: - World Controller
    :esp32s3: - Permission Controller
    :esp32c6: - Access Permission Management(APM)
    - AES, SHA accelerators
    - RNG

.. note::

  -  The following peripherals will be secured in the future -

     - RSA accelerator
     - Hash-Based Message Authentication Code (HMAC) module
     - Digital Signature module
     - eFuse

Software Component
------------------

TEE Firmware
^^^^^^^^^^^^

The main TEE firmware load and execute form the internal secure SRAM. Due to limited available internal secure SRAM, some part of the TEE firmware may be executed out from external flash partition. The TEE firmware manages all secure hardware and software services. The functionalities that the TEE expose to the REE world are implemented as Secure Services. The REE can invoke Secure Service using the provided interface. Currently TEE does not support multitasking and only one session to TEE could be open at a time. It means only one Secure Service can be called at a time and subsequent Secure Service call will be in pending state until the first Secure Service Call returns form the TEE. Secure Service execution could be pre-empted by secure or non-secure interrupts but not by another Secure Service call.

TEE Firmware composed of following components:

.. only:: esp32s3

    * **TEE Initialization**: Initialization involves setting up the World Controller and Permission Controller to establish the isolation line between the TEE and REE. This includes configurations for memory and peripheral separation, initialize secure stacks and heaps, secure vector table and secure service table setup.

.. only:: esp32c6

    * **TEE Initialization**: Initialization involves setting up the PMA, PMA and APM to establish the isolation line between the TEE and REE. This includes configurations for memory and peripheral separation, initialize secure stacks and heaps, secure vector table and secure service table setup.


* **Dispatcher**: The Dispatcher serves as the entry point to the TEE for any Secure Service call. When a Secure Service call is made, the Dispatcher is responsible for parsing the input arguments related to the requested Secure Service. Dispatcher passes control to the requested Secure Service call along with the input arguments. Upon completion of the Secure Service, the Dispatcher handles the return from the Secure Service. After returning from the Secure Service call, the Dispatcher initiates a context switch back to the REE at the calling point.


* **Interrupt Handlers**: The TEE maintains a separate Vector Table for handling secure interrupts. The base address of this Vector Table can be configured using a TEE-specific vector table base address register. Secure interrupts always have higher priority than non-secure interrupts. The TEE provides APIs for registering secure peripheral-specific interrupt handlers.

 With TEE enable, an interrupt could be handle in the current execution environment vector table or trigger the context switch and handle in the other execution environment vector table, depends on the interrupt state as explain below:

  - When TEE is executing:

   + Secure interrupts are trapped in the TEE vector table, and the corresponding peripheral interrupt handler within the TEE is called.
   + Non-secure interrupts trigger a context switch to the REE. They are then trapped in the REE vector table, and the corresponding peripheral interrupt handler within the REE is invoked.


  - When REE is executing:

   + Non-secure interrupts are trapped in the REE vector table and are forwarded to the non-secure peripheral handler.
   + Secure interrupts trigger a context switch to the TEE. They are then trapped in the TEE vector table and forwarded to the secure peripheral's registered handler within the TEE.

    When interrupt cause the context switch between TEE and REE and handle by the other execution environment, after completing the interrupt handling execution returns to the original execution environment where the interrupt was initially triggered.

.. _Secure Services:

* **Secure Services**: The TEE maintains a table which lists the secure services along with their corresponding index (or service ID), service name, service type and number of input argument required by that service. This secure service table is shared with REE at build time. When the REE needs to request a secure service, it references this secure service table and identify the corresponding service ID. Then REE makes secure service call using this service ID and other required input argument and invoke the corresponding Secure Service in the TEE. For {IDF_TARGET_NAME}, list of Secure Service can be found at ``/components/esp_tee/scripts/{IDF_TARGET_PATH_NAME}/secure_service.tbl``. This table list two types of secure services.


.. _IDF Secure Service:

 - **IDF Secure Service**: These are the basic secure services which were are part of the TEE firmware and provides the service to REE to carry out its routine functionalities.

.. _Custom Secure Service:

 - **Custom Secure Service**: These are the optional secure services which are added as part of some configurable TEE value added features, e.g., Secure Storage, Secure OTA.

* **Cryptographic support**: TEE supports HAL and hardware specific implementations for all crypto and secure peripherals for all the supported SoCs as listed in `Secure Peripherals`_. HAL layer could be used by TEE firmware or Secure Service. Some of these HAL layer APIs are also exposed as :ref:`Basic Secure Service <IDF Secure Service>` to REE. TEE also supports mbed TLS cryptographic operations. If enable, all the cryptographic operation initiated by mbed TLS library will invoke TEE secure service.

TEE Interface
^^^^^^^^^^^^^

There are two interface TEE provides to REE world:

1. **Secure Service call interface**: At the interface sits Dispatcher function which receive the request for Trusted Application (TA) execution from REE world. On receiving the request, it parse the input parameters and identify the TA to be called and dispatch the request to it. On completing the TA execution, returns the execution back to the REE world. Following is the TA call trace:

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

API to call TA from REE application is defined as follows:

 ``uint32_t esp_tee_service_call(int argc, ...)``

 API can except maximum ``ESP_TEE_MAX_INPUT_ARG`` number of arguments as described below:

    .. note::
       There is a safe variant of the ``uint32_t esp_tee_service_call(int argc, ...)`` also available as ``uint32_t esp_tee_service_call_with_noniram_intr_disabled(int argc, ...)``. Suspend the scheduler and disable all non-IRAM resident interrupts before switching to W0 from W1 - necessary when performing flash operations through the SPI1 bus.

.. list-table:: Secure Service calling convention
         :widths: 20 20 40
         :header-rows: 1

         * - **Argument**
           - **Type**
           - **Description**
         * - arg1
           - ``uint_8``
           - Input: Total number of input arguments, excluding itself.
         * - arg2
           - ``tee_secure_service_t``
           - Input: Secure Service ID
         * - arg3-arg10
           - ``uint32_t``
           - Input: Input arguments to Secure Service
         * - Val
           - ``uint32_t``
           - Output: Return value form the TA


For example, to call a test TA with ID ``TEE_TEST_SEC_SRV_ADD``, following will be the service call:

    ``val = esp_tee_service_call(3, TEE_TEST_SEC_SRV_ADD, a, b);``

Here, return value ``val`` will be sum of input arguments ``a`` and ``b``.

2. **Secure/Non-secure interrupt handling**: TEE and REE World maintain the separate vector table. NMI interrupt number is dedicated for the secure peripheral’s interrupts. There are four scenarios of interrupts occurrences and the way they handled.

* Secure interrupts when CPU is in TEE, traps in TEE NMI interrupt vector.
* Non-secure interrupts when CPU is in REE, traps in REE by user exception vector.
* Secure interrupt when CPU is in REE, traps in REE NMI interrupt vector which contains the jump instruction to TEE NMI vector.
* Non-secure interrupt when CPU is in TEE, traps in TEE user exception vector. Here user exception vector saves the secure context before jumping to the user exception      vector in REE.


TEE Secure Boot
===============

TEE image will be load by 2nd stage bootlaoder from its flash partition and authenticate if Secure Boot is enable.
There is no separate provision to enable the Secure Boot for TEE image. If Secure Boot is enable in IDF and TEE support also enable then
singed TEE image also will be generated during the build process.
Signing scheme and signing key will be same as for the Application image. For details on Secure Boot please refer <IDF Secure Boot>.

    .. figure:: ../../../_static/esp_tee/esp_tee_secure_boot.png
        :align: center
        :alt: ESP TEE Secure Boot for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP-TEE: Secure Boot routine for {IDF_TARGET_NAME}

Adding Custom Secure Service to TEE
===================================

ESP_TEE provides default secure service table as described in section `Secure Services`_. This default table could be extended by adding the :ref:`custom secure service <Custom Secure Service>`, depends on the new features being add to the TEE.  Here is the instructions for extending the default secure service table:

  - TEE side

   + Add secure service implementation, named ``<secure_service_entry_point()>``, in the TEE at the appropriate module or component.
   + In the file ``components/esp_tee/subproject/main/core/esp_secure_services.c``, add a function with the name ``__ss_<secure_service_entry_point()>``. This function acts as a wrapper for the actual secure service in the TEE.

  - REE side

   + In the file ``components/esp_tee/scripts/<soc>/secure_service.tbl``, add ``SS_<SECURE_SERVICE_ENTRY_POINT>`` to the service table. This entry associates the secure service with its entry point in the TEE.

The SS_* entry in the ``secure_service.table`` will be used by REE side application to invoke the ``<secure_service_entry_point()>`` defined in TEE as explain in section `Secure Services`_.

ESP_TEE includes a dummy component located at ``/components/esp_tee/test_apps/components/dummy_secure_service``. This component serves as an example to demonstrate how to add custom secure services in the TEE.


How To Enable TEE In IDF
========================

* Open the :ref:`project-configuration-menu`, navigate to ``Security features`` and select the option ``Enable Trusted Execution Environment (TEE)`` to enable Trusted Execution Environment.
* Set other menuconfig options as required. These options have default values which could be updated as per the requirement.

  - To update the TEE text section size, select and update the option ``ESP-TEE: IRAM region size``.
  - To update the TEE data section size, select and update the option ``ESP-TEE: DRAM region size``.
  - To update the TEE task stack size, select and update the option ``ESP-TEE: Stack size``.
  - To update the TEE interrupt stack size, select and update the option ``ESP-TEE: Interrupt Stack size``.

* To enable the TEE test cases, select the option ``ESP-TEE: Enable Test Mode``.
* To enable the TEE debug logs, select the option ``ESP-TEE: Enable Debug Mode``.
  - TEE debug log verbosity could be selected from the option ``ESP-TEE log verbosity (Debug)``.


TEE: Secure Services
====================

Please refer to the corresponding guides for more details about the secure services -

#. :doc:`Secure Storage <tee_sec_storage>`
#. :doc:`Attestation <tee_attestation>`
#. :doc:`Over-the-Air Updates (OTA) <tee_ota>`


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
