***********************************
Trusted Execution Environment (TEE)
***********************************

{IDF_TARGET_SECURE_MODE:default="TEE mode", esp32s3="World0"}

Introduction
============

Trusted Execution Environment (TEE) is a security framework designed to protect security sensitive information on a system from unauthorized access. It creates a parallel execution environment on the system using both Hardware and Software components. The parallel execution environment is known as the Trusted Execution Environment (TEE), while the rest of the system referred as Rich Execution Environment (REE). TEE is responsible for hosting and maintaining security-sensitive information and security services related to this information. The REE can access the functionality of security services through the TEE-provided interface without directly accessing the security-sensitive information.

The ESP TEE framework is designed to run in parallel with FreeRTOS based IDF running as REE. Isolation between TEE and REE is rooted in hardware mechanisms provided by ESP SoC and implemented using software components.


Architecture
============

.. only:: esp32s3

    TEE framework on the {IDF_TARGET_NAME} implemented using two peripherals, World Controller (WCL) and Permission Controller (PMS). World Controller manage two worlds: World0 associated with TEE and World1 associated with REE. Each Master (CPU/DMA) is assigned a world attribute, describing its access to memory and peripherals. Permission Controller plays a role in configuring various memory and peripheral access controls for both worlds (World0 and World1). It provides a mechanism to set and manage permissions, determining what each world can access in terms of memory and peripheral and ensure access is granted accordingly.

.. only:: esp32s3 

    .. figure:: ../../_static/esp_tee_arch.PNG
        :align: center
        :scale: 90%
        :alt: ESP TEE Architecture for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP TEE Architecture for {IDF_TARGET_NAME}

After reset, chip will boot into {IDF_TARGET_SECURE_MODE}. As part of the regular boot sequence, second stage bootloader will fetch and load the TEE image from boot device and handover control to it. TEE image will perform all the secure configuration and perform the first switch to REE as part of the fetch and loading of the Application image. Application image will boot into REE.

    .. figure:: ../../_static/esp_tee_boot_seq.PNG
        :align: center
        :scale: 90%
        :alt: ESP TEE Boot sequence for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP TEE Boot sequence for {IDF_TARGET_NAME}

TEE Components
==============

Hardware Component 
~~~~~~~~~~~~~~~~~~

.. only:: esp32s3

    ----------------------
    World Controller (WCL)
    ----------------------

    World Controller is a hardware peripheral designed to virtualize the two-execution environment: Trusted Execution Environment (TEE) and Rich Execution Environment (REE) on the same Hardware resources. World Controller also tags the system resources (internal and external memory, peripherals etc.) to TEE and REE based on their execution environment requiremnt. It also provides the mechanism to switch execution context between TEE and REE. For more details, see *{IDF_TARGET_NAME} Technical Reference Manual* > *World Controller (WCL)* [`PDF <{IDF_TARGET_TRM_EN_URL}#wcl>`__].

    ---------------------------
    Permission Controller (PMS)
    ---------------------------

    Permission Controller is a hardware peripheral responsible for access management of system resources in the context of TEE and REE. It is used to configure access permissions (Read/Write/Execute) from a master to a target in different scenarios. e.g., when master in TEE or REE state, when target is in TEE or REE state and access operation is Read, Write or Execution or combination of these. Permission Controller configurations help isolate system resources between TEE and REE according to the system's scheme and policy. For more details, see *{IDF_TARGET_NAME} Technical Reference Manual* > *Permission Control (PMS)* [`PDF <{IDF_TARGET_TRM_EN_URL}#pms>`__].

-------------
Secure Memory
-------------

.. only:: esp32s3

    Internal and external memory are partitioned with the assistance of World Controller and Permission Controller into secure and non-secure memory region.
    TEE is granted access to the entire memory region, while REE is restricted from accessing the memory allocated to TEE. Permission Controller is configured to further partition the memory within TEE and REE into Read/Execute only memory for code sections and Read/Write only memory for data sections.


    - **SRAM**

      Secure SRAM is primarily utilized for the execution of TEE code and for runtime data. Permission Controller is configured to further partition secure SRAM into Read/Execute only memory region for the TEE code sections and Read/Write only memory region for TEE data sections. Total size of secure SRAM is divided into code section and data section. The code section size is configurable using the configuration macro ``CONFIG_SECURE_TEE_IRAM_SIZE`` in bytes. Similiarly the data section size is configurable using the configuration macro ``CONFIG_SECURE_TEE_DRAM_SIZE`` in bytes. Data section includes secure service task stack, secure interrupt stack and secure heap.

