#ifndef EXPANDED_IMAGE_CONTRACT_H
#define EXPANDED_IMAGE_CONTRACT_H
#include <stdint.h>
#include <stddef.h>
#define BI_FLASH_START UINT32_C(0x00380000)
#define BI_HEADER_BYTES 64u
#define BI_LOAD_START UINT32_C(0x00001000)
#define BI_LOAD_END UINT32_C(0x003f0000)
#define BI_MAGIC UINT32_C(0x31494d47) /* Little-endian GMI1 */
/* Byte layout, all u32 little endian: magic,version,header_bytes,payload_bytes,
 * load_address,entry_address,flags,payload_crc32,header_crc32,reserved[7].
 * Header CRC covers all64 bytes with bytes32..35 zeroed. Standard reflected
 * CRC-32 polynomial0xedb88320, init/final XOR0xffffffff. Not authentication. */
typedef struct {uint32_t payload_bytes,payload_crc32;} BiImage;
typedef enum {BI_OK=0,BI_BAD_CONFIG,BI_BAD_HEADER,BI_BAD_RANGE,BI_BAD_CHECKSUM,BI_READ_FAILED} BiResult;
/* Read callback fills exactly size bytes or returns0. Bounds checked BEFORE
 * callback. Provider must report read failures honestly; no auto retry. */
typedef int (*BiRead)(void*,uint32_t,uint8_t*,uint32_t);
uint32_t bi_crc32(uint32_t state,const uint8_t *bytes,size_t count);
BiResult bi_validate_header(const uint8_t header[64],uint32_t flash_limit,BiImage *image);
BiResult bi_load(BiRead read,void *ctx,uint32_t flash_limit,uint8_t *destination,BiImage *image);
#endif
