/* SPDX-License-Identifier: BSD-2-Clause */
#ifndef SUNXI_CAN_H
#define SUNXI_CAN_H

#include <stdint.h>
#include <kernel/thread.h>

int can_check_chip_id(uint32_t chip_id);
int can_check_config(uint32_t can_id, uint32_t gpio_pa, uint32_t can_pa,
		     uint32_t ccu_pa);
void can_get_addr(uint32_t can_id, uint32_t *gpio_va, uint32_t *can_va,
		  uint32_t *ccu_va);
void can_set_mode_dummy(vaddr_t base, uint32_t mode);
void can_clk_control(uint32_t can_id, vaddr_t ccu_reg, uint32_t enable);
void can_reset_control(uint32_t can_id, vaddr_t ccu_reg, uint32_t enable);
void can_gpio_config(uint32_t can_id, vaddr_t gpio_base);
void can_set_mode_real(vaddr_t base, uint32_t mode);
int platform_smc_handle(struct thread_smc_args *args);

#endif /* SUNXI_CAN_H */
