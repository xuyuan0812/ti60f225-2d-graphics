`include "include/bitblt_regs.vh"
`timescale 1ns/1ps

// Same user_clk/reset domain as the core, arbiter and DDR executor.
// PADDR carries the full SoC user-window offset: 0x0100..0x01ff.
// Slave selection uses the full window; commands use 32-bit APB transfers.
// The top-level design supplies the CAPABILITIES parameter.
// Display control resides in the scanout block; CAP_DISPLAY is masked here.
module bitblt_apb #(
    parameter MAX_BURST_BEATS = `BLT_DMA_MAX_BEATS,
    parameter [31:0] CAPABILITIES = 32'd0
)(
    input wire user_clk, dma_rst_n, ddr_ready,
    input wire [15:0] apb_paddr,
    input wire apb_psel, apb_penable, apb_pwrite,
    input wire [31:0] apb_pwdata,
    output wire apb_pready,
    output reg [31:0] apb_prdata,
    output wire apb_pslverror,
    output wire irq,
    output wire req_valid, input wire req_ready,
    output wire req_write, output wire [31:0] req_addr,
    output wire [4:0] req_beats,
    output wire wr_valid, input wire wr_ready,
    output wire [31:0] wr_data, output wire [3:0] wr_strb,
    output wire wr_last,
    input wire rd_valid, output wire rd_ready,
    input wire [31:0] rd_data, input wire rd_last,
    input wire [1:0] rd_resp,
    input wire rsp_valid, output wire rsp_ready,
    input wire rsp_error, input wire [7:0] rsp_code
);
localparam [31:0] CAPS = CAPABILITIES & 32'h00000fef;
reg [7:0] cmd_reg, alpha_reg;
reg [31:0] src_reg, dst_reg, size_reg, stride_reg;
reg [15:0] color_reg, key_reg;
reg [2:1] irq_enable;
reg start, status_clr;
reg done_reg, error_reg, core_done_d, core_error_d;
reg [7:0] error_code_reg;
wire core_busy, core_done, core_error;
wire [7:0] core_error_code;
// Cover both launch and result handoff: ordered reads must never observe an
// idle gap between acceptance and the APB-visible terminal event.
wire completion_pending = (core_done && !core_done_d) ||
                          (core_error && !core_error_d);
wire busy = start || core_busy || completion_pending;
wire selected = apb_paddr[15:8] == 8'h01;
wire aligned = apb_paddr[1:0] == 0;
wire [7:0] offset = apb_paddr[7:0];
wire access = dma_rst_n && apb_psel && apb_penable;
reg writable, parameter_reg;

always @* begin
    writable = 1'b0;
    parameter_reg = 1'b0;
    case (offset)
        `BLT_REG_CMD, `BLT_REG_SRC_ADDR, `BLT_REG_DST_ADDR,
        `BLT_REG_RECT_SIZE, `BLT_REG_STRIDE, `BLT_REG_COLOR,
        `BLT_REG_COLORKEY, `BLT_REG_ALPHA: begin
            writable = 1'b1;
            parameter_reg = 1'b1;
        end
        `BLT_REG_CTRL, `BLT_REG_STATUS, `BLT_REG_IRQ_ENABLE:
            writable = 1'b1;
        default: begin end
    endcase
end
wire write_blocked = !writable ||
    (busy && (parameter_reg || offset == `BLT_REG_STATUS ||
              (offset == `BLT_REG_CTRL && apb_pwdata[0])));
assign apb_pready = 1'b1;
assign apb_pslverror = access &&
    (!selected || !aligned || (apb_pwrite && write_blocked));
