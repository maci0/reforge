/* SPDX-License-Identifier: BSD-2-Clause */
#include <stdint.h>
#include <trace.h>
#include <kernel/thread.h>
#include "sunxi_can.h"

#define CAN_MAX_NUM		2U
#define CAN_CHIP_ID_T113	0x6000U
#define CAN_GPIO_PA		0x02000000U
#define CAN_CCU_BGR_PA		0x0200192cU
#define CAN0_PA			0x02504000U
#define CAN1_PA			0x02504400U
#define CAN_REG_SIZE		0x400U

#define CAN_SUBCMD_SET_MODE		0xffff0001U
#define CAN_SUBCMD_INIT			0xffff0002U
#define CAN_SUBCMD_RESET_DEASSERT	0xffff0003U
#define CAN_SUBCMD_CLK_ENABLE		0xffff0004U
#define CAN_SUBCMD_RESET_ASSERT		0xffff0005U
#define CAN_SUBCMD_CLK_DISABLE		0xffff0006U
#define CAN_SUBCMD_GPIO_CFG		0xffff0007U
#define CAN_SUBCMD_GET_BASE		0xffff0008U

static uint32_t smc_can_gpio_va;
static uint32_t smc_can_ccu_va;
static uint32_t smc_can_ctrl_va;

int platform_smc_handle(struct thread_smc_args *args)
{
	uint32_t subcmd = args->a1;
	uint32_t can_id = args->a2;
	uint32_t arg = args->a3;
	int ret = 0;

	trace_printf(__func__, 404, TRACE_DEBUG, true,
		     "*** can msg [0x%x, 0x%x, 0x%x] ***\n",
		     subcmd, can_id, arg);

	if (can_id >= CAN_MAX_NUM) {
		trace_printf(__func__, 406, TRACE_ERROR, true,
			     "*** err value: can id is %d, out of %d ***\n",
			     can_id, CAN_MAX_NUM);
		ret = -1;
	} else {
		switch (subcmd) {
		case CAN_SUBCMD_SET_MODE:
			ret = can_check_chip_id(CAN_CHIP_ID_T113);
			if (!ret) {
				can_set_mode_real(smc_can_ctrl_va, arg);
			} else {
				can_set_mode_dummy(smc_can_ctrl_va, arg);
				trace_printf(__func__, 419, TRACE_ERROR, true,
					     "*** can%d driver err code = -%d ***\n",
					     can_id, 1);
				ret = -1;
			}
			break;
		case CAN_SUBCMD_INIT:
			ret = can_check_chip_id(CAN_CHIP_ID_T113);
			if (!ret) {
				can_check_config(can_id, CAN_GPIO_PA, CAN0_PA,
						 CAN_CCU_BGR_PA);
				can_get_addr(can_id, &smc_can_gpio_va,
					     &smc_can_ctrl_va, &smc_can_ccu_va);
			} else {
				trace_printf(__func__, 430, TRACE_ERROR, true,
					     "*** can%d driver err code = -%d ***\n",
					     can_id, 2);
				ret = -1;
			}
			break;
		case CAN_SUBCMD_RESET_DEASSERT:
			can_reset_control(can_id, smc_can_ccu_va, 1);
			break;
		case CAN_SUBCMD_CLK_ENABLE:
			can_clk_control(can_id, smc_can_ccu_va, 1);
			break;
		case CAN_SUBCMD_RESET_ASSERT:
			can_reset_control(can_id, smc_can_ccu_va, 0);
			break;
		case CAN_SUBCMD_CLK_DISABLE:
			can_clk_control(can_id, smc_can_ccu_va, 0);
			break;
		case CAN_SUBCMD_GPIO_CFG:
			can_gpio_config(can_id, smc_can_gpio_va);
			break;
		case CAN_SUBCMD_GET_BASE:
			if (can_id == 0) {
				args->a1 = CAN0_PA;
				args->a2 = CAN_REG_SIZE;
			} else {
				args->a1 = CAN1_PA;
				args->a2 = CAN_REG_SIZE;
			}
			break;
		default:
			trace_printf(__func__, 458, TRACE_ERROR, true,
				     "***  can%d subcmd = 0x%x is err ***\n",
				     can_id, subcmd);
			ret = -1;
			break;
		}
	}

	args->a0 = (uint32_t)ret;
	return ret;
}
