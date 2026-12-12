/* SPDX-License-Identifier: BSD-2-Clause */
#include <io.h>
#include <kernel/cache_helpers.h>
#include <mm/core_memprot.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <trace.h>

#define SMC_S_BASE		0x02000800U
#define CE_S_BASE		0x03040800U
#define CE_HDCP_DST_PA		0x03041000U

struct ce_sg {
	uint32_t addr;
	uint32_t len;
};

struct ce_task_desc {
	uint32_t task_id;
	uint32_t comm_ctl;
	uint32_t sym_ctl;
	uint32_t asym_ctl;
	uint32_t key_addr;
	uint32_t iv_addr;
	uint32_t ctr_addr;
	uint32_t data_len;
	struct ce_sg src[8];
	struct ce_sg dst[8];
	uint32_t next_desc;
	uint32_t reserved[3];
};

struct sunxi_aes_algo_arg {
	uint32_t dir;
	uint32_t key_pa;
	uint32_t key_len;
};

void *tee_shm_phys_to_virt(paddr_t pa);
int sunxi_keybox_read(const char *name, void *dst, uint32_t len);

void ss_wait_finish(void);
int sunxi_aes_decrypt_with_hardware_key(uint32_t dst_pa, uint32_t src_pa,
					int len, const void *key,
					uint32_t key_len, uint32_t sym_ctl,
					uint8_t dir);
int sunxi_aes_encrypt_with_hardware(uint32_t dst_pa, uint32_t src_pa, int len,
				    uint32_t key_sel);
int sunxi_aes_encrypt_with_hardware_1(uint32_t dst_pa, uint32_t src_pa, int len);
int sunxi_aes_encrypt_with_hardware_3(uint32_t dst_pa, uint32_t src_pa, int len);
int sunxi_aes_decrypt_with_hardware_ssk(uint32_t dst_pa, uint32_t src_pa, int len);
int sunxi_aes_decrypt_with_hardware_rssk(int len);
int sunxi_aes_decrypt_with_hardware_cbc(uint32_t dst_pa, uint32_t src_pa,
					int len, const void *key);
int sunxi_aes_algorithm_with_hardware(uint32_t dst_pa, uint32_t src_pa, int len,
				      uint32_t arg_pa);

#define ce_run_task(ce_base, desc) do { \
	uint32_t _reg; \
	io_write32((ce_base) + 0x00, (uint32_t)(desc)); \
	_reg = io_read32((ce_base) + 0x08); \
	_reg |= 1U; \
	io_write32((ce_base) + 0x08, _reg); \
	io_write32((ce_base) + 0x10, 1U); \
	ss_wait_finish(); \
	_reg = io_read32((ce_base) + 0x0c); \
	if (_reg & 1U) { \
		_reg &= ~0xfU; \
		_reg |= 1U; \
	} \
	io_write32((ce_base) + 0x0c, _reg); \
	io_write32((ce_base) + 0x10, 0); \
	_reg = io_read32((ce_base) + 0x08); \
	_reg &= ~1U; \
	io_write32((ce_base) + 0x08, _reg); \
} while (0)

void ss_wait_finish(void)
{
	vaddr_t ce_base = (vaddr_t)phys_to_virt_io(CE_S_BASE);

	if (io_read32(ce_base + 0x08) & 1U) {
		while (!(io_read32(ce_base + 0x0c) & 1U))
			;
	}
}

