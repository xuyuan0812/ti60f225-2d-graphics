`timescale 1ns/1ps
// Same-clock candidate APB3 slave. BASE must be 64-byte aligned and routed explicitly.
module cslm1_mmio #(parameter [15:0] BASE=16'h0200)(
 input wire clk, rst_n,
 // rst_n is configuration/session reset; runtime_reset is synchronous sysclk request.
 input wire runtime_reset, // LOGICAL revoke episode only, NOT raw runtime request
 input wire raw_runtime_request, lease_hold,
 output wire [255:0] snapshot_bundle,
 output wire snapshot_ready,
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
reg [31:0] token;
reg runtime_seen;
reg revoked_at_max;
reg previous_link_safe;
wire link_safe = receiver_valid && armed;
wire health_fall = previous_link_safe && !link_safe;
// Track RAW health even while runtime reset is held; no deferred duplicate edge.
always @(posedge clk or negedge rst_n) begin
 if (!rst_n) previous_link_safe<=0;
 else previous_link_safe<=link_safe;
end
reg [2:0] snap_flags;
reg [15:0] snap_held, snap_press, snap_release, snap_raw;
reg [31:0] snap_axes, snap_sequence, snap_age, snap_error;
reg [7:0] snap_mode;
wire safe = receiver_valid && armed && !revoked_at_max;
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
wire transfer_allowed = !runtime_reset && (lease_hold || (!health_fall && !raw_runtime_request && receiver_valid && armed));
wire write_ok = (off == 6'h00 && apb_pwdata == 1 && !lease_hold && !busy && token != 32'hffffffff) ||
 (off == 6'h04 && busy && apb_pwdata == token) ||
 (off == 6'h0c && !lease_hold && apb_pwdata[31:1] == 0);
assign apb_pready = 1'b1;
assign apb_pslverror = access && (!transfer_allowed || !selected || !aligned || (apb_pwrite && !write_ok));
wire write_fire = access && apb_pwrite && !apb_pslverror;
wire capture = write_fire && off == 0;
wire acknowledge = write_fire && off == 4;
assign irq = rst_n && !runtime_reset && !health_fall && irq_enable && (busy || (|pending_press) || (|pending_release) || pending_coalesced);
// All state changes are on the common sysclk. packet_valid is informational:
// buttons and safe are core-owned stable state, not an event pulse interface.
always @(posedge clk or negedge rst_n) begin
 if (!rst_n) begin
  held<=0; pending_press<=0; pending_release<=0; pending_coalesced<=0;
  irq_enable<=0; busy<=0; token<=0; runtime_seen<=1; revoked_at_max<=0; snap_flags<=0;
  snap_held<=0; snap_press<=0; snap_release<=0; snap_raw<=0;
  snap_axes<=32'h80808080; snap_sequence<=0; snap_age<=0; snap_error<=0; snap_mode<=0;
 end else if (runtime_reset) begin
  // CSLM1: only the coordinated logical episode advances token/clears bank.
  // Raw faults are latched by CSL1; no second raw health-fall advancement.
  // Runtime-held health transitions are already covered by that reset.
  runtime_seen<=runtime_reset;
  // Last legitimate max-token transaction remains healthy until invalidated.
  if ((!runtime_reset || !runtime_seen) && token == 32'hffffffff) revoked_at_max<=1;
  if ((!runtime_reset || !runtime_seen) && token != 32'hffffffff) token<=token+1;
  held<=0; pending_press<=0; pending_release<=0; pending_coalesced<=0;
  irq_enable<=0; busy<=0; snap_flags<=0;
  snap_held<=0; snap_press<=0; snap_release<=0; snap_raw<=0;
  snap_axes<=32'h80808080; snap_sequence<=0; snap_age<=0; snap_error<=0; snap_mode<=0;
 end else begin
  runtime_seen<=0;
  held <= next_held;
  if (write_fire && off==6'h0c) irq_enable <= apb_pwdata[0];
  if (acknowledge) begin busy<=0; snap_flags<=0; end
  if (!safe) begin
   pending_press<=0; pending_release<=0; pending_coalesced<=0;
   // Unsafe FUTURE input is discarded. Granted bank remains stable until ACK.
   if (!lease_hold) begin
    snap_held<=0; snap_press<=0; snap_release<=0; snap_flags<=0;
    snap_raw<=16'hffff; snap_axes<=32'h80808080; snap_mode<=0;
   end
  end else begin
   pending_press<=accumulated_press;
   pending_release<=accumulated_release;
   pending_coalesced<=accumulated_coalesced;
  end
  if (capture) begin
   busy<=1; token<=token+1;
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
 if (rst_n && !runtime_reset && apb_psel && !apb_pwrite && selected && aligned) begin
  case(off)
   6'h08: apb_prdata={25'b0,irq_enable,snap_flags[2],pending_coalesced,(|pending_press)||(|pending_release),busy,(lease_hold || (armed && !revoked_at_max)),(lease_hold || (receiver_valid && !revoked_at_max))};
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
   6'h3c: apb_prdata=32'h43534c4d;
   default: apb_prdata=0;
  endcase
 end
end
assign snapshot_bundle={21'b0,snap_flags,snap_mode,snap_error,snap_age,snap_sequence,snap_axes,snap_raw,snap_release,snap_press,snap_held,token};
assign snapshot_ready=busy && (snap_flags[1:0]==2'b11) && !revoked_at_max;
endmodule