wire write_fire = access && apb_pwrite && !apb_pslverror;
wire launch = write_fire && offset == `BLT_REG_CTRL && apb_pwdata[0];
wire clear_done = write_fire && offset == `BLT_REG_STATUS && apb_pwdata[1];
wire clear_error = write_fire && offset == `BLT_REG_STATUS && apb_pwdata[2];
assign irq = dma_rst_n && ((done_reg && irq_enable[1]) ||
                          (error_reg && irq_enable[2]));

always @* begin
    apb_prdata = 0;
    if (dma_rst_n && apb_psel && !apb_pwrite && selected && aligned)
        case (offset)
            `BLT_REG_CTRL: apb_prdata = {30'd0, busy, 1'b0};
            `BLT_REG_CMD: apb_prdata = {24'd0, cmd_reg};
            `BLT_REG_SRC_ADDR: apb_prdata = src_reg;
            `BLT_REG_DST_ADDR: apb_prdata = dst_reg;
            `BLT_REG_RECT_SIZE: apb_prdata = size_reg;
            `BLT_REG_STRIDE: apb_prdata = stride_reg;
            `BLT_REG_COLOR: apb_prdata = {16'd0, color_reg};
            `BLT_REG_COLORKEY: apb_prdata = {16'd0, key_reg};
            `BLT_REG_ALPHA: apb_prdata = {24'd0, alpha_reg};
            `BLT_REG_STATUS: apb_prdata = {29'd0, error_reg, done_reg, busy};
            `BLT_REG_ERROR_CODE: apb_prdata = {24'd0, error_code_reg};
            `BLT_REG_IRQ_ENABLE: apb_prdata = {29'd0, irq_enable, 1'b0};
            `BLT_REG_ID: apb_prdata = `BLT_ID_V1;
            `BLT_REG_CAPS: apb_prdata = CAPS;
            default: begin end // Aligned reserved offsets read zero.
        endcase
end

always @(posedge user_clk or negedge dma_rst_n) begin
    if (!dma_rst_n) begin
        cmd_reg <= 0; alpha_reg <= 0; src_reg <= 0; dst_reg <= 0;
        size_reg <= 0; stride_reg <= 0; color_reg <= 0; key_reg <= 0;
        irq_enable <= 0; start <= 0; status_clr <= 0;
        done_reg <= 0; error_reg <= 0; error_code_reg <= 0;
        core_done_d <= 0; core_error_d <= 0;
    end else begin
        start <= launch;
        // Clear only the requested terminal event. B's status_clr clears both;
        // the terminal states are mutually exclusive, so the other is absent.
        status_clr <= (clear_done && done_reg) || (clear_error && error_reg);
        core_done_d <= core_done;
        core_error_d <= core_error;
        if (write_fire) case (offset)
            `BLT_REG_CMD: cmd_reg <= apb_pwdata[7:0];
            `BLT_REG_SRC_ADDR: src_reg <= apb_pwdata;
            `BLT_REG_DST_ADDR: dst_reg <= apb_pwdata;
            `BLT_REG_RECT_SIZE: size_reg <= apb_pwdata;
            `BLT_REG_STRIDE: stride_reg <= apb_pwdata;
            `BLT_REG_COLOR: color_reg <= apb_pwdata[15:0];
            `BLT_REG_COLORKEY: key_reg <= apb_pwdata[15:0];
            `BLT_REG_ALPHA: alpha_reg <= apb_pwdata[7:0];
            `BLT_REG_IRQ_ENABLE: irq_enable <= apb_pwdata[2:1];
            default: begin end
        endcase
        if (launch) begin
            done_reg <= 0; error_reg <= 0; error_code_reg <= 0;
        end else begin
            if (clear_done) done_reg <= 0;
            if (clear_error) begin error_reg <= 0; error_code_reg <= 0; end
            // Edge capture prevents a held terminal level reasserting a W1C.
            // New events take priority over a simultaneous software clear.
            if (core_done && !core_done_d) begin
                done_reg <= 1; error_reg <= 0; error_code_reg <= 0;
            end
            if (core_error && !core_error_d) begin
                done_reg <= 0; error_reg <= 1; error_code_reg <= core_error_code;
            end
        end
    end
end

wire command_enabled =
    (cmd_reg == `BLT_CMD_FILL && CAPS[0]) ||
    (cmd_reg == `BLT_CMD_COPY && CAPS[1]) ||
    (cmd_reg == `BLT_CMD_COLORKEY && CAPS[2]) ||
    (cmd_reg == `BLT_CMD_ALPHA && CAPS[3]) ||
    (cmd_reg == `BLT_CMD_KEY_ALPHA && CAPS[2] && CAPS[3]) ||
    (cmd_reg == 8'h06 && CAPS[5]) ||
    (cmd_reg == 8'h0a && CAPS[9]) ||
    (cmd_reg == 8'h0c && CAPS[10]) ||
    (cmd_reg == 8'h0d && CAPS[10] && CAPS[11]);
// Unsupported commands report COMMAND with zero DDR traffic, even if software
// bypasses its CAPS checks. Display registers remain reserved in this stage.
bitblt_queue_core #(.MAX_BURST_BEATS(MAX_BURST_BEATS),.ENABLE_QUEUE(CAPABILITIES[5]),.EXTENDED_READS(CAPABILITIES[5]),.ENABLE_AFFINE(CAPABILITIES[6]),.ENABLE_MODEL(CAPABILITIES[7]),.ENABLE_LASER(CAPABILITIES[9]),.ENABLE_MASK(CAPABILITIES[10]),.ENABLE_VERTEX(CAPABILITIES[11])) u_core(
    .user_clk(user_clk), .dma_rst_n(dma_rst_n), .ddr_ready(ddr_ready),
    .cmd(command_enabled ? cmd_reg : 8'd0),
    .src_addr(src_reg), .dst_addr(dst_reg),
    .w(size_reg[15:0]), .h(size_reg[31:16]),
    .src_stride(stride_reg[31:16]), .dst_stride(stride_reg[15:0]),
    .color(color_reg), .colorkey(key_reg), .alpha(alpha_reg),
    .start(start), .status_clr(status_clr),
    .busy(core_busy), .done(core_done), .error(core_error),
    .error_code(core_error_code),
    .req_valid(req_valid), .req_ready(req_ready), .req_write(req_write),
    .req_addr(req_addr), .req_beats(req_beats),
    .wr_valid(wr_valid), .wr_ready(wr_ready), .wr_data(wr_data),
    .wr_strb(wr_strb), .wr_last(wr_last),
    .rd_valid(rd_valid), .rd_ready(rd_ready), .rd_data(rd_data),
    .rd_last(rd_last), .rd_resp(rd_resp),
    .rsp_valid(rsp_valid), .rsp_ready(rsp_ready),
    .rsp_error(rsp_error), .rsp_code(rsp_code)
);
endmodule