int sunxi_aes_decrypt_with_hardware_key(uint32_t dst_pa, uint32_t src_pa,
					int len, const void *key,
					uint32_t key_len, uint32_t sym_ctl,
					uint8_t dir)
{
	uint8_t key_raw[256 + 64];
	uint8_t *key_buf;
	struct ce_task_desc desc __aligned(64);
	vaddr_t smc_base;
	vaddr_t ce_base;
	uint32_t smc_saved;
	int words;
	int i;
	void *src_va, *dst_va;

	key_buf = (uint8_t *)(((uintptr_t)key_raw + 63U) & ~63U);
	smc_base = (vaddr_t)phys_to_virt_io(SMC_S_BASE);
	ce_base = (vaddr_t)phys_to_virt_io(CE_S_BASE);

	memset(key_buf, 0, 256);
	if (key)
		memcpy(key_buf, key, key_len);
	memset(&desc, 0, sizeof(desc));

	smc_saved = (io_read32(smc_base + 0x10) >> 2) & 1U;
	io_write32(smc_base + 0x18, 4U);

	words = (len & 3) ? (len / 4 + 1) : (len / 4);

	desc.task_id = 0;
	desc.comm_ctl = ((uint32_t)dir << 8) | (1U << 31);
	desc.sym_ctl = sym_ctl;
	desc.asym_ctl = 0;
	desc.key_addr = (uint32_t)key_buf;
	desc.iv_addr = 0;
	desc.ctr_addr = 0;
	desc.data_len = (uint32_t)(len >> 2);
	desc.src[0].addr = src_pa;
	desc.src[0].len = (uint32_t)words;
	for (i = 1; i < 8; i++)
		desc.src[i].len = 0;
	desc.dst[0].addr = dst_pa;
	desc.dst[0].len = (uint32_t)words;
	for (i = 1; i < 8; i++)
		desc.dst[i].len = 0;
	desc.next_desc = 0;

	src_va = tee_shm_phys_to_virt(src_pa);
	dst_va = tee_shm_phys_to_virt(dst_pa);

	cache_op_inner(DCACHE_AREA_CLEAN, &desc, sizeof(desc));
	cache_op_inner(DCACHE_AREA_CLEAN_INV, key_buf, 256);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, src_va, len);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, dst_va, len);

	ce_run_task(ce_base, &desc);

	if (smc_saved)
		io_write32(smc_base + 0x14, 4U);
	else
		io_write32(smc_base + 0x18, 4U);

	return 0;
}

int sunxi_aes_encrypt_with_hardware(uint32_t dst_pa, uint32_t src_pa, int len,
				    uint32_t key_sel)
{
	struct ce_task_desc desc;
	vaddr_t smc_base;
	vaddr_t ce_base;
	uint8_t *key_buf;
	uint32_t smc_saved;
	uint32_t key_size_bits;
	int words;
	int i;
	void *src_va, *dst_va;

	smc_base = (vaddr_t)phys_to_virt_io(SMC_S_BASE);
	ce_base = (vaddr_t)phys_to_virt_io(CE_S_BASE);

	key_buf = malloc(256);
	if (!key_buf) {
		trace_printf(__func__, 156, TRACE_ERROR, true,
			     "aes encrypt fail: cant malloc memory for key\n");
		return -1;
	}

	key_size_bits = (key_sel != 3) ? 0U : 2U;
	memset(key_buf, 0, 256);
	memset(&desc, 0, sizeof(desc));

	smc_saved = (io_read32(smc_base + 0x10) >> 2) & 1U;
	io_write32(smc_base + 0x18, 4U);

	words = (len & 3) ? (len / 4 + 1) : (len / 4);

	desc.task_id = 0;
	desc.comm_ctl = (1U << 31);
	desc.sym_ctl = key_size_bits | ((key_sel & 3U) << 20);
	desc.asym_ctl = 0;
	desc.key_addr = (uint32_t)key_buf;
	desc.iv_addr = 0;
	desc.ctr_addr = 0;
	desc.data_len = (uint32_t)(len >> 2);
	desc.src[0].addr = src_pa;
	desc.src[0].len = (uint32_t)words;
	for (i = 1; i < 8; i++)
		desc.src[i].len = 0;
	desc.dst[0].addr = dst_pa;
	desc.dst[0].len = (uint32_t)words;
	for (i = 1; i < 8; i++)
		desc.dst[i].len = 0;
	desc.next_desc = 0;

	src_va = tee_shm_phys_to_virt(src_pa);
	dst_va = tee_shm_phys_to_virt(dst_pa);

	cache_op_inner(DCACHE_AREA_CLEAN, &desc, sizeof(desc));
	cache_op_inner(DCACHE_AREA_CLEAN_INV, key_buf, 256);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, src_va, len);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, dst_va, len);

	ce_run_task(ce_base, &desc);
	free(key_buf);

	if (smc_saved)
		io_write32(smc_base + 0x14, 4U);
	else
		io_write32(smc_base + 0x18, 4U);

	return 0;
}

