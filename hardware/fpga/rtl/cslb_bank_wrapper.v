`timescale 1ns/1ps
// Track controller-bank ownership on the sideband interface.
module cslb_bank_wrapper #(parameter [15:0] BASE=16'h0200, parameter integer MAX_LEASE_CYCLES=128)(
 input wire clk,rst_n,raw_runtime_request,
 input wire [15:0] buttons,raw_buttons,
 input wire [31:0] axes,sequence_number,age,error_count,
 input wire [7:0] mode,
 input wire receiver_valid,armed,packet_valid,
 input wire acquire,release_req,neutral_proven,quiescent_recover,external_drained,
 input wire [1:0] request_owner,
 input wire [15:0] apb_paddr,
 input wire apb_psel,apb_penable,apb_pwrite,
 input wire [31:0] apb_pwdata,
 output wire apb_pready,apb_pslverror,
 output wire [31:0] apb_prdata,
 output wire grant,denied,release_ack,runtime_apply,lease_active,fault_pending,sticky_fault,fatal,
 output wire [63:0] generation,
 output wire [255:0] leased_snapshot,
 output wire [31:0] captured_token, output wire captured_ready,
 output wire raw_unsafe,logical_revoke
);
 wire [255:0] bank;
 wire ready,core_denied,mmio_error,unused_irq;
 assign captured_token=bank[31:0];assign captured_ready=ready;
 reg command_denied;
 assign raw_unsafe= !receiver_valid || !armed;
 assign logical_revoke=sticky_fault && !lease_active;
 wire bus_idle=external_drained && !apb_psel;
 wire owner_wrong=request_owner!=2'b00;
 wire blocked=owner_wrong || fatal || (!lease_active && (sticky_fault || fault_pending));
 wire transfer=apb_psel && apb_penable;
 assign apb_pslverror=transfer && (blocked || mmio_error);
 assign denied=core_denied || command_denied;
 always @(posedge clk or negedge rst_n)
  if(!rst_n)command_denied<=0;
  else command_denied<=(acquire && !ready) || (acquire && release_req);
 controller_publication_lease #(.SNAP_BITS(256),.MAX_LEASE_CYCLES(MAX_LEASE_CYCLES)) lease(
 .clk(clk),.cfg_rst_n(rst_n),.acquire(acquire && ready && !release_req),.release_req(release_req && !acquire),
 .request_owner(request_owner),.bus_idle(bus_idle),.publication_safe(!raw_unsafe),
 .raw_fault(raw_unsafe),.runtime_reset_request(raw_runtime_request),
 .neutral_proven(neutral_proven),.quiescent_recover(quiescent_recover),.publication(bank),
 .grant(grant),.denied(core_denied),.release_ack(release_ack),.runtime_apply(runtime_apply),
 .lease_active(lease_active),.fault_pending(fault_pending),.sticky_fault(sticky_fault),
 .fatal(fatal),.generation(generation),.leased_snapshot(leased_snapshot));
 cslm1_mmio #(.BASE(BASE)) mmio(
 .clk(clk),.rst_n(rst_n),.runtime_reset(logical_revoke),.raw_runtime_request(raw_runtime_request),
 .lease_hold(lease_active),.snapshot_bundle(bank),.snapshot_ready(ready),
 .buttons(buttons),.raw_buttons(raw_buttons),.axes(axes),.mode(mode),
 .receiver_valid(receiver_valid),.armed(armed),.packet_valid(packet_valid),
 .sequence_number(sequence_number),.age(age),.error_count(error_count),
 .apb_paddr(apb_paddr),.apb_psel(apb_psel && !blocked),.apb_penable(apb_penable),
 .apb_pwrite(apb_pwrite),.apb_pwdata(apb_pwdata),.apb_pready(apb_pready),
 .apb_pslverror(mmio_error),.apb_prdata(apb_prdata),.irq(unused_irq));
endmodule
