`timescale 1ns/1ps
// NEW reset-qualified SOURCE-ONLY proposal; not compiled, integrated or deployed.
// Every accepted legal request receives DECERR; no data store or success response.
// One read plus one write transaction may be outstanding. One pre-AW W beat
// may be buffered. Reset aborts transactions: caller must reset the whole session.
module axi_a_decerr (
 input wire clk, reset_n,
 input wire [7:0] awid, input wire [31:0] awaddr,
 input wire [7:0] awlen, input wire [2:0] awsize,
 input wire [1:0] awburst, input wire awvalid, output wire awready,
 input wire [31:0] wdata, input wire [3:0] wstrb,
 input wire wlast, wvalid, output wire wready,
 output reg [7:0] bid, output wire [1:0] bresp,
 output wire bvalid, input wire bready,
 input wire [7:0] arid, input wire [31:0] araddr,
 input wire [7:0] arlen, input wire [2:0] arsize,
 input wire [1:0] arburst, input wire arvalid, output wire arready,
 output reg [7:0] rid, output wire [31:0] rdata,
 output wire [1:0] rresp, output wire rlast,
 output wire rvalid, input wire rready,
 output reg protocol_fault
);
 // FPGA initialization is a NEW required map-verified contract, not yet proven.
 reg reset_seen = 1'b0;
 reg bvalid_state, rvalid_state;
 wire service_enable = reset_seen && reset_n;
 assign bvalid = service_enable && bvalid_state;
 assign rvalid = service_enable && rvalid_state;
 reg write_active, buffered_w, buffered_last;
 reg [7:0] write_id;
 reg [8:0] write_left, read_left;
 assign awready = service_enable && !write_active && !bvalid_state;
 assign wready = service_enable && !buffered_w && !bvalid_state;
 assign arready = service_enable && !rvalid_state;
 assign bresp = 2'b11;
 assign rresp = 2'b11;
 assign rdata = 32'b0;
 assign rlast = service_enable && rvalid_state && (read_left == 9'd1);
 always @(posedge clk) begin
  if (!reset_n) begin
   reset_seen <= 1'b1;
   write_active <= 0; buffered_w <= 0; buffered_last <= 0;
   write_id <= 0; write_left <= 0; read_left <= 0;
   bid <= 0; bvalid_state <= 0; rid <= 0; rvalid_state <= 0; protocol_fault <= 0;
  end else if (reset_seen) begin
   if (bvalid_state && bready) bvalid_state <= 0;
   if (awvalid && awready) begin
    write_active <= 1; write_id <= awid;
    write_left <= {1'b0, awlen} + 9'd1;
   end
   if (wvalid && wready) begin
    buffered_w <= 1; buffered_last <= wlast;
   end
   // Never consume the buffered data until its address has been accepted.
   // WDATA/WSTRB/addresses are deliberately not used: no backing storage exists.
   if (write_active && buffered_w && !bvalid_state) begin
    buffered_w <= 0;
    if (buffered_last != (write_left == 9'd1)) protocol_fault <= 1;
    if (write_left == 9'd1) begin
     write_active <= 0; write_left <= 0; bid <= write_id; bvalid_state <= 1;
    end else write_left <= write_left - 9'd1;
   end
   if (arvalid && arready) begin
    rid <= arid; read_left <= {1'b0, arlen} + 9'd1; rvalid_state <= 1;
   end else if (rvalid_state && rready) begin
    if (read_left == 9'd1) begin rvalid_state <= 0; read_left <= 0; end
    else read_left <= read_left - 9'd1;
   end
  end
 end
endmodule
