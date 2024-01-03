# SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
# SPDX-License-Identifier: Unlicense OR CC0-1.0
import logging
import os

import pytest
from pytest_embedded import Dut


@pytest.mark.esp32s3
@pytest.mark.esp32c6
@pytest.mark.generic
def test_example_tee_secure_enclave(dut: Dut) -> None:
    binary_file = os.path.join(dut.app.binary_path, 'tee_secure_enclave.bin')
    bin_size = os.path.getsize(binary_file)
    logging.info('tee_secure_enclave_bin_size : {}KB'.format(bin_size // 1024))
    # start test
    dut.expect('TEE Secure Enclave', timeout=30)
    dut.expect('Signature verified successfully', timeout=30)
