ESP-TEE: Secure Storage
=======================

Overview
--------

- The TEE Secure Storage service offers a persistent storage for securely holding sensitive data, such as cryptographic keys, cloud credentials or any other general-purpose information. It utilizes a dedicated flash partition of type ``data`` and subtype ``tee_sec_stg``. The confidentiality and integrity of the data is ensured by the TEE.
- For enhanced security, data stored in the secure storage could be encrypted using a device-specific encryption key with AES-256-GCM algorithm. Additionally, secure storage provides the interface to securely sign messages in the TEE using the key material present in the secure storage.
- Each data object within the TEE secure storage is encapsulated in a structured format, comprising the metadata and actual data. Metadata is represented by the :cpp:type:`sec_stg_metadata_t` structure, which contains details related to the data stored in a specific slot of the storage. These details include information such as the owner, slot ID, data length, encryption parameters, etc.

Metadata format
^^^^^^^^^^^^^^^

.. code-block:: c

    #define IV_LEN   (12)
    #define TAG_LEN  (16)

    typedef struct {
      /* Application ID defining the data ownership */
      uint16_t owner_id;
      /* Slot ID for corresponding owner ID */
      uint16_t slot_id;
      /* Reserved for the future */
      uint8_t reserved[2];
      /* IV for the encryption algorithm, if encryption is enabled */
      uint8_t iv[IV_LEN];
      /* TAG for the encryption algorithm, if encryption is enabled */
      uint8_t tag[TAG_LEN];
      /* Data length */
      uint16_t data_len;
    } sec_stg_metadata_t;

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
