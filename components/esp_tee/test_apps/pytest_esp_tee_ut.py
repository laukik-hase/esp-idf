# SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
# SPDX-License-Identifier: Apache-2.0
from enum import Enum

import pytest
from pytest_embedded_idf import IdfDut

CONFIGS_DEFAULT = [
    pytest.param('default', marks=[pytest.mark.esp32s3, pytest.mark.esp32c6])
]

EXC_CHECKS_STORE_PROHIBITED = {
    'esp32s3': [
        ('StoreProhibited', 'Text memory', 'Illegal IRAM access'),
        ('StoreProhibited', 'Illegal memory', 'StoreProhibited'),
    ],
    'esp32c6': [
        ('StoreProhibited', 'Reserved memory', 'Store access fault'),
        ('StoreProhibited', 'Text memory', 'Store access fault'),
        ('StoreProhibited', 'Illegal memory', 'Store access fault'),
    ],
}

EXC_CHECKS_INSTR_FETCH_PROHIBITED = {
    'esp32s3': [
        ('InstrFetchProhibited', 'Stack memory', 'InstructionFetchError'),
        ('InstrFetchProhibited', 'Heap memory', 'InstructionFetchError'),
        ('InstrFetchProhibited', 'Illegal memory', 'InstrFetchProhibited'),
    ],
    'esp32c6': [
        ('InstrFetchProhibited', 'Stack memory', 'Instruction access fault'),
        ('InstrFetchProhibited', 'Heap memory', 'Instruction access fault'),
        ('InstrFetchProhibited', 'Illegal memory', 'Instruction access fault'),
    ],
}

EXC_CHECKS_APM_VIOLATION = ['AES', 'eFuse']

# ---------------- TEE default tests ----------------


@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS_DEFAULT, indirect=True)
def test_esp_tee(dut: IdfDut) -> None:
    dut.run_all_single_board_cases(group='basic')


@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS_DEFAULT, indirect=True)
def test_esp_tee_crypto_aes(dut: IdfDut) -> None:
    dut.run_all_single_board_cases(group='aes')
    dut.run_all_single_board_cases(group='aes-gcm')


@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS_DEFAULT, indirect=True)
def test_esp_tee_crypto_sha(dut: IdfDut) -> None:
    dut.run_all_single_board_cases(group='mbedtls')
    dut.run_all_single_board_cases(group='hw_crypto')
    dut.run_all_single_board_cases(group='hmac')


# NOTE: Stress testing the AES performance test on ESP32-C6
@pytest.mark.esp32c6
@pytest.mark.generic
@pytest.mark.parametrize('config', ['default'], indirect=True)
def test_esp_tee_aes_perf(dut: IdfDut) -> None:
    # start test
    for i in range(24):
        if not i:
            dut.expect_exact('Press ENTER to see the list of tests')
        else:
            dut.expect_exact("Enter next test, or 'enter' to see menu")
        dut.write('"mbedtls AES performance"')
        dut.expect_unity_test_output(timeout=60)


@pytest.mark.esp32s3
@pytest.mark.generic
@pytest.mark.parametrize('config', ['icache_32kb_esp32s3'], indirect=True)
def test_esp_tee_icache_32kb_esp32s3(dut: IdfDut) -> None:
    dut.run_all_single_board_cases(group='basic')

# ---------------- TEE Exceptions generation Tests ----------------


@pytest.mark.esp32s3
@pytest.mark.generic
@pytest.mark.parametrize('config', ['default'], indirect=True)
def test_esp_tee_pms_violation(dut: IdfDut) -> None:
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('[pms_violation]')
    exc = dut.expect(r"Core ([01]) panic\'ed \(([^)]+)\)", timeout=30).group(2).decode()
    if exc != 'Illegal IRAM access':
        raise RuntimeError('Incorrect exception received!')


@pytest.mark.esp32c6
@pytest.mark.generic
@pytest.mark.parametrize('config', ['default'], indirect=True)
def test_esp_tee_apm_violation(dut: IdfDut) -> None:
    for check in EXC_CHECKS_APM_VIOLATION:
        dut.expect_exact('Press ENTER to see the list of tests')
        dut.write(f'"Test APM violation interrupt: {check}"')
        exc = dut.expect(r"Core ([01]) panic\'ed \(([^)]+)\)", timeout=30).group(2).decode()
        if exc != 'Authority exception':
            raise RuntimeError('Incorrect exception received!')


