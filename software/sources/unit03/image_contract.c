#include "image_contract.h"
static uint32_t le32(const uint8_t *p) {return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);}
uint32_t bi_crc32(uint32_t state,const uint8_t *p,size_t n) {
 while(n--){state^=*p++;for(unsigned k=0;k<8;k++)state=(state>>1)^(UINT32_C(0xedb88320)&(0u-(state&1u)));}return state;
}
BiResult bi_validate_header(const uint8_t h[64],uint32_t limit,BiImage *out) {
 uint8_t copy[64];uint32_t n,crc;
 *out=(BiImage){0};
 /* SPI uses24-bit addressing. No subtraction before order checks. */
 if(limit>UINT32_C(0x01000000)||limit<=BI_FLASH_START+BI_HEADER_BYTES)return BI_BAD_CONFIG;
 for(unsigned k=0;k<64;k++)copy[k]=h[k];
 for(unsigned k=32;k<36;k++)copy[k]=0;
 crc=bi_crc32(UINT32_C(0xffffffff),copy,64)^UINT32_C(0xffffffff);
 if(le32(h)!=BI_MAGIC||le32(h+4)!=1||le32(h+8)!=64||le32(h+16)!=BI_LOAD_START||le32(h+20)!=BI_LOAD_START||le32(h+24)!=0||crc!=le32(h+32))return BI_BAD_HEADER;
 for(unsigned k=36;k<64;k++)if(h[k])return BI_BAD_HEADER;
 n=le32(h+12);
 if(!n||(n&3u)||n>BI_LOAD_END-BI_LOAD_START||n>limit-BI_FLASH_START-BI_HEADER_BYTES)return BI_BAD_RANGE;
 out->payload_bytes=n;out->payload_crc32=le32(h+28);return BI_OK;
}
BiResult bi_load(BiRead read,void *ctx,uint32_t limit,uint8_t *dest,BiImage *out) {
 uint8_t header[64],chunk[64];uint32_t crc=UINT32_C(0xffffffff),offset=0;BiResult result;
 *out=(BiImage){0};
 if(!read||!dest||limit>UINT32_C(0x01000000)||limit<=BI_FLASH_START+BI_HEADER_BYTES)return BI_BAD_CONFIG;
 if(!read(ctx,BI_FLASH_START,header,64))return BI_READ_FAILED;
 result=bi_validate_header(header,limit,out);if(result!=BI_OK)return result;
 while(offset<out->payload_bytes){uint32_t n=out->payload_bytes-offset;if(n>64)n=64;
  if(!read(ctx,BI_FLASH_START+64+offset,chunk,n))return BI_READ_FAILED;
  crc=bi_crc32(crc,chunk,n);for(uint32_t k=0;k<n;k++)dest[offset+k]=chunk[k];offset+=n;
 }
 if((crc^UINT32_C(0xffffffff))!=out->payload_crc32)return BI_BAD_CHECKSUM;
 return BI_OK;
}
