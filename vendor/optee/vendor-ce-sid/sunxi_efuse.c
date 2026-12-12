/* SPDX-License-Identifier: BSD-2-Clause */
#include <io.h>
#include <mm/core_memprot.h>
#include <stdint.h>
#include <string.h>
#include <kernel/tee_common_otp.h>
#include "sunxi_efuse.h"

#define SID_PRCTL		0x03006040U
#define SID_PRKEY		0x03006050U
#define SID_RDKEY		0x03006060U
#define SID_SBOOT_STATUS	0x030060a0U
#define SID_SRAM_BASE		0x03006200U
#define EFUSE_HV_SWITCH		0x07090204U

#define SID_OP_LOCK		0xacU

#define EFUSE_WRITE_PROTECT	0x40U
#define EFUSE_READ_PROTECT	0x44U
#define EFUSE_LCJS		0x48U

#define EFUSE_ERR_PARAM		(-1)
#define EFUSE_ERR_KEY_NAME	(-2)
#define EFUSE_ERR_KEY_SIZE	(-3)
#define EFUSE_ERR_PRIVATE	(-4)
#define EFUSE_ERR_ALREADY_BURNED (-5)
#define EFUSE_ERR_READ_FORBID	(-6)
#define EFUSE_ERR_BURN_FAIL	(-7)
#define EFUSE_ERR_NACCESS	(-8)
#define EFUSE_ERR_ROTPK_HASH	(-9)

#define sid_io_read32(pa)	io_read32((vaddr_t)phys_to_virt_io((pa)))
#define sid_io_write32(pa, val)	io_write32((vaddr_t)phys_to_virt_io((pa)), (val))

efuse_key_map_new_t efuse_key_map[] = {
	{ "chipid",     0x00, 128, -1, -1,   EFUSE_RW },
	{ "rotpk",      0x70, 256, -1, 0x0c, EFUSE_RO },
	{ "hdcphash",   0xc0, 128, -1, 0x0f, EFUSE_RO },
	{ "huk",        0x50, 192, -1, 0x09, EFUSE_RO },
	{ "ssk",        0x90, 256, -1, 0x0d, EFUSE_RO },
	{ "rssk",       0xb0, 128, -1, 0x0e, EFUSE_RO },
	{ "oem_secure", 0xe4, 224, -1, 0x12, EFUSE_RO },
	{ "",           0x00,   0,  0,    0, 0 },
};

uint32_t sid_sram_read(uint32_t key_index)
{
	return sid_io_read32(SID_SRAM_BASE + key_index);
}

uint32_t sid_read_key(uint32_t key_index)
{
	uint32_t reg_val;

	reg_val = sid_io_read32(SID_PRCTL);
	reg_val &= ~((0x1ffU << 16) | 0x3U);
	reg_val |= key_index << 16;
	sid_io_write32(SID_PRCTL, reg_val);

	reg_val &= ~((0xffU << 8) | 0x3U);
	reg_val |= (SID_OP_LOCK << 8) | 0x2U;
	sid_io_write32(SID_PRCTL, reg_val);

	while (sid_io_read32(SID_PRCTL) & 0x2U)
		;

	reg_val &= ~((0x1ffU << 16) | (0xffU << 8) | 0x3U);
	sid_io_write32(SID_PRCTL, reg_val);

	return sid_io_read32(SID_RDKEY);
}

void sid_program_key(uint32_t key_index, uint32_t key_value)
{
	uint32_t reg_val;

	sid_io_write32(EFUSE_HV_SWITCH, 1);
	sid_io_write32(SID_PRKEY, key_value);

	reg_val = sid_io_read32(SID_PRCTL);
	reg_val &= ~((0x1ffU << 16) | 0x3U);
	reg_val |= key_index << 16;
	sid_io_write32(SID_PRCTL, reg_val);

	reg_val &= ~((0xffU << 8) | 0x3U);
	reg_val |= (SID_OP_LOCK << 8) | 0x1U;
	sid_io_write32(SID_PRCTL, reg_val);

	while (sid_io_read32(SID_PRCTL) & 0x1U)
		;

	reg_val &= ~((0x1ffU << 16) | (0xffU << 8) | 0x3U);
	sid_io_write32(SID_PRCTL, reg_val);
	sid_io_write32(EFUSE_HV_SWITCH, 0);
}

