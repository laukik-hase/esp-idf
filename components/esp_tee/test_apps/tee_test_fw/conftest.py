# SPDX-FileCopyrightText: 2022-2024 Espressif Systems (Shanghai) CO LTD
# SPDX-License-Identifier: Apache-2.0
# pylint: disable=W0621  # redefined-outer-name
import os

import pytest
from _pytest.fixtures import FixtureRequest
from _pytest.monkeypatch import MonkeyPatch
from pytest_embedded_idf.app import FlashFile
from pytest_embedded_idf.serial import IdfSerial
from pytest_embedded_serial_esp.serial import EspSerial


# This is a custom IdfSerial class to support custom functionality
# which is required only for this test
class TEESerial(IdfSerial):
    def __init__(self, *args, **kwargs) -> None:  # type: ignore
        super().__init__(*args, **kwargs)

    @EspSerial.use_esptool(hard_reset_after=False)
    def flash_with_test_tee_img(self) -> None:
        # Backing up self.app.flash files original value
        prev_flash_files = self.app.flash_files

        # Flashing other binaries
        self.app.flash_settings['encrypt'] = False
        self.flash()

        # Erase the passive partition
        self.erase_partition('ota_1')

        tee_bin_path = os.path.join(self.app.binary_path, 'esp_tee', 'esp_tee.bin')
        offs_t = self.app.partition_table['ota_1']['offset']

        flash_files = []
        flash_files.append(
            FlashFile(
                offs_t,
                tee_bin_path,
                False,
            )
        )

        self.app.flash_files = flash_files
        self.app.flash_settings['encrypt'] = False
        self.flash()

        # Restore self.app.flash files to original value
        self.app.flash_files = prev_flash_files

    @EspSerial.use_esptool(hard_reset_after=False)
    def flash_with_empty_secure_storage(self) -> None:
        # Flashing other binaries
        self.app.flash_settings['encrypt'] = False
        self.flash()

        # Erase the passive partition
        self.erase_partition('secure_storage')


@pytest.fixture(scope='module')
def monkeypatch_module(request: FixtureRequest) -> MonkeyPatch:
    mp = MonkeyPatch()
    request.addfinalizer(mp.undo)
    return mp


@pytest.fixture(scope='module', autouse=True)
def replace_dut_class(monkeypatch_module: MonkeyPatch) -> None:
    monkeypatch_module.setattr('pytest_embedded_idf.IdfSerial', TEESerial)