.. only:: esp32s3

    .. figure:: ../../_static/esp_tee_memory_map.PNG
        :align: center
        :scale: 90%
        :alt: ESP TEE Memory Map for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP TEE Memory Map for {IDF_TARGET_NAME}

    - **Flash**

      A specific partition in external flash is reserved for TEE. This TEE partition used for various purpose - TEE code xip execution, secure enclave, TEE OTA partition. Permission Controller is configured to protect the TEE partition from access by the REE.

    .. figure:: ../../_static/esp_tee_flash.PNG
        :align: center
        :scale: 70%
        :alt: ESP TEE Flash Memory Map for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP TEE Flash Memory Map for {IDF_TARGET_NAME}

------------------
Secure Peripherals
------------------

Following peripherals will be secure only peripherals.

.. list::

    :esp32s3: - World Controller
    :esp32s3: - Permission Controller
    - AES, SHA, RSA Accelerator
    - HMAC module
    - Digital Signature
    - RNG
    - eFuse
 
Software Component
~~~~~~~~~~~~~~~~~~

------------
TEE Firmware
------------

The main TEE firmware load and execute form the internal secure SRAM. Due to limited available internal secure SRAM, some part of the TEE firmware may be executed out from external flash partition. The TEE firmware manages all secure hardware and software services. The functionalities that the TEE expose to the REE world are implemented as Secure Services. The REE can invoke Secure Service using the provided interface. Currently TEE does not support multitasking and only one session to TEE could be open at a time. It means only one Secure Service can be called at a time and subsequent Secure Service call will be in pending state until the first Secure Service Call returns form the TEE. Secure Service execution could be pre-empted by secure or non-secure interrupts but not by another Secure Service call.

TEE Firmware composed of following components:

* **TEE Initialization**: Initialization involves setting up the World Controller and Permission Controller to establish the isolation line between the TEE and REE. This includes configurations for memory and peripheral separation, initialize secure stacks and heaps, secure vector table and secure service table setup.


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

 - **Custom Secure Service**: These are the optional secure services which are added as part of some configurable TEE value added features, e.g., Secure Enclave, Secure OTA. 

* **Cryptographic support**: TEE supprots HAL and hardware specific implementations for all crypto and secure peripherals for all the supported SoCs as listed in `Secure Peripherals`_. HAL layer could be used by TEE firmware or Secure Service. Some of these HAL layer APIs are also exposed as :ref:`Basic Secure Service <IDF Secure Service>` to REE. TEE also supports mbed TLS cryptographic operations. If enable, all the cryptographic operation initiated by mbed TLS library will invoke TEE secure service.

-------------
TEE Interface
-------------

There are two interface TEE provides to REE world:

1. **Secure Service call interface**: At the interface sits Dispatcher function which receive the request for Trusted Application (TA) execution from REE world. On receiving the request, it parse the input paramters and identify the TA to be called and dispatch the request to it. On completing the TA execution, returns the execution back to the REE world. Following is the TA call trace:

    .. figure:: ../../_static/esp_tee_ss_call_trace.PNG
        :align: center
        :scale: 90%
        :alt: ESP TEE SS Call for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP TEE SS Call for {IDF_TARGET_NAME}

API to call TA from REE application is defined as follows:

 ``uint32_t esp_tee_service_call(int argc, ...)``

 API can except maximum ``ESP_TEE_MAX_INPUT_ARG`` number of arguments as described below:

.. only:: esp32s3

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

* Secure interrupts when CPU is in Trusted World, traps in trusted world NMI interrupt vector.
* Non-secure interrupts when CPU is in Untrusted World, traps in untrusted world by user exception vector.
* Secure interrupt when CPU is in Untrusted World, traps in untrusted world NMI interrupt vector which contains the jump instruction to trusted world NMI vector.
* Non-secure interrupt when CPU is in Trusted World, traps in trusted world user exception vector. Here user exception vector saves the secure context before jumping to the user exce    ption vector in Untrusted World.