uint32_t sid_get_security_status(void)
{
	return sid_io_read32(SID_SBOOT_STATUS) & 0x1U;
}

efuse_key_map_new_t *efuse_search_key_by_name(const char *key_name)
{
	efuse_key_map_new_t *key_map = efuse_key_map;

	for (; key_map->size != 0; key_map++) {
		if (strlen(key_map->name) != strlen(key_name))
			continue;
		if (memcmp(key_name, key_map->name, strlen(key_map->name)) == 0)
			break;
	}
	return key_map;
}

int efuse_uni_burn_key(uint32_t key_index, uint32_t key_value)
{
	uint32_t key_burn_bitmask;
	int retry = 5;

	key_burn_bitmask = ~(sid_sram_read(key_index)) & key_value;
	while (key_burn_bitmask) {
		sid_program_key(key_index, key_burn_bitmask);
		if (--retry == 0)
			return -1;
		key_burn_bitmask &= ~(sid_read_key(key_index));
	}
	return 0;
}

int efuse_set_security_mode(void)
{
	return efuse_uni_burn_key(EFUSE_LCJS, 0x800U);
}

static int efuse_acl_ck(efuse_key_map_new_t *key_map, int burn)
{
	if (key_map->sw_rule == EFUSE_PRIVATE)
		return EFUSE_ERR_PRIVATE;

	if (!burn && key_map->sw_rule == EFUSE_NACCESS)
		return EFUSE_ERR_NACCESS;

	if (burn) {
		if (key_map->burn_flag_shift >= 0 &&
		    ((sid_read_key(EFUSE_WRITE_PROTECT) >>
		      (key_map->burn_flag_shift & EFUSE_BRUN_RD_OFFSET_MASK)) & 1U)) {
			if (key_map->sw_rule == EFUSE_NACCESS)
				return EFUSE_ERR_NACCESS;
			return EFUSE_ERR_ALREADY_BURNED;
		}

		if (key_map->sw_rule == EFUSE_RW) {
			key_map->burn_flag_shift |= (int)EFUSE_ACL_SET_BRUN_BIT;
			key_map->rd_flag_shift |= (int)EFUSE_ACL_SET_RD_FORBID_BIT;
		} else if (key_map->sw_rule == EFUSE_RO) {
			key_map->rd_flag_shift |= (int)EFUSE_ACL_SET_RD_FORBID_BIT;
		}
	}

	return 0;
}

int efuse_check_permit(efuse_key_map_new_t *key_map, int burn_flag)
{
	int ret = efuse_acl_ck(key_map, burn_flag);

	if (ret != 0)
		return ret;

	if (burn_flag) {
		if (key_map->burn_flag_shift >= 0 &&
		    ((sid_read_key(EFUSE_WRITE_PROTECT) >>
		      (key_map->burn_flag_shift & EFUSE_BRUN_RD_OFFSET_MASK)) & 1U))
			return EFUSE_ERR_ALREADY_BURNED;
	} else {
		if (key_map->rd_flag_shift >= 0 &&
		    ((sid_sram_read(EFUSE_READ_PROTECT) >>
		      (key_map->rd_flag_shift & EFUSE_BRUN_RD_OFFSET_MASK)) & 1U))
			return EFUSE_ERR_READ_FORBID;
	}

	return 0;
}

