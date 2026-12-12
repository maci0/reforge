/* SPDX-License-Identifier: BSD-2-Clause */
#include <io.h>
#include <kernel/thread.h>
#include <mm/core_memprot.h>
#include <mm/tee_mm.h>
#include <stdint.h>
#include <tee_api_defines.h>
#include <trace.h>

#define SMC_BASE		0x03007000U
#define SMC_ACTION_REG		(SMC_BASE + 0x04U)
#define SMC_MASTER_BYPASS0	(SMC_BASE + 0x50U)
#define SMC_DRM_BASE_REG	(SMC_BASE + 0x60U)
#define SMC_DRM_END_REG		(SMC_BASE + 0x68U)

int sunxi_aes_encrypt_with_hardware_1(uint32_t dst, uint32_t src, uint32_t len);
int sunxi_aes_encrypt_with_hardware_3(uint32_t dst, uint32_t src, uint32_t len);
int sunxi_keybox_store(void *keybox);
int sunxi_aes_decrypt_with_hardware_ssk(uint32_t dst, uint32_t src, uint32_t len);
int sunxi_aes_decrypt_with_hardware_rssk(uint32_t len);
int sunxi_aes_algorithm_with_hardware(uint32_t dst, uint32_t src, uint32_t len,
				      uint32_t arg_pa);

void sunxi_keybox_smc_handler(struct thread_smc_args *args);
void *tee_shm_phys_to_virt(paddr_t pa);
#ifndef SUNXI_SMC_DRM_DECLARED
uint32_t smc_get_drm_addr(void);
uint32_t smc_get_drm_size(void);
#endif
int smc_master_enable(int enable);
int smc_drm_enable(void);
int smc_drm_disable(void);
int smc_set_master_sec(int master, int sec);
int smc_master_sec_set(void);
int smc_master_sec_clear(void);
int smc_ops_dispatch(uint32_t cmd);

struct smc_op_entry {
	int (*fn)(void);
	uint32_t valid;
};

struct smc_op_entry smc_ops_table[6] = {
	{ smc_drm_enable, 1 },
	{ smc_drm_disable, 1 },
	{ smc_master_sec_set, 1 },
	{ smc_master_sec_clear, 1 },
	{ (int (*)(void))smc_get_drm_addr, 1 },
	{ (int (*)(void))smc_get_drm_size, 1 },
};

void sunxi_keybox_smc_handler(struct thread_smc_args *args)
{
	uint32_t *p;

	switch (args->a1) {
	case 0:
		p = phys_to_virt(args->a2, MEM_AREA_NSEC_SHM);
		args->a0 = (uint32_t)sunxi_aes_encrypt_with_hardware_1(p[0], p[1], args->a3);
		break;
	case 1:
		args->a0 = (uint32_t)sunxi_keybox_store(phys_to_virt(args->a2, MEM_AREA_NSEC_SHM));
		break;
	case 3:
		p = phys_to_virt(args->a2, MEM_AREA_NSEC_SHM);
		args->a0 = (uint32_t)sunxi_aes_decrypt_with_hardware_ssk(p[0], p[1], args->a3);
		break;
	case 4:
		p = phys_to_virt(args->a2, MEM_AREA_NSEC_SHM);
		args->a0 = (uint32_t)sunxi_aes_encrypt_with_hardware_3(p[0], p[1], args->a3);
		break;
	case 5:
		phys_to_virt(args->a2, MEM_AREA_NSEC_SHM);
		args->a0 = (uint32_t)sunxi_aes_decrypt_with_hardware_rssk(args->a3);
		break;
	case 6:
		p = phys_to_virt(args->a2, MEM_AREA_NSEC_SHM);
		args->a0 = (uint32_t)sunxi_aes_algorithm_with_hardware(p[0], p[1], args->a3, p[2]);
		break;
	case 2:
		if (default_nsec_shm_size) {
			args->a0 = 0;
			args->a1 = default_nsec_shm_paddr;
		} else {
			args->a0 = TEE_ERROR_OUT_OF_MEMORY;
		}
		break;
	default:
		args->a0 = (uint32_t)-1;
		break;
	}
}

void *tee_shm_phys_to_virt(paddr_t pa)
{
	if (pa >= default_nsec_shm_paddr &&
	    pa <= default_nsec_shm_paddr + default_nsec_shm_size) {
		return phys_to_virt(pa, MEM_AREA_NSEC_SHM);
	} else if (pa >= tee_mm_sec_ddr.lo && pa < tee_mm_sec_ddr.hi) {
		return phys_to_virt(pa, MEM_AREA_TA_RAM);
	} else if (pa >= 0x41b00000U) {
		return phys_to_virt(pa, MEM_AREA_TEE_RAM_RW_DATA);
	} else if (pa < 0x40000000U) {
		return phys_to_virt_io(pa);
	}

	trace_printf(__func__, 183, TRACE_ERROR, true,
		     "must use phy addr, pa: %x!\n", (unsigned int)pa);
	return NULL;
}

uint32_t smc_get_drm_addr(void)
{
	return io_read32((vaddr_t)phys_to_virt_io(SMC_DRM_BASE_REG));
}

uint32_t smc_get_drm_size(void)
{
	uint32_t end = io_read32((vaddr_t)phys_to_virt_io(SMC_DRM_END_REG));
	uint32_t base = io_read32((vaddr_t)phys_to_virt_io(SMC_DRM_BASE_REG));

	return end - base;
}

int smc_master_enable(int enable)
{
	uint32_t val = io_read32((vaddr_t)phys_to_virt_io(SMC_MASTER_BYPASS0));

	val &= ~(1U << 31);
	val |= (uint32_t)enable << 31;
	io_write32((vaddr_t)phys_to_virt_io(SMC_MASTER_BYPASS0), val);
	return 0;
}

int smc_drm_enable(void)
{
	uint32_t val;

	io_write32((vaddr_t)phys_to_virt_io(SMC_ACTION_REG), 2);
	smc_master_enable(1);
	val = io_read32((vaddr_t)phys_to_virt_io(SMC_MASTER_BYPASS0));
	val |= 0x1f1U;
	io_write32((vaddr_t)phys_to_virt_io(SMC_MASTER_BYPASS0), val);
	return 0;
}

int smc_drm_disable(void)
{
	uint32_t val;

	val = io_read32((vaddr_t)phys_to_virt_io(SMC_MASTER_BYPASS0));
	val &= ~0x1f1U;
	io_write32((vaddr_t)phys_to_virt_io(SMC_MASTER_BYPASS0), val);
	smc_master_enable(0);
	return 0;
}

int smc_set_master_sec(int master, int sec)
{
	uint32_t val;
	int shift;

	if (master > 0)
		return -1;

	shift = master % 32;
	val = io_read32((vaddr_t)phys_to_virt_io(SMC_MASTER_BYPASS0));
	val &= ~(1U << shift);
	val |= (uint32_t)sec << shift;
	io_write32((vaddr_t)phys_to_virt_io(SMC_MASTER_BYPASS0), val);
	return 0;
}

int smc_master_sec_set(void)
{
	smc_set_master_sec(0, 1);
	return 0;
}

int smc_master_sec_clear(void)
{
	smc_set_master_sec(0, 0);
	return 0;
}

int smc_ops_dispatch(uint32_t cmd)
{
	if (cmd > 5)
		return -1;
	return smc_ops_table[cmd].fn();
}
