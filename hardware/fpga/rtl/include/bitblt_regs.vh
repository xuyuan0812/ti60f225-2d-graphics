`ifndef BITBLT_V1_REGS_VH
`define BITBLT_V1_REGS_VH

// Shared APB3 contract. Implementation modules consume these definitions.
`define BLT_BASE                 32'hF8100100
`define BLT_APB_SLAVE_OFFSET     32'h00000100
`define BLT_DMA_BEATS_WIDTH      32'd5
`define BLT_DMA_MAX_BEATS        32'd16
`define BLT_FRAME_A_BASE         32'h01000000
`define BLT_FRAME_B_BASE         32'h01800000
`define BLT_ASSET_BASE           32'h02000000
`define BLT_GRAPHICS_END         32'h02FF0000

`define BLT_REG_CTRL             8'h00
`define BLT_REG_CMD              8'h04
`define BLT_REG_SRC_ADDR         8'h08
`define BLT_REG_DST_ADDR         8'h0C
`define BLT_REG_RECT_SIZE        8'h10
`define BLT_REG_STRIDE           8'h14
`define BLT_REG_COLOR            8'h18
`define BLT_REG_COLORKEY         8'h1C
`define BLT_REG_ALPHA            8'h20
`define BLT_REG_STATUS           8'h24
`define BLT_REG_ERROR_CODE       8'h28
`define BLT_REG_IRQ_ENABLE       8'h2C
`define BLT_REG_ID               8'h30
`define BLT_REG_CAPS             8'h34
`define BLT_REG_DISP_CTRL        8'h40
`define BLT_REG_DISP_STATUS      8'h44
`define BLT_REG_DISP_NEXT_ADDR   8'h48
`define BLT_REG_DISP_ACTIVE_ADDR 8'h4C
`define BLT_REG_DISP_STRIDE      8'h50
`define BLT_REG_DISP_SIZE        8'h54
`define BLT_REG_DISP_FLIP        8'h58
`define BLT_REG_DISP_ERROR_CODE  8'h5C
`define BLT_REG_DISP_IRQ_ENABLE  8'h60
`define BLT_REG_DISP_FRAME_COUNT 8'h64
`define BLT_REG_DISP_FLIP_COUNT  8'h68
`define BLT_REG_WINDOW_BYTES     32'h00000100

`define BLT_ID_V1                32'h424C5431
`define BLT_CTRL_START           32'h00000001
`define BLT_CTRL_BUSY            32'h00000002
`define BLT_CTRL_VBLANK          32'h00000004
`define BLT_STATUS_BUSY          32'h00000001
`define BLT_STATUS_DONE          32'h00000002
`define BLT_STATUS_ERROR         32'h00000004
`define BLT_STATUS_W1C           32'h00000006
`define BLT_CMD_FILL             8'h01
`define BLT_CMD_COPY             8'h02
`define BLT_CMD_COLORKEY         8'h03
`define BLT_CMD_ALPHA            8'h04
`define BLT_CMD_KEY_ALPHA        8'h05
`define BLT_CAP_FILL             32'h00000001
`define BLT_CAP_COPY             32'h00000002
`define BLT_CAP_COLORKEY         32'h00000004
`define BLT_CAP_ALPHA            32'h00000008
`define BLT_CAP_DISPLAY          32'h00000010
`define BLT_CAP_REQUIRED         32'h00000013
`define BLT_DISP_ENABLE          32'h00000001
`define BLT_DISP_ENABLED         32'h00000001
`define BLT_DISP_VBLANK          32'h00000002
`define BLT_DISP_PENDING         32'h00000004
`define BLT_DISP_FLIP_DONE        32'h00000008
`define BLT_DISP_ERROR           32'h00000010
`define BLT_DISP_UNDERFLOW       32'h00000020
`define BLT_DISP_ACTIVE_VALID    32'h00000040
`define BLT_DISP_W1C             32'h00000038
`define BLT_DISP_FLIP_REQUEST    32'h00000001
`define BLT_HWERR_NONE           8'd0
`define BLT_HWERR_COMMAND        8'd1
`define BLT_HWERR_GEOMETRY       8'd2
`define BLT_HWERR_ALIGNMENT      8'd3
`define BLT_HWERR_RANGE          8'd4
`define BLT_HWERR_OVERLAP        8'd5
`define BLT_HWERR_BUS            8'd6
`define BLT_HWERR_NOT_READY      8'd7
`define BLT_DMA_TO_DEVICE        32'd0
`define BLT_DMA_BIDIRECTIONAL    32'd1

// Masks above are for AND/OR operations, not bit-select indices.
`define BLT_SIZE_W_LSB           0
`define BLT_SIZE_H_LSB           16
`define BLT_STRIDE_DST_LSB       0
`define BLT_STRIDE_SRC_LSB       16

`endif
