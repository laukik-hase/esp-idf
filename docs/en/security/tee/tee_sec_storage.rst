ESP-TEE: Secure Storage
=======================

Overview
--------

- The TEE Secure Storage service offers a persistent storage for securely holding sensitive data, such as cryptographic keys, cloud credentials or any other general-purpose information. It utilizes a dedicated flash partition of type ``data`` and subtype ``tee_sec_stg``. The confidentiality and integrity of the data is ensured by the TEE.
- For enhanced security, data stored in the secure storage is encrypted using a device-specific encryption key with ``AES-256-GCM`` algorithm. Additionally, secure storage provides the interface to securely sign messages in the TEE using the key material present in the secure storage.

Internals
---------

- The secure storage partition is 4KB in size, of which only the first half is used for storing data. The partition is divided into slots which hold data objects. Each data object within the TEE secure storage is encapsulated in a structured format, comprising the metadata and actual data.

.. figure:: ../../../_static/esp_tee/tee_sec_stg_part.png
    :align: center
    :scale: 75%
    :alt: TEE Secure storage partition
    :figclass: align-center

    ESP-TEE: Secure Storage partition

- Metadata is represented by the :cpp:type:`sec_stg_metadata_t` structure, which contains details related to the data stored in a specific slot of the storage. These details include information such as the owner, slot ID, data length, encryption parameters, etc.

.. list-table::
    :header-rows: 1
    :widths: 35 65
    :align: center

    * - **Element**
      - **Description**
    * - Owner ID
      - Application ID defining the data ownership
    * - Slot ID
      - Slot ID for corresponding owner ID
    * - Encryption: Initialization Vector (IV)
      - IV for the encryption algorithm
    * - Encryption: Tag
      - Tag for the encryption algorithm
    * - Data Length
      - Actual data length

.. figure:: ../../../_static/esp_tee/tee_sec_stg_metadata.png
    :align: center
    :scale: 75%
    :alt: TEE Secure storage metadata
    :figclass: align-center

    ESP-TEE: Secure Storage Metadata

- Each data object in the secure storage is encrypted as specified in the **AES-GCM based AEAD** encryption policy with a platform instance unique key of length **256 bits**, stored in the eFuse.

.. only:: esp32c6

    - The TEE Secure Storage feature supports two modes (:ref:`CONFIG_SECURE_TEE_SEC_STG_MODE`) for determining which eFuse block stores the encryption key:

        - **Development** Mode: The encryption key is fetched from the eFuse BLK2 (which stores an unique Optional ID and ADC Calibration data).
        - **Release** Mode: The encryption key is stored in eFuse BLK4 - BLK9, depending on the :ref:`CONFIG_SECURE_TEE_SEC_STG_KEY_EFUSE_BLK` Kconfig option.

- All the assets pertaining to the TEE secure storage are protected by the APM peripheral and thus, are inaccessible to the REE application. Any attempt to directly access them would result in a system fault.

.. note::

  - Currently, the TEE secure storage only supports the storage of ``ecdsa_secp256r1`` curve key-pairs (structure given below) and the ``ecdsa_secp256r1_sha256`` signing algorithm. Support for other key material and general-purpose data would be added in the future.

  .. code-block:: c

    #define MAX_ECDSA_SUPPORTED_KEY_LEN   (32)

    typedef struct {
        /* ECDSA curve */
        uint32_t curve;
        /* Private key */
        uint8_t priv_key[MAX_ECDSA_SUPPORTED_KEY_LEN];
        /* Public key */
        uint8_t pub_key[2 * MAX_ECDSA_SUPPORTED_KEY_LEN];
    } sec_enc_key_t;


API Reference
-------------

.. include-build-file:: inc/esp_tee_sec_storage.inc
