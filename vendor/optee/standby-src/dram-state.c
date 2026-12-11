#include "dram-state.h"

uint32_t standby_saved_sp __attribute__((section(".bss.standby_saved_sp")));
/* Allwinner mctl_standby declares `static unsigned int reg[110];` (440 bytes, 0x1b8),
 * bumped from `reg[100]` (D1 sun20iw1p1 mctl_standby-sun8iw20.S) when reg[100..105] were added;
 * confirmed by DWARF in Allwinner mctl_standby-sun300iw1p1.c (DW_AT_upper_bound: 109). */
uint32_t standby_dram_state[110] __attribute__((section(".bss.standby_dram_state")));
