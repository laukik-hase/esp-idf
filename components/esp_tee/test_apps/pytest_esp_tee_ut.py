# SPDX-FileCopyrightText: 2023 Espressif Systems (Shanghai) CO LTD
# SPDX-License-Identifier: Apache-2.0
import pytest
from pytest_embedded_idf import IdfDut

CONFIGS = [
    'default',
    'icache_32kb',
]


@pytest.mark.esp32s3
@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS, indirect=True)
def test_esp_tee(dut: IdfDut) -> None:
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('![panic]')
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
def test_esp_tee_store_prohibited(dut: IdfDut) -> None:
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('"Test StoreProhibited from TEE"')
    dut.expect_exact('Secure exception occurred')
    dut.expect_exact("Guru Meditation Error: Core 0 panic'ed (StoreProhibited)")


@pytest.mark.esp32s3
@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS, indirect=True)
def test_esp_tee_illegal_instr(dut: IdfDut) -> None:
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('"Test IllegalInstruction from TEE"')
    dut.expect_exact('Secure exception occurred')
    dut.expect_exact("Guru Meditation Error: Core 0 panic'ed (IllegalInstruction)")


@pytest.mark.esp32s3
@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS, indirect=True)
def test_esp_tee_instr_fetch_prohibited(dut: IdfDut) -> None:
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('"Test InstrFetchProhibited from TEE"')
    dut.expect_exact('Secure exception occurred')
    dut.expect_exact("Guru Meditation Error: Core 0 panic'ed (InstrFetchProhibited)")