TEE Secure Boot
===============

TEE image will be load by 2nd stage bootlaoder from its flash partition and authenticate if Secure Boot is enable.
There is no separate provision to enable the Secure Boot for TEE image. If Secure Boot is enable in IDF and TEE support also enable then
singed TEE image also will be generated durng the build process.
Signing scheme and signing key will be same as for the Application image. For details on Secure Boot please refer <IDF Secure Boot>.

    .. figure:: ../../_static/esp_tee_secure_boot.PNG
        :align: center
        :scale: 90%
        :alt: ESP TEE Secure Boot for {IDF_TARGET_NAME}
        :figclass: align-center

        ESP TEE Secure Boot for {IDF_TARGET_NAME}

Adding Custome Secure Service to TEE
====================================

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
  - To update the TEE nterrupt stack size, select and update the option ``ESP-TEE: Interrupt Stack size``.

* To enable the TEE test cases, select the option ``ESP-TEE: Enable Test Mode``.
* To enable the TEE debug logs, select the option ``ESP-TEE: Enable Debug Mode``.
  - TEE debug log verbosity could be selected from the option ``ESP-TEE log verbosity (Debug)``.


TEE Security Services
=====================

.. _TEE Secure Enclave:

Secure Enclave Serivce
~~~~~~~~~~~~~~~~~~~~~~

TEE Secure Enclave provides a persistent secure storage to hold the security sensitive data. Here data could be cryptographic keys or any other general purpose data. ESP-TEE uses a TEE flash partition to implement the Secure Enclave. Confidentiality and integrity of the data ensure by TEE. As an additional security measure data stored in Secure Enclave could be encrypted by device specific encryption key. Secure Enclave also makes available :ref:`custom secure services <Custom Secure Service>` for REE to access the secure and protected access to the data.
 
------------------------
Secure Enclave Interface
------------------------

REE applications will have protected and indirect access through these secure service APIs:

* :cpp:func:`esp_secure_enclave_init` - Confirm the Secure Enclave presence in flash partition and perform integrity check if required.
* :cpp:func:`esp_secure_enclave_gen_key` - Generate PKC key on behalf of calling REE application and store in the given slot of owner application.
* :cpp:func:`esp_secure_enclave_get_signature` - Generate signature on the given message and signing key. Return the signature to the calling REE application.
* :cpp:func:`esp_secure_enclave_get_pubkey` - Return the corresponding public key of the given slot. 

These secure services internally will call TEE Flash Manager APIs to access the Secure Enclave maintain in external Flash.


-----------------------------
Secure Encalve Storage Object
-----------------------------

Secure Enclave store data which could be a cryptographic key or general purpose data. Data will be encapsulated in a structured format object. Each data object will hold two types of information, actual data and metadata. Metadata will represent the information about data ownership and its location in the Secure Enclave.
Actual data will be raw data of maximum size of ``MAX_SLOT_SIZE``.
Metadata is described by :cpp:type:`sec_enc_metadata_t` structure which packed following details related to data stored in specific slot of the Secure Enclave.

 * ``owner_id`` - Application ID which ownes this data.
 * ``slot_id``  - Slot Id for corresponding Application ID.
 * ``reserved`` - Reserved for future use.
 * ``iv``       - IV in case data is encrypted also.
 * ``tag``      - Tag generted on the data stored in slot.
 * ``data_len`` - Data length in bytes.


.. _TEE Attestation Service:

Attestation Service
~~~~~~~~~~~~~~~~~~~

Attestation service is used by the device to report evidence about its credentials and running state to the Remote Relying Party. The information collected by the Attestation Service is packaged into the format referred as Entity Attestation Token (ETA) according to IETF specification. For security reasons, the Entity Attestation Token is protected cryptographically. Remote Relying Party can verify the ETA authenticity and then make decision about engagement with device based on the content of the ETA.

----------------
Attestation Flow
----------------

    .. figure:: ../../_static/tee_attestation_flow.PNG
        :align: center
        :scale: 90%
        :alt: ESP TEE Attestation Flow
        :figclass: align-center

        ESP TEE Attestation Flow

