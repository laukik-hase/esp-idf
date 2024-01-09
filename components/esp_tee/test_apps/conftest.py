# SPDX-FileCopyrightText: 2022-2024 Espressif Systems (Shanghai) CO LTD
# SPDX-License-Identifier: Apache-2.0

# pylint: disable=W0621  # redefined-outer-name

import os
import sys

import pytest
from _pytest.fixtures import FixtureRequest
from _pytest.monkeypatch import MonkeyPatch
from pytest_embedded_idf.app import FlashFile
from pytest_embedded_idf.serial import IdfSerial
from pytest_embedded_serial_esp.serial import EspSerial

try:
    from parttool import PartitionType, ParttoolTarget
except ImportError:
    COMPONENTS_PATH = os.path.expandvars(os.path.join('$IDF_PATH', 'components'))
    PARTTOOL_DIR = os.path.join(COMPONENTS_PATH, 'partition_table')
    sys.path.append(PARTTOOL_DIR)
    from parttool import PartitionType, ParttoolTarget


# This is a custom IdfSerial class to support custom functionality
# which is required only for this test
class TEESerial(IdfSerial):
    def __init__(self, *args, **kwargs) -> None:  # type: ignore
        super().__init__(*args, **kwargs)

    @EspSerial.use_esptool(hard_reset_after=False)
    def flash_with_test_tee_img(self) -> None:
        # Setting up the serial port
        self.esp_port = os.getenv('ESPPORT')
        if self.esp_port is None:
            raise RuntimeError('ESPPORT not specified')

        # Backing up self.app.flash files original value
        prev_flash_files = self.app.flash_files

        # Flashing other binaries
        self.app.flash_settings['encrypt'] = False
        self.flash()

        # Erase the passive partition
        self.erase_partition('ota_1')

        target = ParttoolTarget(self.esp_port)
        ota_1 = PartitionType('app', 'ota_1')
        ota_1_info = target.get_partition_info(ota_1)

        tee_path = os.path.join(self.app.binary_path, 'esp_tee', 'esp_tee.bin')
        offs_t = ota_1_info.offset

        flash_files = []
        flash_files.append(
            FlashFile(
                offs_t,
                tee_path,
                False,
            )
        )

        self.app.flash_files = flash_files
        self.app.flash_settings['encrypt'] = False
        self.flash()

        # Restore self.app.flash files to original value
        self.app.flash_files = prev_flash_files

    @EspSerial.use_esptool(hard_reset_after=False)
    def flash_with_empty_secure_enclave(self) -> None:
        # Setting up the serial port
        self.esp_port = os.getenv('ESPPORT')
        if self.esp_port is None:
            raise RuntimeError('ESPPORT not specified')

        # Flashing other binaries
        self.app.flash_settings['encrypt'] = False
        self.flash()

        # Erase the passive partition
        self.erase_partition('secure_enclave')


@pytest.fixture(scope='module')
def monkeypatch_module(request: FixtureRequest) -> MonkeyPatch:
    mp = MonkeyPatch()
    request.addfinalizer(mp.undo)
    return mp


@pytest.fixture(scope='module', autouse=True)
def replace_dut_class(monkeypatch_module: MonkeyPatch) -> None:
    monkeypatch_module.setattr('pytest_embedded_idf.IdfSerial', TEESerial)