int sunxi_aes_encrypt_with_hardware_1(uint32_t dst_pa, uint32_t src_pa, int len)
{
	return sunxi_aes_encrypt_with_hardware(dst_pa, src_pa, len, 1);
}

int sunxi_aes_encrypt_with_hardware_3(uint32_t dst_pa, uint32_t src_pa, int len)
{
	return sunxi_aes_encrypt_with_hardware(dst_pa, src_pa, len, 3);
}

int sunxi_aes_decrypt_with_hardware_ssk(uint32_t dst_pa, uint32_t src_pa, int len)
{
	struct ce_task_desc desc;
	vaddr_t smc_base;
	vaddr_t ce_base;
	uint8_t *key_buf;
	uint32_t smc_saved;
	int words;
	int i;
	void *src_va, *dst_va;

	smc_base = (vaddr_t)phys_to_virt_io(SMC_S_BASE);
	ce_base = (vaddr_t)phys_to_virt_io(CE_S_BASE);

	key_buf = malloc(256);
	if (!key_buf) {
		trace_printf(__func__, 263, TRACE_ERROR, true,
			     "aes encrypt fail: cant malloc memory for key\n");
		return -1;
	}

	memset(key_buf, 0, 256);
	memset(&desc, 0, sizeof(desc));

	smc_saved = (io_read32(smc_base + 0x10) >> 2) & 1U;
	io_write32(smc_base + 0x18, 4U);

	words = (len & 3) ? (len / 4 + 1) : (len / 4);

	desc.task_id = 0;
	desc.comm_ctl = 0x80000100U;
	desc.sym_ctl = 0x00100000U;
	desc.asym_ctl = 0;
	desc.key_addr = (uint32_t)key_buf;
	desc.iv_addr = 0;
	desc.ctr_addr = 0;
	desc.data_len = (uint32_t)(len >> 2);
	desc.src[0].addr = src_pa;
	desc.src[0].len = (uint32_t)words;
	for (i = 1; i < 8; i++)
		desc.src[i].len = 0;
	desc.dst[0].addr = dst_pa;
	desc.dst[0].len = (uint32_t)words;
	for (i = 1; i < 8; i++)
		desc.dst[i].len = 0;
	desc.next_desc = 0;

	src_va = tee_shm_phys_to_virt(src_pa);
	dst_va = tee_shm_phys_to_virt(dst_pa);

	cache_op_inner(DCACHE_AREA_CLEAN, &desc, sizeof(desc));
	cache_op_inner(DCACHE_AREA_CLEAN_INV, key_buf, 256);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, src_va, len);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, dst_va, len);

	ce_run_task(ce_base, &desc);
	free(key_buf);

	if (smc_saved)
		io_write32(smc_base + 0x14, 4U);
	else
		io_write32(smc_base + 0x18, 4U);

	return 0;
}

