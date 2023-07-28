# SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
# SPDX-License-Identifier: Apache-2.0
import pytest
from pytest_embedded_idf import IdfDut

CONFIGS = [
    'default',
    'icache_32kb',
]

SECURE_EXCEPTION_REASONS = [
    'StoreProhibited',
    'IllegalInstruction',
    'InstrFetchProhibited',
]


@pytest.mark.esp32s3
@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS, indirect=True)
def test_esp_tee(dut: IdfDut) -> None:
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('[basic]')
    dut.expect_unity_test_output(timeout=120)


@pytest.mark.esp32s3
@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS, indirect=True)
def test_esp_tee_pms_violation(dut: IdfDut) -> None:
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('[panic][pms_violation]')
    dut.expect('Guru Meditation Error: Illegal IRAM access')


@pytest.mark.esp32s3
@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS, indirect=True)
def test_esp_tee_secure_exceptions(dut: IdfDut) -> None:
    for rsn in SECURE_EXCEPTION_REASONS:
        dut.expect_exact('Press ENTER to see the list of tests')
        dut.write(f'"Test {rsn} from TEE"')
        dut.expect_exact('Secure exception occurred')
        dut.expect_exact(f"Guru Meditation Error: Core 0 panic'ed ({rsn})")


@pytest.mark.esp32s3
@pytest.mark.generic
@pytest.mark.parametrize('config', ['flash_op'], indirect=True)
def test_esp_tee_flash_read_write_erase(dut: IdfDut) -> None:
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('[flash]')
    dut.expect_unity_test_output(timeout=120)
