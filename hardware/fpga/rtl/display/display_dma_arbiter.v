`timescale 1ns/1ps
// Client 0: existing test/B client; client 1: read-only display scanner.
// Round robin, one outstanding request, ownership through final rsp handshake.
module display_dma_arbiter(
    input wire clk, reset_n,
    input wire c0_req_valid, output wire c0_req_ready,
    input wire c0_req_write, input wire [31:0] c0_req_addr,
    input wire [4:0] c0_req_beats,
    input wire c0_wr_valid, output wire c0_wr_ready,
    input wire [31:0] c0_wr_data, input wire [3:0] c0_wr_strb,
    input wire c0_wr_last,
    output wire c0_rd_valid, input wire c0_rd_ready,
    output wire [31:0] c0_rd_data, output wire c0_rd_last,
    output wire [1:0] c0_rd_resp,
    output wire c0_rsp_valid, input wire c0_rsp_ready,
    output wire c0_rsp_error, output wire [7:0] c0_rsp_code,
    input wire c1_req_valid, output wire c1_req_ready,
    input wire [31:0] c1_req_addr, input wire [4:0] c1_req_beats,
    output wire c1_rd_valid, input wire c1_rd_ready,
    output wire [31:0] c1_rd_data, output wire c1_rd_last,
    output wire [1:0] c1_rd_resp,
    output wire c1_rsp_valid, input wire c1_rsp_ready,
    output wire c1_rsp_error, output wire [7:0] c1_rsp_code,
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
localparam IDLE=0, REQUEST=1, ACTIVE=2;
reg [1:0] state;
reg owner, prefer_one;
assign req_valid = reset_n && state==REQUEST && (owner ? c1_req_valid : c0_req_valid);
assign req_write = owner ? 1'b0 : c0_req_write;
assign req_addr = owner ? c1_req_addr : c0_req_addr;
assign req_beats = owner ? c1_req_beats : c0_req_beats;
assign c0_req_ready = reset_n && state==REQUEST && !owner && req_ready;
assign c1_req_ready = reset_n && state==REQUEST && owner && req_ready;
assign wr_valid = reset_n && state==ACTIVE && !owner && c0_wr_valid;
assign wr_data=c0_wr_data; assign wr_strb=c0_wr_strb; assign wr_last=c0_wr_last;
assign c0_wr_ready = reset_n && state==ACTIVE && !owner && wr_ready;
assign c0_rd_valid = reset_n && state==ACTIVE && !owner && rd_valid;
assign c1_rd_valid = reset_n && state==ACTIVE && owner && rd_valid;
assign rd_ready = reset_n && state==ACTIVE && (owner ? c1_rd_ready : c0_rd_ready);
assign c0_rd_data=rd_data; assign c1_rd_data=rd_data;
assign c0_rd_last=rd_last; assign c1_rd_last=rd_last;
assign c0_rd_resp=rd_resp; assign c1_rd_resp=rd_resp;
assign c0_rsp_valid = reset_n && state==ACTIVE && !owner && rsp_valid;
assign c1_rsp_valid = reset_n && state==ACTIVE && owner && rsp_valid;
assign rsp_ready = reset_n && state==ACTIVE && (owner ? c1_rsp_ready : c0_rsp_ready);
assign c0_rsp_error=rsp_error; assign c1_rsp_error=rsp_error;
assign c0_rsp_code=rsp_code; assign c1_rsp_code=rsp_code;
always @(posedge clk or negedge reset_n) begin
    if (!reset_n) begin state<=IDLE; owner<=0; prefer_one<=1; end
    else case (state)
        IDLE: if (c0_req_valid || c1_req_valid) begin
            owner <= c1_req_valid && (!c0_req_valid || prefer_one);
            state <= REQUEST;
        end
        REQUEST: if (req_valid && req_ready) state<=ACTIVE;
        ACTIVE: if (rsp_valid && rsp_ready) begin
            prefer_one<=!owner; state<=IDLE;
        end
        default: state<=IDLE;
    endcase
end
endmodule