int sunxi_aes_decrypt_with_hardware_rssk(int len)
{
	struct ce_task_desc desc __aligned(64);
	uint8_t *hdcp_buf;
	uint8_t *key_buf;
	vaddr_t smc_base;
	vaddr_t ce_base;
	uint32_t smc_saved;
	int aligned_len;
	int words;
	int i;
	int ret;

	memset(&desc, 0, sizeof(desc));
	if (len == 0)
		len = 288;

	if (len & 63)
		aligned_len = ((len + 63) / 64) * 64;
	else
		aligned_len = len + 64;

	hdcp_buf = malloc((size_t)len);
	if (!hdcp_buf) {
		trace_printf(__func__, 387, TRACE_ERROR, true,
			     "aes encrypt fail: cant malloc memory for hdcp\n");
		return -1;
	}

	memset(hdcp_buf, 0, (size_t)len);
	ret = sunxi_keybox_read("hdcpkey", hdcp_buf, (uint32_t)len);
	if (ret != 0) {
		trace_printf(__func__, 393, TRACE_ERROR, true,
			     "loadhdcp key fail\n");
		free(hdcp_buf);
		return -1;
	}

	key_buf = malloc(256);
	if (!key_buf) {
		trace_printf(__func__, 403, TRACE_ERROR, true,
			     "aes encrypt fail: cant malloc memory for key\n");
		return -1;
	}

	memset(key_buf, 0, 256);
	memset(&desc, 0, sizeof(desc));

	smc_base = (vaddr_t)phys_to_virt_io(SMC_S_BASE);
	ce_base = (vaddr_t)phys_to_virt_io(CE_S_BASE);

	smc_saved = (io_read32(smc_base + 0x10) >> 2) & 1U;
	io_write32(smc_base + 0x18, 4U);

	words = (len & 3) ? (len / 4 + 1) : (len / 4);

	desc.task_id = 0;
	desc.comm_ctl = 0x80000100U;
	desc.sym_ctl = 0x00300002U;
	desc.asym_ctl = 0;
	desc.key_addr = (uint32_t)key_buf;
	desc.iv_addr = 0;
	desc.ctr_addr = 0;
	desc.data_len = (uint32_t)(len >> 2);
	desc.src[0].addr = (uint32_t)hdcp_buf;
	desc.src[0].len = (uint32_t)words;
	for (i = 1; i < 8; i++)
		desc.src[i].len = 0;
	desc.dst[0].addr = CE_HDCP_DST_PA;
	desc.dst[0].len = (uint32_t)aligned_len >> 2;
	for (i = 1; i < 8; i++)
		desc.dst[i].len = 0;
	desc.next_desc = 0;

	cache_op_inner(DCACHE_AREA_CLEAN, &desc, sizeof(desc));
	cache_op_inner(DCACHE_AREA_CLEAN_INV, key_buf, 256);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, hdcp_buf, len);

	ce_run_task(ce_base, &desc);
	free(key_buf);
	free(hdcp_buf);

	if (smc_saved)
		io_write32(smc_base + 0x14, 4U);
	else
		io_write32(smc_base + 0x18, 4U);

	return ret;
}

int sunxi_aes_decrypt_with_hardware_cbc(uint32_t dst_pa, uint32_t src_pa,
					int len, const void *key)
{
	uint8_t iv[16];
	struct ce_task_desc desc;
	vaddr_t smc_base;
	vaddr_t ce_base;
	uint32_t smc_saved;
	int words;
	int i;

	memset(iv, 0, sizeof(iv));
	smc_base = (vaddr_t)phys_to_virt_io(SMC_S_BASE);
	ce_base = (vaddr_t)phys_to_virt_io(CE_S_BASE);
	memset(&desc, 0, sizeof(desc));

	smc_saved = (io_read32(smc_base + 0x10) >> 2) & 1U;
	io_write32(smc_base + 0x18, 4U);

	words = (len & 3) ? (len / 4 + 1) : (len / 4);

	desc.task_id = 0;
	desc.comm_ctl = 0x80000100U;
	desc.sym_ctl = 0x00050104U;
	desc.asym_ctl = 0;
	desc.key_addr = (uint32_t)key;
	desc.iv_addr = (uint32_t)iv;
	desc.ctr_addr = 0;
	desc.data_len = (uint32_t)(len >> 2);
	desc.src[0].addr = src_pa;
	desc.src[0].len = (uint32_t)words;
	for (i = 1; i < 8; i++)
		desc.src[i].len = 0;
	desc.dst[0].addr = dst_pa;
	desc.dst[0].len = (uint32_t)words;
	for (i = 1; i < 8; i++)
		desc.dst[i].len = 0;
	desc.next_desc = 0;

	cache_op_inner(DCACHE_AREA_CLEAN, &desc, sizeof(desc));
	cache_op_inner(DCACHE_AREA_CLEAN_INV, (void *)(uintptr_t)key, 16);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, iv, 16);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, (void *)(uintptr_t)src_pa, len);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, (void *)(uintptr_t)dst_pa, len);

	ce_run_task(ce_base, &desc);

	if (smc_saved)
		io_write32(smc_base + 0x14, 4U);
	else
		io_write32(smc_base + 0x18, 4U);

	return 0;
}