int sunxi_efuse_read(const char *key_name, void *rd_buf)
{
	efuse_key_map_new_t *key_map;
	uint32_t tmp = 0;
	unsigned int i = 0;
	int k_src = 0, ret = 0;
	uint8_t *k_dst = rd_buf;
	unsigned int word_cnt;
	int rem_bits;

	if (!key_name || !rd_buf)
		return EFUSE_ERR_PARAM;

	key_map = efuse_search_key_by_name(key_name);
	if (key_map->size == 0)
		return EFUSE_ERR_KEY_NAME;

	if ((ret = efuse_check_permit(key_map, 0)) != 0)
		return ret;

	word_cnt = (unsigned int)(key_map->size / 32);
	k_src = key_map->offset;
	rem_bits = key_map->size % 32;

	for (i = 0; i < word_cnt; i++) {
		tmp = sid_sram_read(k_src);
		if (((uintptr_t)rd_buf & 3U) == 0)
			*(uint32_t *)(void *)(k_dst + i * 4) = tmp;
		else
			memcpy(k_dst + i * 4, &tmp, 4);
		k_src += 4;
		ret += 4;
	}

	if (rem_bits) {
		tmp = sid_sram_read(k_src);
		memcpy(k_dst + ret, &tmp, (rem_bits + 7) & ~7);
		ret += (rem_bits + 7) & ~7;
	}

	return ret;
}

int sunxi_efuse_write(efuse_key_info_t *key_info)
{
	efuse_key_map_new_t *key_map;
	uintptr_t k_src;
	uint32_t k_dst;
	uint32_t len;
	int ret;

	if (!key_info || key_info->len == 0)
		return EFUSE_ERR_PARAM;

	key_map = efuse_search_key_by_name(key_info->name);
	if (key_info->len > ((uint32_t)key_map->size >> 3))
		return EFUSE_ERR_KEY_SIZE;
	if (key_map->size == 0)
		return EFUSE_ERR_KEY_NAME;

	ret = efuse_check_permit(key_map, 1);
	if (ret != 0)
		return ret;

	if (strcmp(key_info->name, "rotpk") == 0) {
		if (sunxi_hash_check("rotpk", key_info->key_data) == TEE_ERROR_SECURITY)
			return EFUSE_ERR_ROTPK_HASH;
	}

	k_src = (uintptr_t)key_info->key_data;
	k_dst = (uint32_t)key_map->offset;
	len = key_info->len;

	if ((k_src & 3U) != 0)
		return EFUSE_ERR_PARAM;

	while (len >= 4) {
		if (*(uint32_t *)k_src != 0) {
			if (efuse_uni_burn_key(k_dst, *(uint32_t *)k_src) != 0)
				return EFUSE_ERR_BURN_FAIL;
		}
		len -= 4;
		k_dst += 4;
		k_src += 4;
	}

	if (len != 0) {
		uint32_t val = *(uint32_t *)k_src & ((1U << (len * 8)) - 1U);
		if (val != 0) {
			if (efuse_uni_burn_key(k_dst, val) != 0)
				return EFUSE_ERR_BURN_FAIL;
		}
	}

	if ((uint32_t)key_map->burn_flag_shift < (1U << 24))
		efuse_uni_burn_key(EFUSE_WRITE_PROTECT, 1U << key_map->burn_flag_shift);

	if ((uint32_t)key_map->rd_flag_shift < (1U << 24))
		efuse_uni_burn_key(EFUSE_READ_PROTECT, 1U << key_map->rd_flag_shift);

	if (strlen(key_info->name) == 5 &&
	    memcmp(key_info->name, "rotpk", strlen(key_map->name)) == 0) {
		if (!sid_get_security_status())
			efuse_set_security_mode();
		if (!sid_get_security_status())
			return EFUSE_ERR_BURN_FAIL;
	}

	return 0;
}

int tee_otp_get_die_id(uint8_t *buffer, size_t len)
{
	uint8_t chipid[16];

	sunxi_efuse_read("chipid", chipid);
	memset(buffer, 0, len);
	memcpy(buffer, chipid, len < sizeof(chipid) ? len : sizeof(chipid));
	return 0;
}

TEE_Result tee_otp_get_hw_unique_key(struct tee_hw_unique_key *hwkey)
{
	uint8_t huk[24];

	sunxi_efuse_read("huk", huk);
	memcpy(&hwkey->data[0], huk, sizeof(hwkey->data));
	return TEE_SUCCESS;
}

int sunxi_efuse_read_key(const char *key_name, uint8_t *rd_len, uint8_t *rd_buf)
{
	int ret = sunxi_efuse_read(key_name, rd_buf);

	if (ret > 0) {
		*rd_len = (uint8_t)ret;
		return 0;
	}
	return ret;
}
