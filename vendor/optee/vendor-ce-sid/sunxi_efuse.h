/* SPDX-License-Identifier: BSD-2-Clause */
#ifndef SUNXI_EFUSE_H
#define SUNXI_EFUSE_H

#include <stdint.h>
#include <stddef.h>
#include <tee_api_types.h>

#define EFUSE_KEY_NAME_LEN	64

/* Software access rules in efuse_key_map_new_t.sw_rule */
#define EFUSE_PRIVATE		0
#define EFUSE_NACCESS		1
#define EFUSE_RO		2
#define EFUSE_RW		3

/* Flag value indicating no hardware read/write protect bit */
#define EFUSE_ACL_SET_BRUN_BIT	(1U << 29)
#define EFUSE_ACL_SET_RD_FORBID_BIT (1U << 30)
#define EFUSE_BRUN_RD_OFFSET_MASK 0x00FFFFFFU

typedef struct efuse_key_map_new {
	char name[EFUSE_KEY_NAME_LEN];
	int offset;
	int size;		/* in bits */
	int rd_flag_shift;
	int burn_flag_shift;
	int sw_rule;
} efuse_key_map_new_t;

typedef struct efuse_key_info {
	char name[EFUSE_KEY_NAME_LEN];
	uint32_t len;		/* in bytes */
	uint32_t reserved;
	uint8_t *key_data;
} efuse_key_info_t;

extern efuse_key_map_new_t efuse_key_map[];

uint32_t sid_sram_read(uint32_t key_index);
uint32_t sid_read_key(uint32_t key_index);
void sid_program_key(uint32_t key_index, uint32_t key_value);
uint32_t sid_get_security_status(void);

efuse_key_map_new_t *efuse_search_key_by_name(const char *key_name);
int efuse_uni_burn_key(uint32_t key_index, uint32_t key_value);
int efuse_set_security_mode(void);
int efuse_check_permit(efuse_key_map_new_t *key_map, int burn_flag);

int sunxi_efuse_read(const char *key_name, void *rd_buf);
int sunxi_efuse_read_key(const char *key_name, uint8_t *rd_len,
			 uint8_t *rd_buf);
int sunxi_efuse_write(efuse_key_info_t *key_info);

/* External hash check used when burning rotpk */
TEE_Result sunxi_hash_check(const char *name, const uint8_t *hash);

#endif /* SUNXI_EFUSE_H */
