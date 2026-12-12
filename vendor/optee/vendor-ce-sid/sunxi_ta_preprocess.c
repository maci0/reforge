/* SPDX-License-Identifier: BSD-2-Clause */
#include <crypto/crypto.h>
#include <kernel/thread.h>
#include <mm/mobj.h>
#include <mm/tee_mm.h>
#include <stdint.h>
#include <string.h>
#include <tee_api_defines.h>
#include <tee_api_types.h>
#include <trace.h>
#include "sunxi_efuse.h"

#define SUNXI_TA_MAGIC		0x41775461U /* "aTwA" */
#define SUNXI_TA_HDR_SIZE	16U

struct sunxi_ta_hdr {
	uint32_t magic;
	uint32_t payload_len;
	uint8_t key_type;
	uint8_t reserved[7];
} __packed;

TEE_Result sunxi_hash_get(const char *name, uint8_t *hash_out);
TEE_Result syscall_sunxi_efuse_read(const char *name, uint8_t *rd_len,
				    uint8_t *rd_buf);
TEE_Result sunxi_ta_preprocess(void **ta_buf, size_t *ta_len,
			       struct mobj **mobj_ptr);

static TEE_Result get_rotpk(uint8_t *rotpk, uint8_t *zero)
{
	uint8_t key_len;

	memset(zero, 0, 32);
	if (syscall_sunxi_efuse_read("rotpk", &key_len, rotpk) == TEE_SUCCESS &&
	    memcmp(rotpk, zero, 32) != 0)
		return TEE_SUCCESS;
	if (sunxi_hash_get("rotpk", rotpk) != TEE_SUCCESS)
		return TEE_ERROR_STORAGE_NOT_AVAILABLE;
	return TEE_SUCCESS;
}

static TEE_Result derive_ta_key(uint8_t *key)
{
	TEE_Result res;
	void *hash_ctx = NULL;
	uint8_t rotpk[32];
	uint8_t digest[32];

	res = get_rotpk(rotpk, digest);
	if (res != TEE_SUCCESS)
		return res;

	res = crypto_hash_alloc_ctx(&hash_ctx, TEE_ALG_MD5);
	if (res != TEE_SUCCESS)
		return res;

	res = crypto_hash_init(hash_ctx, TEE_ALG_MD5);
	if (res != TEE_SUCCESS)
		goto hash_free;
	res = crypto_hash_update(hash_ctx, TEE_ALG_MD5,
				 rotpk, sizeof(rotpk));
	if (res != TEE_SUCCESS)
		goto hash_free;
	res = crypto_hash_update(hash_ctx, TEE_ALG_MD5,
				 (const uint8_t *)"DERIVE ONE KEY FOR PREPROCESSING",
				 32);
	if (res != TEE_SUCCESS)
		goto hash_free;
	res = crypto_hash_final(hash_ctx, TEE_ALG_MD5,
				digest, sizeof(digest));
	if (res == TEE_SUCCESS)
		memcpy(key, digest, 16);
hash_free:
	crypto_hash_free_ctx(hash_ctx, TEE_ALG_MD5);
	return res;
}

static TEE_Result decrypt_ta(void **cipher_ctx, const uint8_t *key,
			     const uint8_t *src, uint8_t *dst, size_t *ta_len)
{
	TEE_Result res;

	res = crypto_cipher_alloc_ctx(cipher_ctx, TEE_ALG_AES_ECB_NOPAD);
	if (res != TEE_SUCCESS)
		return res;

	res = crypto_cipher_init(*cipher_ctx, TEE_ALG_AES_ECB_NOPAD,
				 TEE_MODE_DECRYPT, key, 16, NULL, 0, NULL, 0);
	if (res == TEE_SUCCESS) {
		res = crypto_cipher_update(*cipher_ctx, TEE_ALG_AES_ECB_NOPAD,
					   TEE_MODE_DECRYPT, true,
					   src + SUNXI_TA_HDR_SIZE, *ta_len,
					   dst);
		if (res == TEE_SUCCESS) {
			*ta_len -= dst[*ta_len - 1];
			crypto_cipher_final(*cipher_ctx,
					    TEE_ALG_AES_ECB_NOPAD);
		}
	}
	crypto_cipher_free_ctx(*cipher_ctx, TEE_ALG_AES_ECB_NOPAD);
	return res;
}

TEE_Result sunxi_ta_preprocess(void **ta_buf, size_t *ta_len,
			       struct mobj **mobj_ptr)
{
	struct sunxi_ta_hdr *hdr = *ta_buf;
	struct mobj *mobj = NULL;
	uint8_t *dst = NULL;
	TEE_Result res;
	void *cipher_ctx;
	uint8_t ssk_len[32];
	uint8_t key[50];
	uint8_t *src;
	uint8_t key_type;

	if (hdr->magic != SUNXI_TA_MAGIC ||
	    hdr->payload_len != *ta_len - SUNXI_TA_HDR_SIZE) {
		trace_printf(__func__, 138, TRACE_DEBUG, true,
			     "not sunxi ta, no preprocess\n");
		res = TEE_SUCCESS;
		goto exit;
	}

	mobj = mobj_mm_alloc(mobj_sec_ddr, *ta_len, &tee_mm_sec_ddr);
	dst = mobj_get_va(mobj, 0);

	*ta_len -= SUNXI_TA_HDR_SIZE;
	src = *ta_buf;
	key_type = hdr->key_type;

	memset(key, 0, sizeof(key));
	key[7] = 1;
	cipher_ctx = NULL;

	if (key_type == 1)
		res = derive_ta_key(key);
	else
		res = syscall_sunxi_efuse_read("ssk", ssk_len, key);

	if (res == TEE_SUCCESS)
		res = decrypt_ta(&cipher_ctx, key, src, dst, ta_len);

	if (res == TEE_SUCCESS) {
		thread_rpc_free_payload(*mobj_ptr);
		*ta_buf = dst;
		*mobj_ptr = mobj;
	} else {
		mobj_free(mobj);
	}
exit:
	return res;
}