#. Relying Party sends Attestation Request (AR) to device REE Attestation service with some Challenge/Nonce (Usually random number).
#. REE Attestation Service forwards the request to TEE Attestation Service by invoking secure service call.
#. TEE Attestation Service generates the EAT by collecting all the claim information and packing it as EAT Claim evidence.
#. TEE Attestation generates the signature on the EAT Claim data. It is called Evidence.
#. Signed EAT data described as Evidence, send back to REE Attestation Service.
#. REE Attestation Service replies to Relying Party with Evidence.
#. Attestation Verifier, verify the Evidence. In some case the Relying Party itself can play the role of Attestation Verifier.
#. On successful verification, EAT claims are compared with reference values available with Attestation Verifier.
#. The Relying Party relies on the attestation result and a predefined policy to make decisions about the trustworthiness of the device.

--------------
Claim Evidence
--------------

In response to the Attestation request, device collect various claim information and package them together in JASON format. It is referred as Claim Evidence.

    .. figure:: ../../_static/tee_attestation_evidence.PNG
        :align: center
        :scale: 90%
        :alt: ESP TEE Attestation Evidence
        :figclass: align-center

        ESP TEE Attestation Evidence


------------------------------
Entity Attestation Token (EAT)
------------------------------

This section describes the claim to be used in EAT.

.. list-table:: EAT Header
    :header-rows: 1
    :widths: 20 40
    :align: center

    * - **Claim**
      - **Claim Description**
    * - Magic number
      - To identify the start of the Attestation Token.
    * - Encryption Algorithm
      - Encryption algorithm details if EAT is encrypted.
    * - Signing Algorithm
      - Signing algorithm details if EAT is signed.


.. list-table:: EAT Claim list
    :header-rows: 1
    :widths: 20 40
    :align: center

    * - **Claim**
      - **Claim Description**
    * - Nonce
      - This is the value used in EAT to protect from reply attack. If Attestation is initiated by Replying party, it could be provided by replying party as part of the attestation request.
    * - Client ID
      - Relying party identification.
    * - Device Version
      - Revision number of the device.
    * - Device ID
      - Uniquely identifying the device. May be serial number, ROM revision/HW revision/Chip revision.
    * - Instance ID
      - IAK ID, public key hash.
    * - Certification Reference
      - PSA certification number.
    * - Device State
      - Configure as Release/Dev mode.
    * - Firmware metadata
      - Firmware details,e.g., Firmware type, version and digest. For each firmware in the system, there would be one entry of this type in EAT.


.. _TEE OTA Service:

TEE Over The Air (OTA) Update Service
~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~~

Over The Air update is the mechanism to remotely deliver and update the firmware for a device. :doc:`ESP-IDF OTA update </api-reference/system/ota>` already well documented. This section explains how ESP-IDF OTA update handle securely for TEE when TEE is enabled.


--------------------
TEE OTA Flash Layout
--------------------

    .. figure:: ../../_static/esp_tee_ota_flash_partitions.PNG
        :align: center
        :scale: 90%
        :alt: ESP TEE OTA Flash Partition
        :figclass: align-center

        ESP TEE OTA Flash Partition

-------------------
The TEE OTA Process
-------------------

#. Retrieve the current running TEE partition from tee_otadata.
#. Download and write the new firmware to the alternate slot.

   - The non-secure app will download the TEE OTA update. It does not have permission to write to the TEE flash region and thus, will issue service calls to first erase and then write the new TEE firmware to the flash.

#. Updating the TEE OTA data partition

   - Erase the first tee_otadata sector in flash and update the first tee_otadata flash sector with the new data with boot partition set to the new partition and state NEW.
   - Erase the second tee_otadata flash sector and update its contents.

#. Reboot

~~~~~~~~~~~~~~
Bootup Process
~~~~~~~~~~~~~~

