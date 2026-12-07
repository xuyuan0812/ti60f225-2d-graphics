`timescale 1ns/1ps
// Same-clock candidate APB3 slave. BASE must be 64-byte aligned and routed explicitly.
module ps2_controller_mmio #(parameter [15:0] BASE=16'h0200)(
 input wire clk, rst_n,
 input wire [15:0] buttons, raw_buttons,
 input wire [31:0] axes,
 input wire [7:0] mode,
 input wire receiver_valid, armed, packet_valid,
 input wire [31:0] sequence_number, age, error_count,
 input wire [15:0] apb_paddr,
 input wire apb_psel, apb_penable, apb_pwrite,
 input wire [31:0] apb_pwdata,
 output wire apb_pready, apb_pslverror,
 output reg [31:0] apb_prdata,
 output wire irq
);
initial begin if (BASE[5:0] != 0) $fatal(1, "BASE must be 64-byte aligned"); end
reg [15:0] held, pending_press, pending_release;
reg pending_coalesced, irq_enable, busy;
// Retained within one FPGA configuration session. No runtime reset clears it.
// Vendor Efinity synthesis guide p38 documents hardware FF startup at zero.
reg [31:0] token;
// synthesis translate_off
initial token = 32'b0; // Simulation-only mirror of documented hardware startup.
// synthesis translate_on
// Per-transaction permission, not a reset epoch or a bridge cancellation contract.
reg setup_seen;
reg [2:0] snap_flags;
reg [15:0] snap_held, snap_press, snap_release, snap_raw;
reg [31:0] snap_axes, snap_sequence, snap_age, snap_error;
reg [7:0] snap_mode;
wire safe = receiver_valid && armed;
wire [15:0] next_held = safe ? buttons : 16'b0;
wire [15:0] rise = safe ? (next_held & ~held) : 16'b0;
wire [15:0] fall = safe ? (~next_held & held) : 16'b0;
wire [15:0] accumulated_press = pending_press | rise;
wire [15:0] accumulated_release = pending_release | fall;
wire accumulated_coalesced = pending_coalesced || (|(pending_press & rise)) || (|(pending_release & fall));
wire selected = (apb_paddr[15:6] == BASE[15:6]);
wire [5:0] off = apb_paddr[5:0];
wire aligned = (off[1:0] == 0);
wire access = rst_n && apb_psel && apb_penable;
wire write_ok = (off == 6'h00 && apb_pwdata == 1 && !busy && token != 32'hffffffff) ||
 (off == 6'h04 && busy && apb_pwdata == token) ||
 (off == 6'h0c && apb_pwdata[31:1] == 0);
// Never wait for reset release: the actual bridge has no local-reset abort.
// Complete rejected accesses with an error, without authorizing a write.
assign apb_pready = 1'b1;
assign apb_pslverror = apb_psel && apb_penable &&
 (!rst_n || !setup_seen || !selected || !aligned || (apb_pwrite && !write_ok));
wire write_fire = access && apb_pready && apb_pwrite && !apb_pslverror;
wire capture = write_fire && off == 0;
wire acknowledge = write_fire && off == 4;
// A pre-export system-reset edge may consume an identity; never reuse it.
// Once this local reset is low, capture is false and the counter strictly holds.
always @(posedge clk) begin
 if (rst_n && capture) token <= token + 1'b1;
end
assign irq = rst_n && irq_enable && (busy || (|pending_press) || (|pending_release) || pending_coalesced);
// All state changes are on the common sysclk. packet_valid is informational:
// buttons and safe are core-owned stable state, not an event pulse interface.
always @(posedge clk or negedge rst_n) begin
 if (!rst_n) begin
  setup_seen<=0;
  held<=0; pending_press<=0; pending_release<=0; pending_coalesced<=0;
  irq_enable<=0; busy<=0; snap_flags<=0;
  snap_held<=0; snap_press<=0; snap_release<=0; snap_raw<=0;
  snap_axes<=32'h80808080; snap_sequence<=0; snap_age<=0; snap_error<=0; snap_mode<=0;
 end else begin
  // A full SETUP must be sampled while local reset is already deasserted.
  // No IDLE is required between completed transfers. Deselect discards permission.
  if (!apb_psel) setup_seen <= 0;
  else if (!apb_penable) setup_seen <= 1;
  else if (apb_pready) setup_seen <= 0;
  held <= next_held;
  if (write_fire && off==6'h0c) irq_enable <= apb_pwdata[0];
  if (acknowledge) begin busy<=0; snap_flags<=0; end
  if (!safe) begin
   pending_press<=0; pending_release<=0; pending_coalesced<=0;
   // Safety revocation may invalidate an outstanding frozen snapshot.
   snap_held<=0; snap_press<=0; snap_release<=0; snap_flags<=0;
   snap_raw<=16'hffff; snap_axes<=32'h80808080; snap_mode<=0;
  end else begin
   pending_press<=accumulated_press;
   pending_release<=accumulated_release;
   pending_coalesced<=accumulated_coalesced;
  end
  if (capture) begin
   busy<=1;
   snap_flags <= safe ? {accumulated_coalesced, 2'b11} : 3'b000;
   snap_held<=next_held;
   snap_press<=safe ? accumulated_press : 16'b0;
   snap_release<=safe ? accumulated_release : 16'b0;
   snap_raw<=safe ? raw_buttons : 16'hffff; snap_axes<=safe ? axes : 32'h80808080; snap_mode<=safe ? mode : 8'b0;
   snap_sequence<=sequence_number; snap_age<=age; snap_error<=error_count;
   pending_press<=0; pending_release<=0; pending_coalesced<=0;
  end
 end
end
always @* begin
 apb_prdata=0;
 if (rst_n && apb_psel && !apb_pwrite && selected && aligned) begin
  case(off)
   6'h08: apb_prdata={25'b0,irq_enable,snap_flags[2],pending_coalesced,(|pending_press)||(|pending_release),busy,armed,receiver_valid};
   6'h0c: apb_prdata={31'b0,irq_enable};
   6'h10: apb_prdata=token;
   6'h14: apb_prdata={29'b0,snap_flags};
   6'h18: apb_prdata={16'b0,snap_held};
   6'h1c: apb_prdata={16'b0,snap_press};
   6'h20: apb_prdata={16'b0,snap_release};
   6'h24: apb_prdata={16'b0,snap_raw};
   6'h28: apb_prdata=snap_axes;
   6'h2c: apb_prdata={24'b0,snap_mode};
   6'h30: apb_prdata=snap_sequence;
   6'h34: apb_prdata=snap_age;
   6'h38: apb_prdata=snap_error;
   6'h3c: apb_prdata=32'h50533201;
   default: apb_prdata=0;
  endcase
 end
end
endmodule
