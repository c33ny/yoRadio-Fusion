/*
 * crc32 - nibble-table CRC-32 (IEEE 802.3), used by tinf's gzip wrapper.
 *
 * The upstream tinf crc32.c could not be fetched, so this compact
 * implementation (16-entry table instead of 256) is used instead.
 */

#include "tinf.h"

static const unsigned int crc_nibble[16] = {
	0x00000000UL, 0x1DB71064UL, 0x3B6E20C8UL, 0x26D930ACUL,
	0x76DC4190UL, 0x6B6B51F4UL, 0x4DB26158UL, 0x5005713CUL,
	0xEDB88320UL, 0xF00F9344UL, 0xD6D6A3E8UL, 0xCB61B38CUL,
	0x9B64C2B0UL, 0x86D3D2D4UL, 0xA00AE278UL, 0xBDBDF21CUL
};

unsigned int TINFCC tinf_crc32(const void *data, unsigned int length)
{
	const unsigned char *p = (const unsigned char *) data;
	unsigned int crc = 0xFFFFFFFFUL;
	unsigned int i;

	for (i = 0; i < length; i++) {
		crc ^= p[i];
		crc = (crc >> 4) ^ crc_nibble[crc & 0x0F];
		crc = (crc >> 4) ^ crc_nibble[crc & 0x0F];
	}

	return crc ^ 0xFFFFFFFFUL;
}