int sunxi_aes_algorithm_with_hardware(uint32_t dst_pa, uint32_t src_pa, int len,
				      uint32_t arg_pa)
{
	uint8_t iv[16];
	uint8_t key_raw[64 + 64];
	uint8_t *key_buf;
	struct ce_task_desc desc;
	struct sunxi_aes_algo_arg *arg;
	vaddr_t smc_base;
	vaddr_t ce_base;
	void *key_va;
	void *src_va, *dst_va;
	uint32_t smc_saved;
	int words;
	int i;

	memset(iv, 0, sizeof(iv));
	key_buf = (uint8_t *)(((uintptr_t)key_raw + 63U) & ~63U);
	arg = phys_to_virt(arg_pa, MEM_AREA_NSEC_SHM);
	smc_base = (vaddr_t)phys_to_virt_io(SMC_S_BASE);
	ce_base = (vaddr_t)phys_to_virt_io(CE_S_BASE);
	key_va = phys_to_virt(arg->key_pa, MEM_AREA_NSEC_SHM);

	memset(key_buf, 0, 64);
	if (key_va)
		memcpy(key_buf, key_va, arg->key_len);
	memset(&desc, 0, sizeof(desc));

	smc_saved = (io_read32(smc_base + 0x10) >> 2) & 1U;
	io_write32(smc_base + 0x18, 4U);

	words = (len & 3) ? (len / 4 + 1) : (len / 4);

	desc.task_id = 0;
	desc.comm_ctl = ((arg->dir & 1U) << 8) | (1U << 31);
	desc.sym_ctl = 0x100U;
	desc.asym_ctl = 0;
	desc.key_addr = (uint32_t)key_buf;
	desc.iv_addr = (uint32_t)iv;
	desc.ctr_addr = 0;
	desc.data_len = (uint32_t)(len >> 2);
	desc.src[0].addr = src_pa;
	desc.src[0].len = (uint32_t)words;
	for (i = 1; i < 8; i++)
		desc.src[i].len = 0;
	desc.dst[0].addr = dst_pa;
	desc.dst[0].len = (uint32_t)words;
	for (i = 1; i < 8; i++)
		desc.dst[i].len = 0;
	desc.next_desc = 0;

	src_va = phys_to_virt(src_pa, MEM_AREA_NSEC_SHM);
	if (!src_va) {
		trace_printf(__func__, 648, TRACE_ERROR, true,
			     "src phys to vir failed\n");
		return -1;
	}
	dst_va = phys_to_virt(dst_pa, MEM_AREA_NSEC_SHM);
	if (!dst_va) {
		trace_printf(__func__, 653, TRACE_ERROR, true,
			     "dst phys to vir failed\n");
		return -1;
	}

	cache_op_inner(DCACHE_AREA_CLEAN, &desc, sizeof(desc));
	cache_op_inner(DCACHE_AREA_CLEAN_INV, key_buf, 16);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, iv, 16);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, src_va, len);
	cache_op_inner(DCACHE_AREA_CLEAN_INV, dst_va, len);

	ce_run_task(ce_base, &desc);

	if (smc_saved)
		io_write32(smc_base + 0x14, 4U);
	else
		io_write32(smc_base + 0x18, 4U);

	return 0;
}
