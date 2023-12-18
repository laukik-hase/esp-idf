# SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
# SPDX-License-Identifier: Unlicense OR CC0-1.0
import logging
import os

import pytest
from pytest_embedded import Dut


@pytest.mark.esp32s3
@pytest.mark.generic
def test_example_tee_basic(dut: Dut) -> None:
    binary_file = os.path.join(dut.app.binary_path, 'tee_basic.bin')
    bin_size = os.path.getsize(binary_file)
    logging.info('tee_basic_bin_size : {}KB'.format(bin_size // 1024))
    # start test
    dut.expect('AES-256-CBC operations in TEE', timeout=30)
    dut.expect('AES encryption successful!', timeout=30)
    dut.expect('TEE: Secure service call for AES-256-CBC operation from World 0', timeout=30)
    dut.expect('AES decryption successful!', timeout=30)