@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS_DEFAULT, indirect=True)
def test_esp_tee_illegal_instruction(dut: IdfDut) -> None:
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write(f'"Test IllegalInstruction from TEE"')
    exc = dut.expect(r"Core ([01]) panic\'ed \(([^)]+)\)", timeout=30).group(2).decode()
    if exc not in ['IllegalInstruction', 'Illegal instruction']:  # [Xtensa, RISC-V]
        raise RuntimeError('Incorrect exception received!')


def check_exception_gen(dut: IdfDut, exc_gen_list: dict) -> None:
    for check in exc_gen_list[dut.target]:
        dut.expect_exact('Press ENTER to see the list of tests')
        dut.write(f'"Test {check[0]} from TEE: {check[1]}"')
        exc = dut.expect(r"Core ([01]) panic\'ed \(([^)]+)\)", timeout=30).group(2).decode()
        if exc != check[2]:
            raise RuntimeError('Incorrect exception received!')


@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS_DEFAULT, indirect=True)
def test_esp_tee_store_prohibited(dut: IdfDut) -> None:
    check_exception_gen(dut, EXC_CHECKS_STORE_PROHIBITED)


@pytest.mark.generic
@pytest.mark.parametrize('config', CONFIGS_DEFAULT, indirect=True)
def test_esp_tee_instr_fetch_prohibited(dut: IdfDut) -> None:
    check_exception_gen(dut, EXC_CHECKS_INSTR_FETCH_PROHIBITED)

# ---------------- TEE Local OTA tests ----------------


@pytest.mark.esp32s3
@pytest.mark.esp32c6
@pytest.mark.generic
@pytest.mark.parametrize('config', ['ota'], indirect=True)
def test_esp_tee_ota_negative(dut: IdfDut) -> None:
    # start test
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('[ota_neg_1]')
    dut.expect_unity_test_output(timeout=120)

    # erasing TEE otadata
    dut.serial.erase_partition('tee_otadata')


@pytest.mark.esp32s3
@pytest.mark.esp32c6
@pytest.mark.generic
@pytest.mark.parametrize('config', ['ota'], indirect=True)
@pytest.mark.parametrize('skip_autoflash', ['y'], indirect=True)
def test_esp_tee_ota_corrupted_img(dut: IdfDut) -> None:
    # Flashing the TEE app to the non-secure app's passive partition
    dut.serial.flash_with_test_tee_img()

    # start test
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('"Test TEE OTA - Corrupted image"')
    dut.expect_unity_test_output(timeout=120)

    # erasing TEE otadata
    dut.serial.erase_partition('tee_otadata')


class TeeOtaStage(Enum):
    PRE = 1
    BEGIN = 2
    REBOOT = 3


def tee_ota_stage_checks(dut: IdfDut, stage: TeeOtaStage, offset: str) -> None:
    if stage == TeeOtaStage.PRE:
        dut.expect(f'Loaded TEE app from partition at offset {offset}', timeout=30)
        dut.expect('Current image already has been marked VALID or its state is UNDEFINED!', timeout=30)
    elif stage == TeeOtaStage.BEGIN:
        dut.expect('Starting TEE OTA...', timeout=30)
        dut.expect('Running partition - Subtype: 0x0', timeout=30)
        dut.expect_exact(f'Next partition - Subtype: 0x1 (Offset: {offset})', timeout=30)
    elif stage == TeeOtaStage.REBOOT:
        dut.expect(f'Loaded TEE app from partition at offset {offset}', timeout=30)
        dut.expect_exact('Press ENTER to see the list of tests')
    else:
        raise ValueError('Undefined stage!')


@pytest.mark.esp32s3
@pytest.mark.esp32c6
@pytest.mark.generic
@pytest.mark.parametrize('config', ['ota'], indirect=True)
@pytest.mark.parametrize('skip_autoflash', ['y'], indirect=True)
def test_esp_tee_ota_reboot_without_ota_end(dut: IdfDut) -> None:
    # Flashing the TEE app to the non-secure app's passive partition
    dut.serial.flash_with_test_tee_img()

    # pre-test checks
    tee_ota_stage_checks(dut, TeeOtaStage.PRE, '0x10000')

    # start test
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('"Test TEE OTA - Reboot without ending OTA"')

    # OTA begin checks
    tee_ota_stage_checks(dut, TeeOtaStage.BEGIN, '0x30000')

    # after reboot
    tee_ota_stage_checks(dut, TeeOtaStage.REBOOT, '0x10000')

    # erasing TEE otadata
    dut.serial.erase_partition('tee_otadata')


