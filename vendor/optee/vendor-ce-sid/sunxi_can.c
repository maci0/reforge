/* SPDX-License-Identifier: BSD-2-Clause */
#include <io.h>
#include <mm/core_memprot.h>
#include <stdint.h>
#include <trace.h>
#include <tee_api_defines.h>
#include "sunxi_efuse.h"
#include "sunxi_can.h"

#define CAN_MAX_NUM		2U
#define CAN_CHIP_ID_T113	0x6000U
#define CAN_GPIO_PA		0x02000000U
#define CAN_CCU_BGR_PA		0x0200192cU
#define CAN0_PA			0x02504000U
#define CAN1_PA			0x02504400U
#define CAN_REG_SIZE		0x400U

#define CAN_SUBCMD_SET_MODE	0xffff0001U
#define CAN_SUBCMD_INIT		0xffff0002U
#define CAN_SUBCMD_RESET_DEASSERT 0xffff0003U
#define CAN_SUBCMD_CLK_ENABLE	0xffff0004U
#define CAN_SUBCMD_RESET_ASSERT	0xffff0005U
#define CAN_SUBCMD_CLK_DISABLE	0xffff0006U
#define CAN_SUBCMD_GPIO_CFG	0xffff0007U
#define CAN_SUBCMD_GET_BASE	0xffff0008U

static vaddr_t can_gpio_base;
static vaddr_t can_ctrl_base[CAN_MAX_NUM];
static vaddr_t can_ccu_base;

int can_check_chip_id(uint32_t chip_id)
{
	uint32_t id = sid_sram_read(0) & 0xffffU;

	if (id != chip_id)
		return (int)TEE_ERROR_BAD_FORMAT;
	return 0;
}

int can_check_config(uint32_t can_id, uint32_t gpio_pa, uint32_t can_pa,
		     uint32_t ccu_pa)
{
	if (can_id >= CAN_MAX_NUM) {
		trace_printf(__func__, 178, TRACE_ERROR, true,
			     "*** no support can%d ***\n", can_id);
		return -1;
	}

	if (!can_gpio_base)
		can_gpio_base = (vaddr_t)phys_to_virt_io(gpio_pa);
	if (!can_ctrl_base[can_id])
		can_ctrl_base[can_id] = (vaddr_t)phys_to_virt_io(can_pa);
	if (!can_ccu_base)
		can_ccu_base = (vaddr_t)phys_to_virt_io(ccu_pa);

	return 0;
}

void can_get_addr(uint32_t can_id, uint32_t *gpio_va, uint32_t *can_va,
		  uint32_t *ccu_va)
{
	*gpio_va = (uint32_t)can_gpio_base;
	*can_va = (uint32_t)can_ctrl_base[can_id];
	*ccu_va = (uint32_t)can_ccu_base;
}

void can_set_mode_dummy(vaddr_t base, uint32_t mode)
{
	uint32_t val;

	io_write32(base + 0x28, 0x00f10001U);
	io_write32(base + 0x2c, 0xafaafaafU);
	io_write32(base + 0x10, 0x30U);

	val = io_read32(base);
	if (mode & 0x1U)
		val |= 0x2U;
	else if (mode & 0x2U)
		val |= 0x4U;
	io_write32(base, val);
}
