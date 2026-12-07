#ifndef STORAGE_BLT_OFFSET_POLICY_H
#define STORAGE_BLT_OFFSET_POLICY_H
#include <stdbool.h>
#include <stdint.h>
#include "bitblt_regs.h"
/* Address-domain restriction, not per-register access permission or IO timeout. */
static inline bool storage_blt_offset_allowed(uint32_t offset)
{
    switch (offset) {
    case BLT_REG_CTRL:
    case BLT_REG_CMD:
    case BLT_REG_SRC_ADDR:
    case BLT_REG_DST_ADDR:
    case BLT_REG_RECT_SIZE:
    case BLT_REG_STRIDE:
    case BLT_REG_COLOR:
    case BLT_REG_COLORKEY:
    case BLT_REG_ALPHA:
    case BLT_REG_STATUS:
    case BLT_REG_ERROR_CODE:
    case BLT_REG_IRQ_ENABLE:
    case BLT_REG_ID:
    case BLT_REG_CAPS:
    case BLT_REG_DISP_CTRL:
    case BLT_REG_DISP_STATUS:
    case BLT_REG_DISP_NEXT_ADDR:
    case BLT_REG_DISP_ACTIVE_ADDR:
    case BLT_REG_DISP_STRIDE:
    case BLT_REG_DISP_SIZE:
    case BLT_REG_DISP_FLIP:
    case BLT_REG_DISP_ERROR_CODE:
    case BLT_REG_DISP_IRQ_ENABLE:
    case BLT_REG_DISP_FRAME_COUNT:
    case BLT_REG_DISP_FLIP_COUNT:
        return true;
    default:
        return false;
    }
}
#endif
