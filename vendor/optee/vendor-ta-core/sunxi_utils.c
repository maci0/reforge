// SPDX-License-Identifier: BSD-2-Clause
/*
 * Allwinner sunxi_utils.ta pseudo-TA reconstruction for T113 (sun8iw20p1).
 */

#include <kernel/pseudo_ta.h>
#include <kernel/tee_common_otp.h>
#include <mm/mobj.h>
#include <mm/tee_mm.h>
#include <string.h>
#include <tee_api_types.h>
#include <trace.h>
#include <util.h>

#define TA_NAME "sunxi_utils.ta"

#define SUNXI_UTILS_UUID \
	{ 0x475f147a, 0x69c5, 0x11ea, \
		{ 0x10, 0xb8, 0x00, 0x50, 0x56, 0x97, 0x78, 0x83 } }

#define CMD_READ_DM_CRYPT_KEY	0
#define CMD_SECURE_OBJECT_DOWN	1
#define CMD_EFUSE_BURN		2

typedef struct sunxi_efuse_key_info {
	char name[64];
	uint32_t len;
	uint32_t res;
	uint32_t key_data;
} sunxi_efuse_key_info_t;

typedef struct sunxi_secure_storage {
	char name[64];
	uint32_t len;
	uint32_t encrypted;
	uint32_t write_protect;
	uint8_t data[4020];
} sunxi_secure_storage_t;

extern int sunxi_efuse_write(void *key_info);
extern int sunxi_aes_decrypt_with_hardware_key(uint32_t dst_pa, uint32_t src_pa,
					       int len, const void *key,
					       uint32_t key_len,
					       uint32_t sym_ctl, uint8_t dir);
extern int sunxi_keybox_store(void *obj);
extern int sunxi_keybox_read(const char *name, void *buf, uint32_t len);
TEE_Result sunxi_rpmb_key_burn(uint8_t *key);

/* Line numbers preserved for exact EMSG __LINE__ parity with stock optee.bin */
#line 61
TEE_Result sunxi_rpmb_key_burn(uint8_t *key __unused)
{
	EMSG("rpmb fs support not enable\n");
	return TEE_SUCCESS;
}

#line 67
static TEE_Result secure_object_down(TEE_Param params[TEE_NUM_PARAMS])
{
	TEE_Result res = TEE_SUCCESS;
	sunxi_secure_storage_t obj;
	struct tee_hw_unique_key hwkey;
	paddr_t pa;
	struct mobj *mobj;
	uint32_t aligned_len;
	uint32_t i;
	uint32_t pa_align;
	void *buf;

	if (params[0].memref.size < sizeof(obj))
		return TEE_ERROR_BAD_PARAMETERS;

	buf = params[0].memref.buffer;
	memcpy(&obj, buf, sizeof(obj));
	if (obj.len > sizeof(obj.data))
		return TEE_ERROR_BAD_PARAMETERS;

	for (i = 0; i < sizeof(obj.name); i++) {
		if (obj.name[i] == '\0')
			break;
	}
	if (i == sizeof(obj.name)) {
#line 93
		EMSG("secure object name invalid\n");
		return TEE_ERROR_BAD_PARAMETERS;
	}

	aligned_len = ROUNDUP(obj.len, 64);
	if (aligned_len == 0)
		return TEE_ERROR_BAD_PARAMETERS;

	mobj = mobj_mm_alloc(mobj_sec_ddr, (aligned_len + 2) * 2,
			     &tee_mm_sec_ddr);
	if (!mobj)
		return TEE_ERROR_OUT_OF_MEMORY;

	mobj_get_pa(mobj, 0, 0, &pa);
	pa_align = (-pa) & 3;
	memcpy(mobj_get_va(mobj, 0), obj.data, aligned_len);

	tee_otp_get_hw_unique_key(&hwkey);
	res = (TEE_Result)sunxi_aes_decrypt_with_hardware_key(
			pa + pa_align + aligned_len, pa + pa_align,
			(int)aligned_len, hwkey.data, 16, 256, 0);
	if (res != TEE_SUCCESS) {
		res = TEE_ERROR_GENERIC;
		goto out;
	}

	if (strcmp(obj.name, "rpmb_key") == 0) {
		TEE_Result ret;

		if (obj.len != 32) {
#line 130
			EMSG("rpmb_key len %d != 32\n", obj.len);
			res = TEE_ERROR_BAD_PARAMETERS;
			goto out;
		}
		ret = sunxi_rpmb_key_burn(obj.data);
		if (ret != TEE_SUCCESS) {
#line 137
			EMSG("rpmb key burn failed with:0x%x\n", ret);
			res = ret;
			goto out;
		}
	}

	memcpy(obj.data, mobj_get_va(mobj, aligned_len + pa_align), aligned_len);
	obj.len = aligned_len;
	obj.encrypted = (obj.encrypted & ~0xf0000000U) | 0x10000000U;
	memcpy(buf, &obj, sizeof(obj));
	sunxi_keybox_store(&obj);

out:
	mobj_free(mobj);
	return res;
}

static TEE_Result efuse_burn(TEE_Param params[TEE_NUM_PARAMS])
{
	const char *efuse_name[] = { "ssk", "" };
	sunxi_efuse_key_info_t *info;
	sunxi_efuse_key_info_t *key_info;
	union {
		uint8_t raw[988];
		sunxi_efuse_key_info_t info;
	} buf;
	uint32_t i;

	if (params[0].memref.size < sizeof(sunxi_efuse_key_info_t)) {
		EMSG_RAW("buffer too small for efuse info\n");
		return TEE_ERROR_BAD_PARAMETERS;
	}

	info = params[0].memref.buffer;
	if (params[0].memref.size < info->len + sizeof(sunxi_efuse_key_info_t)) {
		EMSG_RAW("buffer too small for efuse data\n");
		return TEE_ERROR_BAD_PARAMETERS;
	}

	for (i = 0; ; i++) {
		if (efuse_name[i][0] == '\0')
			break;
		if (strlen(efuse_name[i]) == strnlen(info->name, sizeof(info->name)) &&
		    memcmp(info->name, efuse_name[i], strlen(efuse_name[i])) == 0) {
			memset(buf.raw, 0, sizeof(buf.raw));
			memcpy(buf.raw, info, info->len + 96);
			key_info = &buf.info;
			key_info->key_data = (uint32_t)(vaddr_t)(buf.raw + 96);
			return sunxi_efuse_write(&key_info);
		}
	}

	EMSG_RAW("unknown efuse name\n");
	return TEE_ERROR_BAD_PARAMETERS;
}

static TEE_Result invoke_command(void *sess_ctx __unused, uint32_t cmd_id,
				 uint32_t param_types __unused,
				 TEE_Param params[TEE_NUM_PARAMS])
{
	switch (cmd_id) {
	case CMD_READ_DM_CRYPT_KEY:
		if (sunxi_keybox_read("dm_crypt_key",
				      params[0].memref.buffer,
				      params[0].memref.size) == 0)
			return TEE_SUCCESS;
		return TEE_ERROR_ITEM_NOT_FOUND;
	case CMD_SECURE_OBJECT_DOWN:
		return secure_object_down(params);
	case CMD_EFUSE_BURN:
		return efuse_burn(params);
	default:
#line 232
		EMSG("unsupported CMD for pta sunxi_utils:0x%x\n", cmd_id);
		return TEE_ERROR_BAD_PARAMETERS;
	}
}

pseudo_ta_register(.uuid = SUNXI_UTILS_UUID, .name = TA_NAME,
		   .flags = PTA_DEFAULT_FLAGS,
		   .invoke_command_entry_point = invoke_command);
