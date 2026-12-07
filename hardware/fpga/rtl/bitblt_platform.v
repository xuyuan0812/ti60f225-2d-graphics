`include "include/bitblt_regs.vh"
`timescale 1ns/1ps
// Formal APB window: graphics client c0 and display client c1. The existing
// graphics-only stage remains independently reproducible with bitblt_apb.v.
module bitblt_platform #(
    parameter MAX_BURST_BEATS=16, WIDTH=640, HEIGHT=480, FIFO_BITS=10,
    parameter [31:0] CAPABILITIES=0
)(
    input wire user_clk, dma_rst_n, ddr_ready,
    input wire pixel_clk, video_ready, video_de, video_vs, video_vblank, video_flip_window,
    input wire [15:0] apb_paddr,
    input wire apb_psel, apb_penable, apb_pwrite,
    input wire [31:0] apb_pwdata,
    output wire apb_pready, apb_pslverror,
    output wire [31:0] apb_prdata, output wire irq,
    output wire display_mode, output wire [23:0] pixel_rgb,
    output wire req_valid, input wire req_ready,
    output wire req_write, output wire [31:0] req_addr, output wire [4:0] req_beats,
    output wire wr_valid, input wire wr_ready,
    output wire [31:0] wr_data, output wire [3:0] wr_strb, output wire wr_last,
    input wire rd_valid, output wire rd_ready,
    input wire [31:0] rd_data, input wire rd_last, input wire [1:0] rd_resp,
    input wire rsp_valid, output wire rsp_ready, input wire rsp_error, input wire [7:0] rsp_code,
    output wire disp_req_valid, input wire disp_req_ready,
    output wire [31:0] disp_req_addr, output wire [4:0] disp_req_beats,
    input wire disp_rd_valid, output wire disp_rd_ready,
    input wire [31:0] disp_rd_data, input wire disp_rd_last, input wire [1:0] disp_rd_resp,
    input wire disp_rsp_valid, output wire disp_rsp_ready,
    input wire disp_rsp_error, input wire [7:0] disp_rsp_code,
    output wire [31:0] display_status, display_frames, display_flips,
    output wire [31:0] display_underflows, display_errors
);
wire display_select=CAPABILITIES[4] && apb_paddr[7:6]!=0;
wire [31:0] gfx_data, disp_data;
wire gfx_ready, gfx_error, gfx_irq, disp_ready, disp_error, disp_irq, blank;
wire caps_read=apb_paddr[7:0]==`BLT_REG_CAPS && !apb_pwrite;
wire ctrl_read=apb_paddr[7:0]==`BLT_REG_CTRL && !apb_pwrite;
assign apb_prdata=display_select ? disp_data :
    (caps_read ? (CAPABILITIES & 32'hfff) : gfx_data | (ctrl_read && CAPABILITIES[4] && blank ? 32'd4 : 0));
assign apb_pready=display_select ? disp_ready : gfx_ready;
assign apb_pslverror=display_select ? disp_error : gfx_error;
assign irq=gfx_irq || (CAPABILITIES[4] && disp_irq);
bitblt_apb #(.MAX_BURST_BEATS(MAX_BURST_BEATS),.CAPABILITIES(CAPABILITIES)) u_graphics(
    .user_clk(user_clk),.dma_rst_n(dma_rst_n),.ddr_ready(ddr_ready),
    .apb_paddr(apb_paddr),.apb_psel(apb_psel && !display_select),
    .apb_penable(apb_penable),.apb_pwrite(apb_pwrite),.apb_pwdata(apb_pwdata),
    .apb_pready(gfx_ready),.apb_prdata(gfx_data),.apb_pslverror(gfx_error),.irq(gfx_irq),
    .req_valid(req_valid),.req_ready(req_ready),.req_write(req_write),.req_addr(req_addr),.req_beats(req_beats),
    .wr_valid(wr_valid),.wr_ready(wr_ready),.wr_data(wr_data),.wr_strb(wr_strb),.wr_last(wr_last),
    .rd_valid(rd_valid),.rd_ready(rd_ready),.rd_data(rd_data),.rd_last(rd_last),.rd_resp(rd_resp),
    .rsp_valid(rsp_valid),.rsp_ready(rsp_ready),.rsp_error(rsp_error),.rsp_code(rsp_code)
);
bitblt_display #(.WIDTH(WIDTH),.HEIGHT(HEIGHT),.FIFO_BITS(FIFO_BITS),
                 .MAX_BURST_BEATS(MAX_BURST_BEATS)) u_display(
    .user_clk(user_clk),.reset_n(dma_rst_n),.ddr_ready(ddr_ready),
    .pixel_clk(pixel_clk),.video_ready(video_ready),.video_de(video_de),.video_vs(video_vs),
    .video_vblank(video_vblank),.video_flip_window(video_flip_window),
    .apb_paddr(apb_paddr),.apb_psel(apb_psel && display_select),
    .apb_penable(apb_penable),.apb_pwrite(apb_pwrite),.apb_pwdata(apb_pwdata),
    .apb_pready(disp_ready),.apb_prdata(disp_data),.apb_pslverror(disp_error),.irq(disp_irq),.vblank(blank),
    .display_mode(display_mode),.pixel_rgb(pixel_rgb),
    .req_valid(disp_req_valid),.req_ready(disp_req_ready),.req_addr(disp_req_addr),.req_beats(disp_req_beats),
    .rd_valid(disp_rd_valid),.rd_ready(disp_rd_ready),.rd_data(disp_rd_data),
    .rd_last(disp_rd_last),.rd_resp(disp_rd_resp),
    .rsp_valid(disp_rsp_valid),.rsp_ready(disp_rsp_ready),.rsp_error(disp_rsp_error),.rsp_code(disp_rsp_code),
    .status(display_status),.frame_count(display_frames),.flip_count(display_flips),
    .underflow_count(display_underflows),.bus_error_count(display_errors)
);
endmodule
