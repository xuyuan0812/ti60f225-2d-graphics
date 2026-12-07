`timescale 1ns/1ps
// Dual-clock, synchronous-read, first-word-visible FIFO. DEPTH=2**ADDR_BITS.
// Only Gray pointers cross domains; reset asserts jointly and releases locally.
module display_word_fifo #(parameter ADDR_BITS = 10)(
    input wire reset_n, input wire wr_clk, input wire wr_valid,
    output wire wr_ready, input wire [31:0] wr_data,
    output wire [ADDR_BITS:0] wr_used,
    input wire rd_clk, input wire rd_pop, output wire rd_valid,
    output reg [31:0] rd_data
);
localparam DEPTH = (1 << ADDR_BITS);
reg [31:0] mem [0:DEPTH-1];
(* async_reg = "true" *) reg [1:0] wr_reset, rd_reset;
reg [ADDR_BITS:0] wbin, rbin;
(* syn_keep = "true" *) reg [ADDR_BITS:0] wgray, rgray;
(* async_reg = "true", syn_keep = "true" *) reg [ADDR_BITS:0] rgray_w1, rgray_w2;
(* async_reg = "true", syn_keep = "true" *) reg [ADDR_BITS:0] wgray_r1, wgray_r2;
wire wr_domain_reset_n = wr_reset[1];
wire rd_domain_reset_n = rd_reset[1];
reg full, empty;
wire wpush = wr_valid && wr_ready;
wire rpop = rd_pop && rd_valid;
wire [ADDR_BITS:0] wn = wbin + wpush;
wire [ADDR_BITS:0] wg = (wn >> 1) ^ wn;
wire [ADDR_BITS:0] rn = rbin + rpop;
wire [ADDR_BITS:0] rg = (rn >> 1) ^ rn;
wire empty_next = (rg == wgray_r2);
function [ADDR_BITS:0] ungray;
    input [ADDR_BITS:0] value;
    integer k;
    begin
        ungray[ADDR_BITS] = value[ADDR_BITS];
        for (k=ADDR_BITS-1; k>=0; k=k-1)
            ungray[k] = ungray[k+1] ^ value[k];
    end
endfunction
assign wr_ready = wr_reset[1] && !full;
assign rd_valid = rd_reset[1] && !empty;
assign wr_used = wbin - ungray(rgray_w2);
always @(posedge wr_clk or negedge reset_n)
    if (!reset_n) wr_reset <= 0;
    else wr_reset <= {wr_reset[0],1'b1};
always @(posedge rd_clk or negedge reset_n)
    if (!reset_n) rd_reset <= 0;
    else rd_reset <= {rd_reset[0],1'b1};
// Use the locally released reset on pointer/synchronizer FFs. A synchronous
// reset mux on either synchronizer D pin would insert LUT logic in the chain.
always @(posedge wr_clk or negedge wr_domain_reset_n) begin
    if (!wr_domain_reset_n) begin
        wbin<=0; wgray<=0; full<=0; rgray_w1<=0; rgray_w2<=0;
    end else begin
        rgray_w1<=rgray; rgray_w2<=rgray_w1;
        wbin<=wn; wgray<=wg;
        full <= (wg == {~rgray_w2[ADDR_BITS:ADDR_BITS-1],rgray_w2[ADDR_BITS-2:0]});
    end
end
always @(posedge wr_clk)
    if (wpush) mem[wbin[ADDR_BITS-1:0]] <= wr_data;
always @(posedge rd_clk or negedge rd_domain_reset_n) begin
    if (!rd_domain_reset_n) begin
        rbin<=0; rgray<=0; empty<=1; wgray_r1<=0; wgray_r2<=0;
    end else begin
        wgray_r1<=wgray; wgray_r2<=wgray_r1;
        rbin<=rn; rgray<=rg; empty<=empty_next;
    end
end
// Preload current word, or next word on a pop. Keep RAM read free of reset.
always @(posedge rd_clk)
    if (rd_reset[1] && !empty_next) rd_data <= mem[rn[ADDR_BITS-1:0]];
endmodule
