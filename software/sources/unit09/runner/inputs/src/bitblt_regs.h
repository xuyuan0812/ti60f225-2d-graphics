#ifndef BITBLT_V1_REGS_H
#define BITBLT_V1_REGS_H

#include <stdint.h>

/* Register offsets and feature bits shared by the APB3 driver and graphics core. */
#define BLT_BASE                UINT32_C(0xF8100100)
#define BLT_APB_SLAVE_OFFSET    UINT32_C(0x100)
#define BLT_DMA_BEATS_WIDTH     5u
#define BLT_DMA_MAX_BEATS       16u
#define BLT_FRAME_A_BASE        UINT32_C(0x01000000)
#define BLT_FRAME_B_BASE        UINT32_C(0x01800000)
#define BLT_ASSET_BASE          UINT32_C(0x02000000)
#define BLT_GRAPHICS_END        UINT32_C(0x02FF0000)

#define BLT_REG_CTRL            0x00u
#define BLT_REG_CMD             0x04u
#define BLT_REG_SRC_ADDR        0x08u
#define BLT_REG_DST_ADDR        0x0Cu
#define BLT_REG_RECT_SIZE       0x10u
#define BLT_REG_STRIDE          0x14u
#define BLT_REG_COLOR           0x18u
#define BLT_REG_COLORKEY        0x1Cu
#define BLT_REG_ALPHA           0x20u
#define BLT_REG_STATUS          0x24u
#define BLT_REG_ERROR_CODE      0x28u
#define BLT_REG_IRQ_ENABLE      0x2Cu
#define BLT_REG_ID              0x30u
#define BLT_REG_CAPS            0x34u
#define BLT_REG_DISP_CTRL       0x40u
#define BLT_REG_DISP_STATUS     0x44u
#define BLT_REG_DISP_NEXT_ADDR  0x48u
#define BLT_REG_DISP_ACTIVE_ADDR 0x4Cu
#define BLT_REG_DISP_STRIDE     0x50u
#define BLT_REG_DISP_SIZE       0x54u
#define BLT_REG_DISP_FLIP       0x58u
#define BLT_REG_DISP_ERROR_CODE 0x5Cu
#define BLT_REG_DISP_IRQ_ENABLE 0x60u
#define BLT_REG_DISP_FRAME_COUNT 0x64u
#define BLT_REG_DISP_FLIP_COUNT 0x68u
#define BLT_REG_WINDOW_BYTES    0x100u

#define BLT_ID_V1               UINT32_C(0x424C5431)
#define BLT_CTRL_START          (UINT32_C(1) << 0)
#define BLT_CTRL_BUSY           (UINT32_C(1) << 1)
#define BLT_CTRL_VBLANK         (UINT32_C(1) << 2)
#define BLT_STATUS_BUSY         (UINT32_C(1) << 0)
#define BLT_STATUS_DONE         (UINT32_C(1) << 1)
#define BLT_STATUS_ERROR        (UINT32_C(1) << 2)
#define BLT_STATUS_W1C          UINT32_C(0x06)

#define BLT_CMD_FILL            0x01u
#define BLT_CMD_COPY            0x02u
#define BLT_CMD_COLORKEY        0x03u
#define BLT_CMD_ALPHA           0x04u
#define BLT_CMD_KEY_ALPHA       0x05u

#define BLT_CAP_FILL            (UINT32_C(1) << 0)
#define BLT_CAP_COPY            (UINT32_C(1) << 1)
#define BLT_CAP_COLORKEY        (UINT32_C(1) << 2)
#define BLT_CAP_ALPHA           (UINT32_C(1) << 3)
#define BLT_CAP_DISPLAY         (UINT32_C(1) << 4)
#define BLT_CAP_REQUIRED        UINT32_C(0x13)

#define BLT_DISP_ENABLE         (UINT32_C(1) << 0)
#define BLT_DISP_ENABLED        (UINT32_C(1) << 0)
#define BLT_DISP_VBLANK         (UINT32_C(1) << 1)
#define BLT_DISP_PENDING        (UINT32_C(1) << 2)
#define BLT_DISP_FLIP_DONE      (UINT32_C(1) << 3)
#define BLT_DISP_ERROR          (UINT32_C(1) << 4)
#define BLT_DISP_UNDERFLOW      (UINT32_C(1) << 5)
#define BLT_DISP_ACTIVE_VALID   (UINT32_C(1) << 6)
#define BLT_DISP_W1C            UINT32_C(0x38)
#define BLT_DISP_FLIP_REQUEST   (UINT32_C(1) << 0)

#define BLT_HWERR_NONE          0u
#define BLT_HWERR_COMMAND       1u
#define BLT_HWERR_GEOMETRY      2u
#define BLT_HWERR_ALIGNMENT     3u
#define BLT_HWERR_RANGE         4u
#define BLT_HWERR_OVERLAP       5u
#define BLT_HWERR_BUS           6u
#define BLT_HWERR_NOT_READY     7u

#define BLT_DMA_TO_DEVICE       0u
#define BLT_DMA_BIDIRECTIONAL   1u

static inline uint32_t blt_pack_u16(uint16_t lo, uint16_t hi)
{
    return (uint32_t)lo | ((uint32_t)hi << 16);
}

#endif
