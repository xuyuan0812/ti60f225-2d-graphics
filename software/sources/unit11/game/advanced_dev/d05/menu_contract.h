#ifndef BOARD3_MENU_CONTRACT_H
#define BOARD3_MENU_CONTRACT_H
#include <stdint.h>
/* RV32 native-endian in-process contract; serialize fields explicitly for wire use.
 * IDs are source IDs, never rows. No pointers, allocation, floating point or assets. */
typedef struct { uint16_t original_id; uint8_t row, selected; int16_t source_reason, showcase_reason; } Board3MenuRow;
typedef char board3_row_is_eight_bytes[(sizeof(Board3MenuRow)==8)?1:-1];
static inline int board3_id(int row){return row==0?205:row==1?207:row==2?217:-1;}
static inline int board3_supported(int id){return id==205||id==207||id==217;}
#endif
