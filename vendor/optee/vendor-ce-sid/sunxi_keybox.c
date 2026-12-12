/* SPDX-License-Identifier: BSD-2-Clause */
#include <kernel/tee_common_otp.h>
#include <mm/core_memprot.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <trace.h>

#define KEYBOX_MAX_ITEMS	16
#define KEYBOX_NAME_LEN		64
#define KEYBOX_TMP_BUF_SIZE	2048

struct sunxi_keybox_input {
	char name[KEYBOX_NAME_LEN];
	uint32_t len;
	uint32_t flags;
	uint32_t write_protect;
	uint8_t data[];
};

struct sunxi_keybox_slot {
	char name[KEYBOX_NAME_LEN];
	uint32_t valid;
	uint32_t len;
	uint32_t write_protect;
	void *data;
};

static struct sunxi_keybox_slot keybox_table[KEYBOX_MAX_ITEMS];

/* 16-byte CBC key at stock 0x41b494b4 used for encrypted DRM keyboxes */
uint8_t sunxi_keybox_cbc_key[16] = {
	0x6d, 0x70, 0x56, 0xff, 0xba, 0x55, 0x61, 0xdd,
	0x06, 0x51, 0xbe, 0xa7, 0xd2, 0xe8, 0x83, 0x60,
};

int sunxi_aes_decrypt_with_hardware_key(uint32_t dst_pa, uint32_t src_pa,
					int len, const void *key,
					uint32_t key_len, uint32_t sym_ctl,
					uint8_t dir);
int sunxi_aes_decrypt_with_hardware_ssk(uint32_t dst_pa, uint32_t src_pa,
					int len);
int sunxi_aes_decrypt_with_hardware_cbc(uint32_t dst_pa, uint32_t src_pa,
					int len, const void *key);

int sunxi_keybox_data_decrypt(void *dst, struct sunxi_keybox_input *in);
int sunxi_keybox_store(struct sunxi_keybox_input *in);
int sunxi_keybox_read(const char *name, void *dst, uint32_t len);

int sunxi_keybox_data_decrypt(void *dst, struct sunxi_keybox_input *in)
{
	struct tee_hw_unique_key hwkey;
	uint32_t dst_pa, src_pa;

	if ((in->flags & 0xf0000000U) == 0x10000000U) {
		tee_otp_get_hw_unique_key(&hwkey);
		dst_pa = virt_to_phys(dst);
		src_pa = virt_to_phys(in->data);
		if (sunxi_aes_decrypt_with_hardware_key(dst_pa, src_pa,
							(int)in->len,
							hwkey.data, 16,
							0x100U, 1) != 0) {
			trace_printf(__func__, 140, TRACE_ERROR, true,
				     "keybox decrytp fail\n");
			return -1;
		}
	} else {
		dst_pa = virt_to_phys(dst);
		src_pa = virt_to_phys(in->data);
		if (sunxi_aes_decrypt_with_hardware_ssk(dst_pa, src_pa,
							(int)in->len) != 0) {
			trace_printf(__func__, 150, TRACE_ERROR, true,
				     "sunxi_aes_decrypt_with_hardware_ssk run fail\n");
			return -1;
		}
	}

	return 0;
}