#. The new TEE application is successfully downloaded, and the corresponding partition is set as the new bootable partition with the state NEW. This means that the application is new and should be monitored during its first boot. The system is then rebooted.
#. The bootloader will verify the magic and the CRC of the first sector in the tee_otadata partition. If invalid, the second sector will be used.
#. If the application state is PENDING_VERIFY, it will be overwritten to INVALID. The bootloader will not select any image marked as INVALID for booting.
#. If the application state is NEW, it will be overwritten to PENDING_VERIFY. This means that the application requires a confirmation to be considered as operable. If this does not happen and a reboot occurs, the state will be overwritten to INVALID and this application will no longer be able to boot, i.e., there will be a rollback to the previous working application.
#. The new TEE application starts executing, but it needs a self-test to confirm its operability. As we reach the point of entry of the non-secure app, we consider the rollback self-test to be successful. The application is then marked as valid (state VALID) and selected across further reboots if there are no updates to the device.
#. If the self-test fails - the device did not reach the non-secure app entry point as there was some issue with the TEE image. This is considered as a critical exception and the device will reboot.
#. Notes

   - Any partition flashed serially will be automatically as valid during its first boot.
   - If the first tee_otadata sector is valid but does not match with a valid second tee_otadata sector (or vice versa), it is the responsibility of the bootloader to make the tee_otadata sectors the same before handing control to TEE.
   - If Secure Boot is enabled, the bootloader will verify the TEE and the non-secure app.


    .. figure:: ../../_static/esp_tee_ota_flow.PNG
        :align: center
        :scale: 90%
        :alt: ESP TEE OTA Flow
        :figclass: align-center

        ESP TEE OTA Flow

TEE Examples
============

To demonstrate the functionality of the ESP TEE, it includes some examples locate at the path ``/example``.

1. **TEE BASIC**: This is a basic example of how a TEE can be used to perform encryption securely, using AES encryption algorithm. The REE application invokes a crypto secure service in the TEE to perform the encryption operation. The REE application provides input parameters to the TEE, including the encryption algorithm (AES), mode of operation, initialization vector (IV), plain text data, and a pointer to the output buffer. The TEE secure service accesses the secure key (which is protected within the TEE), performs encryption, and returns the status to the REE application. If the operation was successful, the REE application can collect the encrypted data from the output buffer.


2. **TEE Secure Enclave**: This example exercises the Secure Enclave feature of the TEE. It involves the generation and use of an ECDSA key pair within the secure enclave for signing and verifying messages. It perform follwoing steps:

* Invoke ``esp_secure_enclave_init()`` secure service to initialize secure storage within the TEE.
* Invoke ``esp_secure_enclave_gen_key()`` secure service to generate an ECDSA key pair within the secure enclave and store it at a designated location.
* Generate a signature on a given message by invoking the ``esp_secure_enclave_get_signature()`` secure service. This service uses the ECDSA private key generated in the previous step.
* Invoke ``esp_secure_enclave_get_pubkey()`` secure service to retrieve the ECDSA public key corresponding to the private key generated in step 2.
* Verify the signature received from the TEE side using the public key obtained in step 4.

For more details please refer `TEE Secure Enclave`_.

3. **TEE Secure OTA**: This example describes a secure Over-The-Air (OTA) update process using TEE.  It involves downloading a new TEE image from a remote server, securely writing it to a spare partition within the TEE, and then updating the boot image for subsequent reboots. It perform follwoing steps:

* The REE side of the OTA update process establishes a secure connection with a remote HTTPS server and downloads the new TEE.
* The REE invokes a TEE secure service responsible for writing the downloaded TEE image to the TEE spare partition.
* After successfully writing the TEE image to the spare partition, the device is rebooted.
* During the next reboot, the integrity and authenticity of the TEE image in spare partition is verified.
* If the image passes the verification, it is marked as the default TEE boot image for subsequent boots. If not subsequent boots switch back to previous TEE boot image.

For more details please refer `TEE OTA Service`_.


TEE Unit Test
=============

ESP TEE leverage the `pytest framework for ESP IDF <https://docs.espressif.com/projects/esp-idf/en/latest/{IDF_TARGET_PATH_NAME}/contribute/esp-idf-tests-with-pytest.html>`_ to run the unit test on the target.
Test app for ESP-TEE located at ``/components/esp_tee/test_apps/``.


Limitations
===========

#. TEE framework does not support on SMP mode. Even if SoC support multiple cores, TEE affinity assigns to one specific core.
#. Currently TEE does not support multitasking. Secure Service call to TEE is serialised. If a Secure Service call is already invoked, another Secure Service call to TEE will be in pending state till previous Secure Service call does not return from TEE.
#. When performing flash access operation from TEE, it is required to suspend the scheduler and disable all non-IRAM resident interrupts. This is to prevent concurrent access to flash from multiple cores in the system.

