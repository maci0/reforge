/* SPDX-License-Identifier: BSD-2-Clause */
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <trace.h>
#include <tee_api_defines.h>
#include <tee_api_types.h>

struct sunxi_hash_entry {
	char name[16];
	uint8_t hash[32];
};

extern int sunxi_hash_count;
extern struct sunxi_hash_entry *sunxi_hash_list;

void sunxi_dump(const void *inbuf, int len);
TEE_Result sunxi_hash_check(const char *name, const uint8_t *hash);
TEE_Result sunxi_hash_get(const char *name, uint8_t *hash_out);

void sunxi_dump(const void *inbuf, int len)
{
	int i;
	const uint8_t *buf = inbuf;
	char line[52];
	char *p = line;

	trace_printf(NULL, 0, TRACE_ERROR, true, "inbuf:%p\n", inbuf);
	for (i = 0; i < len; i++) {
		snprintf(p, 5, "%02x ", buf[i]);
		p += 3;
		if (i % 16 == 15) {
			trace_printf(NULL, 0, TRACE_ERROR, true, "%s\n", line);
			p = line;
		}
	}
	if (i % 16 != 0)
		trace_printf(NULL, 0, TRACE_ERROR, true, "%s\n", line);
}

TEE_Result sunxi_hash_check(const char *name, const uint8_t *hash)
{
	int i;

	for (i = 0; i < sunxi_hash_count; i++) {
		if (strlen(name) == strlen(sunxi_hash_list[i].name) &&
		    memcmp(name, sunxi_hash_list[i].name, strlen(name)) == 0) {
			if (memcmp(hash, sunxi_hash_list[i].hash, 32) != 0) {
				trace_printf(__func__, 83, TRACE_ERROR, true,
					     "check %s hash failed\n", name);
				trace_printf(__func__, 84, TRACE_ERROR, true,
					     "input hash\n");
				sunxi_dump(hash, 32);
				trace_printf(__func__, 86, TRACE_ERROR, true,
					     "stored hash\n");
				sunxi_dump(sunxi_hash_list[i].hash, 32);
				return TEE_ERROR_SECURITY;
			}
			return TEE_SUCCESS;
		}
	}

	return TEE_ERROR_BAD_PARAMETERS;
}

TEE_Result sunxi_hash_get(const char *name, uint8_t *hash_out)
{
	int i;

	for (i = 0; i < sunxi_hash_count; i++) {
		if (strlen(name) == strlen(sunxi_hash_list[i].name) &&
		    memcmp(name, sunxi_hash_list[i].name, strlen(name)) == 0) {
			memcpy(hash_out, sunxi_hash_list[i].hash, 32);
			return TEE_SUCCESS;
		}
	}

	return TEE_ERROR_BAD_PARAMETERS;
}
