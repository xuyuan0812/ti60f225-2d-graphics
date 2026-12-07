//***************************************************************/
// Module Name   : bitblt_axi_engine.v
// Abstract      : BitBlt DDR AXI transaction engine
//***************************************************************/
`include "include/bitblt_regs.vh"
`timescale 1ps/1ps

module bitblt_axi_engine #
(
    parameter                       MAX_BURST_BEATS = `BLT_DMA_MAX_BEATS,
    parameter EXTENDED_READS=0
)
(
    // Clock, reset and platform status
    input  wire                     user_clk,
    input  wire                     dma_rst_n,
    input  wire                     ddr_ready,

    // Client request
    input  wire                     req_valid,
    output wire                     req_ready,
    input  wire                     req_write,
    input  wire [31:0]              req_addr,
    input  wire [4:0]               req_beats,

    // Client write data
    input  wire                     wr_valid,
    output wire                     wr_ready,
    input  wire [31:0]              wr_data,
    input  wire [3:0]               wr_strb,
    input  wire                     wr_last,

    // Client read data
    output wire                     rd_valid,
    input  wire                     rd_ready,
    output wire [31:0]              rd_data,
    output wire                     rd_last,
    output wire [1:0]               rd_resp,

    // Client transaction result
    output wire                     rsp_valid,
    input  wire                     rsp_ready,
    output wire                     rsp_error,
    output wire [7:0]               rsp_code,

    // AXI write address
    output wire                     m_axi_awvalid,
    input  wire                     m_axi_awready,
    output wire [31:0]              m_axi_awaddr,
    output wire [7:0]               m_axi_awlen,

    // AXI write data
    output wire                     m_axi_wvalid,
    input  wire                     m_axi_wready,
    output wire [31:0]              m_axi_wdata,
    output wire [3:0]               m_axi_wstrb,
    output wire                     m_axi_wlast,

    // AXI write response
    input  wire                     m_axi_bvalid,
    output wire                     m_axi_bready,
    input  wire [1:0]               m_axi_bresp,

    // AXI read address
    output wire                     m_axi_arvalid,
    input  wire                     m_axi_arready,
    output wire [31:0]              m_axi_araddr,
    output wire [7:0]               m_axi_arlen,

    // AXI read data
    input  wire                     m_axi_rvalid,
    output wire                     m_axi_rready,
    input  wire [31:0]              m_axi_rdata,
    input  wire [1:0]               m_axi_rresp,
    input  wire                     m_axi_rlast
);

// Parameter and register declarations
localparam [2:0] DMA_IDLE       = 3'd0;
localparam [2:0] DMA_WRITE      = 3'd1;
localparam [2:0] DMA_WAIT_B     = 3'd2;
localparam [2:0] DMA_SEND_AR    = 3'd3;
localparam [2:0] DMA_WAIT_R     = 3'd4;
localparam [2:0] DMA_RESULT     = 3'd5;

reg  [2:0]  dma_state;
reg  [31:0] dma_addr_reg;
reg  [4:0]  dma_beats_reg;
reg  [4:0]  dma_wr_count;
reg  [4:0]  dma_rd_count;
reg         dma_aw_done;
reg  [7:0]  dma_error_reg;

wire [32:0] req_end_addr;
wire [12:0] req_page_end;
wire        req_beats_ok;
wire        req_alignment_ok;
wire        req_slot_ok;
wire        req_range_ok;
wire [7:0]  req_error_code;

wire        req_fire;
wire        aw_fire;
wire        w_fire;
wire        b_fire;
wire        ar_fire;
wire        r_fire;
wire        rsp_fire;
wire        dma_wr_last;
wire        dma_rd_last;

// Request validation
assign req_end_addr = {1'b0, req_addr} +
                      {26'd0, req_beats, 2'b00};

assign req_page_end = {1'b0, req_addr[11:0]} +
                      {6'd0, req_beats, 2'b00};

assign req_beats_ok = (req_beats != 5'd0) &&
                     (req_beats <= MAX_BURST_BEATS);

assign req_alignment_ok = (req_addr[1:0] == 2'b00);

assign req_slot_ok =
    ((req_addr >= `BLT_FRAME_A_BASE) &&
     (req_addr <  `BLT_FRAME_B_BASE) &&
     (req_end_addr <= {1'b0, `BLT_FRAME_B_BASE})) ||
    ((req_addr >= `BLT_FRAME_B_BASE) &&
     (req_addr <  `BLT_ASSET_BASE) &&
     (req_end_addr <= {1'b0, `BLT_ASSET_BASE})) ||
    ((req_addr >= `BLT_ASSET_BASE) &&
     (req_addr <  `BLT_GRAPHICS_END) &&
     (req_end_addr <= {1'b0, `BLT_GRAPHICS_END}));

wire req_read_extended_ok = EXTENDED_READS && !req_write &&
    ((req_addr>=32'h00001000 && req_end_addr<=33'h00400000) ||
     (req_addr>=32'h04000000 && req_end_addr<=33'h08000000));
assign req_range_ok = (req_addr[31:28] == 4'd0) &&
                      (req_slot_ok || req_read_extended_ok) &&
                      (req_page_end <= 13'd4096);

assign req_error_code =
    !req_beats_ok     ? `BLT_HWERR_GEOMETRY  :
    !req_alignment_ok ? `BLT_HWERR_ALIGNMENT :
    !req_range_ok     ? `BLT_HWERR_RANGE     :
    !ddr_ready        ? `BLT_HWERR_NOT_READY :
                        `BLT_HWERR_NONE;

// AXI channel assignments
assign req_ready = dma_rst_n && (dma_state == DMA_IDLE);

assign dma_wr_last = (dma_wr_count == dma_beats_reg - 5'd1);
assign dma_rd_last = (dma_rd_count == dma_beats_reg - 5'd1);

assign m_axi_awvalid = dma_rst_n &&
                       (dma_state == DMA_WRITE) &&
                       !dma_aw_done;
assign m_axi_awaddr  = dma_addr_reg;
assign m_axi_awlen   = {3'd0, dma_beats_reg} - 8'd1;

assign m_axi_wvalid = dma_rst_n &&
                      (dma_state == DMA_WRITE) &&
                      (dma_wr_count < dma_beats_reg) &&
                      wr_valid;
assign wr_ready    = dma_rst_n &&
                     (dma_state == DMA_WRITE) &&
                     (dma_wr_count < dma_beats_reg) &&
                     m_axi_wready;
assign m_axi_wdata = wr_data;
assign m_axi_wstrb = wr_strb;
assign m_axi_wlast = dma_wr_last;

assign m_axi_bready = dma_rst_n && (dma_state == DMA_WAIT_B);

assign m_axi_arvalid = dma_rst_n && (dma_state == DMA_SEND_AR);
assign m_axi_araddr  = dma_addr_reg;
assign m_axi_arlen   = {3'd0, dma_beats_reg} - 8'd1;

assign rd_valid = dma_rst_n &&
                  (dma_state == DMA_WAIT_R) &&
                  (dma_rd_count < dma_beats_reg) &&
                  m_axi_rvalid;
assign rd_data  = m_axi_rdata;
assign rd_last  = m_axi_rlast;
assign rd_resp  = m_axi_rresp;

assign m_axi_rready = dma_rst_n &&
                      (dma_state == DMA_WAIT_R) &&
                      ((dma_rd_count < dma_beats_reg)
                       ? rd_ready : 1'b1);

assign rsp_valid = dma_rst_n && (dma_state == DMA_RESULT);
assign rsp_error = (dma_error_reg != `BLT_HWERR_NONE);
assign rsp_code  = dma_error_reg;

assign req_fire = req_valid && req_ready;
assign aw_fire  = m_axi_awvalid && m_axi_awready;
assign w_fire   = m_axi_wvalid && m_axi_wready;
assign b_fire   = m_axi_bvalid && m_axi_bready;
assign ar_fire  = m_axi_arvalid && m_axi_arready;
assign r_fire   = m_axi_rvalid && m_axi_rready;
assign rsp_fire = rsp_valid && rsp_ready;

// Transaction state machine
always @(posedge user_clk or negedge dma_rst_n) begin
    if (!dma_rst_n) begin
        dma_state     <= DMA_IDLE;
        dma_addr_reg  <= 32'd0;
        dma_beats_reg <= 5'd0;
        dma_wr_count  <= 5'd0;
        dma_rd_count  <= 5'd0;
        dma_aw_done   <= 1'b0;
        dma_error_reg <= `BLT_HWERR_NONE;
    end else begin
        case (dma_state)
            DMA_IDLE: begin
                if (req_fire) begin
                    dma_addr_reg  <= req_addr;
                    dma_beats_reg <= req_beats;
                    dma_wr_count  <= 5'd0;
                    dma_rd_count  <= 5'd0;
                    dma_aw_done   <= 1'b0;
                    dma_error_reg <= req_error_code;

                    if (req_error_code != `BLT_HWERR_NONE)
                        dma_state <= DMA_RESULT;
                    else if (req_write)
                        dma_state <= DMA_WRITE;
                    else
                        dma_state <= DMA_SEND_AR;
                end
            end

            DMA_WRITE: begin
                if (aw_fire)
                    dma_aw_done <= 1'b1;

                if (w_fire) begin
                    dma_wr_count <= dma_wr_count + 5'd1;

                    if (wr_last != dma_wr_last &&
                        dma_error_reg == `BLT_HWERR_NONE)
                        dma_error_reg <= `BLT_HWERR_BUS;
                end

                if ((dma_aw_done || aw_fire) &&
                    ((dma_wr_count == dma_beats_reg) ||
                     (w_fire && dma_wr_last)))
                    dma_state <= DMA_WAIT_B;
            end

            DMA_WAIT_B: begin
                if (b_fire) begin
                    if (m_axi_bresp != 2'b00 &&
                        dma_error_reg == `BLT_HWERR_NONE)
                        dma_error_reg <= `BLT_HWERR_BUS;

                    dma_state <= DMA_RESULT;
                end
            end

            DMA_SEND_AR: begin
                if (ar_fire)
                    dma_state <= DMA_WAIT_R;
            end

            DMA_WAIT_R: begin
                if (r_fire) begin
                    if (dma_rd_count < dma_beats_reg)
                        dma_rd_count <= dma_rd_count + 5'd1;

                    if ((m_axi_rresp != 2'b00 ||
                         m_axi_rlast != dma_rd_last ||
                         dma_rd_count >= dma_beats_reg) &&
                        dma_error_reg == `BLT_HWERR_NONE)
                        dma_error_reg <= `BLT_HWERR_BUS;

                    if (m_axi_rlast)
                        dma_state <= DMA_RESULT;
                end
            end

            DMA_RESULT: begin
                if (rsp_fire)
                    dma_state <= DMA_IDLE;
            end

            default: begin
                dma_error_reg <= `BLT_HWERR_BUS;
            end
        endcase
    end
end

endmodule