int sunxi_keybox_store(struct sunxi_keybox_input *in)
{
	char lower_name[KEYBOX_NAME_LEN];
	int i;
	uint8_t *tmp_buf;
	const char *p;
	char *q;

	if (in->len == 0)
		return -1;

	memset(lower_name, 0, sizeof(lower_name));
	p = in->name;
	q = lower_name;
	while (*p) {
		char c = *p++;
		if ((uint8_t)(c - 'A') <= 25U)
			c = (char)(c + 32);
		*q++ = c;
	}

	for (i = 0; i < KEYBOX_MAX_ITEMS; i++) {
		if (keybox_table[i].valid &&
		    strcmp(lower_name, keybox_table[i].name) == 0) {
			if (keybox_table[i].write_protect == 1 ||
			    in->write_protect != 0) {
				keybox_table[i].write_protect = 2;
				break;
			}
			trace_printf(__func__, 187, TRACE_ERROR, true,
				     "the same item %s has already exist\n",
				     lower_name);
			return -1;
		}
	}

	if (i == KEYBOX_MAX_ITEMS) {
		for (i = 0; i < KEYBOX_MAX_ITEMS; i++) {
			if (!keybox_table[i].valid)
				break;
		}
		if (i == KEYBOX_MAX_ITEMS) {
			trace_printf(__func__, 204, TRACE_ERROR, true,
				     "all item has been used\n");
			return -1;
		}
	}

	keybox_table[i].len = in->len;
	memcpy(keybox_table[i].name, lower_name, strlen(lower_name));
	keybox_table[i].data = malloc(in->len);
	if (!keybox_table[i].data) {
		trace_printf(__func__, 213, TRACE_ERROR, true,
			     "sunxi keybox fail to malloc memory\n");
		return -1;
	}

	tmp_buf = malloc(KEYBOX_TMP_BUF_SIZE);
	if (!tmp_buf)
		return -1;

	if (strcmp(lower_name, "widevine") == 0 ||
	    strcmp(lower_name, "ec_key") == 0 ||
	    strcmp(lower_name, "rsa_key") == 0 ||
	    strcmp(lower_name, "ec_cert1") == 0 ||
	    strcmp(lower_name, "ec_cert2") == 0 ||
	    strcmp(lower_name, "ec_cert3") == 0 ||
	    strcmp(lower_name, "rsa_cert1") == 0 ||
	    strcmp(lower_name, "rsa_cert2") == 0 ||
	    strcmp(lower_name, "rsa_cert3") == 0) {
		memset(tmp_buf, 0, KEYBOX_TMP_BUF_SIZE);
		trace_printf(NULL, 0, TRACE_INFO, true,
			     "Do secure storage decrypted !!\n");
		if (sunxi_keybox_data_decrypt(tmp_buf, in) != 0) {
			trace_printf(__func__, 227, TRACE_ERROR, true,
				     "sunxi_aes_decrypt_with_hardware_ssk run fail\n");
			free(tmp_buf);
			return -1;
		}
		if (in->flags & 1U) {
			uint32_t dst_pa, src_pa;

			trace_printf(NULL, 0, TRACE_INFO, true,
				     "keybox is encrypted, now try to decrypted it!!\n");
			dst_pa = virt_to_phys(keybox_table[i].data);
			src_pa = virt_to_phys(tmp_buf);
			if (sunxi_aes_decrypt_with_hardware_cbc(dst_pa, src_pa,
								(int)in->len,
								sunxi_keybox_cbc_key) != 0) {
				trace_printf(__func__, 247, TRACE_ERROR, true,
					     "sunxi_aes_decrypt_with_hardware run fail\n");
				free(tmp_buf);
				return -1;
			}
		} else {
			memcpy(keybox_table[i].data, tmp_buf, in->len);
		}
	} else if (strcmp(lower_name, "hdcpkey") == 0 ||
		   strcmp(lower_name, "verify-boot") == 0) {
		memcpy(keybox_table[i].data, in->data, in->len);
	} else {
		memset(tmp_buf, 0, KEYBOX_TMP_BUF_SIZE);
		trace_printf(NULL, 0, TRACE_INFO, true,
			     "Do secure storage decrypted !!\n");
		if (sunxi_keybox_data_decrypt(tmp_buf, in) == 0) {
			memcpy(keybox_table[i].data, tmp_buf, in->len);
		} else {
			trace_printf(__func__, 268, TRACE_ERROR, true,
				     "keybox decrytp fail\n");
			free(tmp_buf);
			return -1;
		}
	}

	keybox_table[i].valid = 1;
	free(tmp_buf);
	return 0;
}

int sunxi_keybox_read(const char *name, void *dst, uint32_t len)
{
	int i;

	for (i = 0; i < KEYBOX_MAX_ITEMS; i++) {
		if (keybox_table[i].valid) {
			int r = strcmp(keybox_table[i].name, name);

			if (r == 0) {
				if (keybox_table[i].len < len)
					memcpy(dst, keybox_table[i].data,
					       keybox_table[i].len);
				else
					memcpy(dst, keybox_table[i].data, len);
				return r;
			}
		}
	}

	return -1;
}
