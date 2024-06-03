ESP-TEE: Over-the-Air Updates (OTA)
===================================

Overview
--------

- The OTA update mechanism allows a device to update itself based on data received while the normal firmware is running (for example, over Wi-Fi or Bluetooth).

- While OTA updates for application images are extensively documented :doc:`here <../../api-reference/system/ota>`, this section specifically details how OTA updates for the TEE image are securely managed.

- TEE OTA requires configuring the partition table of the device with at least two TEE OTA app slot partitions (i.e., ``tee_0`` and ``tee_1``) and a TEE OTA Data Partition (type ``data`` and subtype ``tee_otadata``).

    .. figure:: ../../../_static/esp_tee/esp_tee_ota_flash_partitions.png
        :align: center
        :alt: ESP TEE OTA Flash Partition
        :figclass: align-center

        Sample flash partition layout with TEE and application OTA support

Process
-------

#. Retrieve the current running TEE partition from *tee_otadata*.

#. Download and write the new firmware to the alternate slot.

   - The non-secure app will download the TEE OTA update. It does not have permission to write to the TEE flash region and thus, will issue service calls to first erase and then write the new TEE firmware to the flash.

#. Updating the TEE OTA data partition

   - Erase the first *tee_otadata* sector in flash and update the first *tee_otadata* flash sector with the new data with boot partition set to the new partition and state ``NEW``.

   - Erase the second *tee_otadata* flash sector and update its contents.

#. Reboot

Bootup Flow and Image Rollback
------------------------------

#. The new TEE application is successfully downloaded, and the corresponding partition is set as the new bootable partition with the state ``NEW``. This means that the application is new and should be monitored during its first boot. The system is then rebooted.
#. The bootloader will verify the magic and the CRC of the first sector in the *tee_otadata* partition. If invalid, the second sector will be used.
#. If the application state is ``PENDING_VERIFY``, it will be overwritten to ``INVALID``. The bootloader will not select any image marked as ``INVALID`` for booting.
#. If the application state is ``NEW``, it will be overwritten to ``PENDING_VERIFY``. This means that the application requires a confirmation to be considered as operable. If this does not happen and a reboot occurs, the state will be overwritten to ``INVALID`` and this application will no longer be able to boot, i.e., there will be a rollback to the previous working application.
#. The new TEE application starts executing, but it needs a self-test to confirm its operability. As we reach the point of entry of the non-secure app, we consider the rollback self-test to be successful. The application is then marked as valid (state ``VALID``) and selected across further reboots if there are no updates to the device.
#. If the self-test fails - the device did not reach the non-secure app entry point as there was some issue with the TEE image. This is considered as a critical exception and the device will reboot.

  .. note::

    - Any partition flashed serially will be automatically as valid during its first boot.

    - If the first *tee_otadata* sector is valid but does not match with a valid second *tee_otadata* sector (or vice versa), it is the responsibility of the bootloader to make the *tee_otadata* sectors the same before handing control to TEE.

    - If :ref:`Secure Boot <secure_boot-guide>` is enabled, the bootloader will verify the TEE and the non-secure app.


    .. figure:: ../../../_static/esp_tee/esp_tee_ota_flow.png
        :align: center
        :alt: ESP TEE OTA Flow
        :figclass: align-center

        TEE OTA process flow

API Reference
-------------

.. include-build-file:: inc/esp_tee_ota_ops.inc