@pytest.mark.esp32s3
@pytest.mark.esp32c6
@pytest.mark.generic
@pytest.mark.parametrize('config', ['ota'], indirect=True)
@pytest.mark.parametrize('skip_autoflash', ['y'], indirect=True)
def test_esp_tee_ota_valid_img(dut: IdfDut) -> None:
    # Flashing the TEE app to the non-secure app's passive partition
    dut.serial.flash_with_test_tee_img()

    # pre-test checks
    tee_ota_stage_checks(dut, TeeOtaStage.PRE, '0x10000')

    # start test
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('[ota_valid_img]')

    # OTA begin checks
    tee_ota_stage_checks(dut, TeeOtaStage.BEGIN, '0x30000')
    dut.expect('TEE OTA update successful!', timeout=30)

    # after reboot 1
    tee_ota_stage_checks(dut, TeeOtaStage.REBOOT, '0x30000')

    # resetting device to check for image validity
    dut.serial.hard_reset()

    # after reboot 2
    dut.expect('TEE otadata - Current image state: VALID/UNDEFINED', timeout=30)
    tee_ota_stage_checks(dut, TeeOtaStage.REBOOT, '0x30000')

    # erasing TEE otadata
    dut.serial.erase_partition('tee_otadata')


@pytest.mark.esp32s3
@pytest.mark.esp32c6
@pytest.mark.generic
@pytest.mark.parametrize('config', ['ota'], indirect=True)
@pytest.mark.parametrize('skip_autoflash', ['y'], indirect=True)
def test_esp_tee_ota_rollback(dut: IdfDut) -> None:
    # Flash image
    dut.serial.flash()

    # pre-test checks
    tee_ota_stage_checks(dut, TeeOtaStage.PRE, '0x10000')

    # start test
    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('[ota_rollback]')

    # OTA begin checks
    tee_ota_stage_checks(dut, TeeOtaStage.BEGIN, '0x30000')
    dut.expect('TEE OTA update successful!', timeout=30)

    # after reboot 1
    dut.expect('TEE otadata - Current image state: NEW', timeout=10)
    dut.expect('Loaded TEE app from partition at offset 0x30000', timeout=10)
    rst_rsn = dut.expect(r'rst:(0x[0-9A-Fa-f]+) \(([^)]+)\)', timeout=30).group(2).decode()
    # NOTE: LP_WDT_SYS is for ESP32-C6 case as bootloader fails to load the dummy TEE app
    if rst_rsn not in ['RTCWDT_RTC_RST', 'LP_WDT_SYS']:
        raise RuntimeError('Incorrect reset reason observed after TEE image failure!')

    # after rollback
    dut.expect('TEE otadata - Current image state: PENDING_VERIFY', timeout=30)
    tee_ota_stage_checks(dut, TeeOtaStage.REBOOT, '0x10000')

    # erasing TEE otadata
    dut.serial.erase_partition('tee_otadata')

# ---------------- TEE Secure Storage tests ----------------


@pytest.mark.esp32s3
@pytest.mark.esp32c6
@pytest.mark.generic
@pytest.mark.parametrize('config', ['ota'], indirect=True)
def test_esp_tee_secure_storage(dut: IdfDut) -> None:
    dut.run_all_single_board_cases(group='secure_storage')


# TODO: (ESP32-S3) Flash PMS violations reset the CPU before printing the debug information
@pytest.mark.esp32s3
@pytest.mark.esp32c6
@pytest.mark.generic
@pytest.mark.parametrize('config', ['ota'], indirect=True)
@pytest.mark.parametrize('skip_autoflash', ['y'], indirect=True)
def test_esp_tee_secure_storage_exc(dut: IdfDut) -> None:
    # Flash image and erase the secure_storage partition
    dut.serial.flash_with_empty_secure_storage()

    dut.expect_exact('Press ENTER to see the list of tests')
    dut.write('[secure_storage_neg]')
    if dut.target == 'esp32s3':
        dut.expect(r'Non-secure exception occurred on Core ([01])')
    else:
        dut.expect('Illegal access to the protected TEE memory space')
        exc = dut.expect(r"Core ([01]) panic\'ed \(([^)]+)\)", timeout=30).group(2).decode()
        if exc != 'Illegal instruction':
            raise RuntimeError('Incorrect exception received!')


# ---------------- TEE Attestation tests ----------------


@pytest.mark.esp32s3
@pytest.mark.generic
@pytest.mark.parametrize('config', ['ota'], indirect=True)
@pytest.mark.parametrize('skip_autoflash', ['y'], indirect=True)
def test_esp_tee_attestation(dut: IdfDut) -> None:
    # Flash image and erase the secure_storage partition
    dut.serial.flash_with_empty_secure_storage()

    # start test
    dut.run_all_single_board_cases(group='attestation')
