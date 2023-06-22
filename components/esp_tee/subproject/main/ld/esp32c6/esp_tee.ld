/*
 * SPDX-FileCopyrightText: 2021-2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

MEMORY
{
  iram_tee_seg (RWX) :                   org = 0x40800000, len = 0x8000
  dram_tee_seg (RW)  :                   org = 0x40808000, len = 0x8000
}

/* Default entry point: */
ENTRY(esp_tee_init);

_tee_heap_size = 0x2000;

SECTIONS
{
  .tee_vectors :
  {
   . = ALIGN(4);
   _tee_vec_start = ABSOLUTE(.);
   ASSERT(ABSOLUTE(.) % 0x100 == 0, "vector address must be 256 byte aligned");
   KEEP (*(.exception_vectors.text))
   . = ALIGN(4);
   _invalid_pc_placeholder = ABSOLUTE(.);
   _tee_vec_end = ABSOLUTE(.);

/*  } > iram_tee_seg

  .text :
  {
   . = ALIGN(4);*/
   _tee_iram_start = ABSOLUTE(.);
   *libesp_tee.a:esp_tee_init.*(.literal .text .literal.* .text.*)
   *(.literal .text .literal.* .text.* .stub .gnu.warning .gnu.linkonce.literal.* .gnu.linkonce.t.*.literal .gnu.linkonce.t.*)
   _tee_iram_end = ABSOLUTE(.);
  } > iram_tee_seg

  .dram0.bss (NOLOAD) :
  {
    . = ALIGN (8);
    _tee_dram_start = ABSOLUTE(.);
    _bss_start = ABSOLUTE(.);
    *(.bss)
    *(.bss.*)
    . = ALIGN (8);
    _bss_end = ABSOLUTE(.);
  } > dram_tee_seg

  .dram0.data :
  {
    _data_start = ABSOLUTE(.);
    *(.data)
    *(.data.*)
    _data_end = ABSOLUTE(.);
   } > dram_tee_seg

  .dram0.rodata :
  {
    _rodata_start = ABSOLUTE(.);
    *(.rodata)
    *(.rodata.*)
    _rodata_end = ABSOLUTE(.);
    _tee_dram_end = ABSOLUTE(.);
  } > dram_tee_seg

  .dram0.heap :
  {
    . = ALIGN (8);
    _heap_start = ABSOLUTE(.);
    . = _tee_heap_size;
    _heap_end = ABSOLUTE(.);
  } > dram_tee_seg
  __stack = _tee_dram_start + 0x3C00 - 16;
  __int_stack = _tee_dram_start + 0x4000 -16;
}

PROVIDE ( esp_tee_app_config        =  0x40810254);
