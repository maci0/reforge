/* SPDX-License-Identifier: BSD-2-Clause */
#include <io.h>
#include <stdint.h>
#include "sunxi_can.h"

void can_clk_control(uint32_t can_id, vaddr_t ccu_reg, uint32_t enable)
{
	uint32_t val = io_read32(ccu_reg);

	val &= ~(1U << can_id);
	val |= enable << can_id;
	io_write32(ccu_reg, val);
}

void can_reset_control(uint32_t can_id, vaddr_t ccu_reg, uint32_t enable)
{
	uint32_t val = io_read32(ccu_reg);
	uint32_t shift = can_id + 16U;

	val &= ~(1U << shift);
	val |= enable << shift;
	io_write32(ccu_reg, val);
}

void can_gpio_config(uint32_t can_id, vaddr_t gpio_base)
{
	if (can_id == 0) {
		uint32_t val = io_read32(gpio_base + 0x30);

		val &= ~0xff00U;
		val |= 0x8800U;
		io_write32(gpio_base + 0x30, val);
	}
}

void can_set_mode_real(vaddr_t base, uint32_t mode)
{
	uint32_t val;

	io_write32(base + 0x28, 0);
	io_write32(base + 0x2c, 0xffffffffU);
	io_write32(base + 0x1c, 0);
	if (mode & 0x10U)
		io_write32(base + 0x10, 0xffU);
	else
		io_write32(base + 0x10, 0x7fU);

	val = io_read32(base);
	if (mode & 0x1U)
		val |= 0x4U;
	else if (mode & 0x2U)
		val |= 0x2U;
	io_write32(base, val);
}
