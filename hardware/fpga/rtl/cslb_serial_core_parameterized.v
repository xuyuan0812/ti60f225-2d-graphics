`timescale 1ns/1ps
// Research top only: serial source is real poller; no CPU/MMIO allocation.
module cslb_serial_core_parameterized #(
 parameter integer CLK_HZ=100000000,
 parameter integer HALF_CYCLES=CLK_HZ/100000,SETUP_CYCLES=CLK_HZ/100000,
 parameter integer BYTE_GAP_CYCLES=CLK_HZ/50000,POLL_CYCLES=CLK_HZ/20,
 parameter integer POWERUP_CYCLES=CLK_HZ/10,TIMEOUT_CYCLES=CLK_HZ/100,
 parameter integer STALE_CYCLES=CLK_HZ/10,ANALOG_CONFIG=1,parameter integer MAX_LEASE_CYCLES=12000)(
 input wire clk,rst_n,ps2_dat,raw_runtime_request,
 output wire ps2_cmd,ps2_att,ps2_clk,
 input wire acquire,release_req,quiescent_recover,external_drained,
 input wire [1:0] request_owner,
 input wire [15:0] apb_paddr,
 input wire apb_psel,apb_penable,apb_pwrite,
 input wire [31:0] apb_pwdata,
 output wire apb_pready,apb_pslverror,
 output wire [31:0] apb_prdata,
 output wire grant,denied,release_ack,runtime_apply,lease_active,fault_pending,sticky_fault,fatal,
 output wire [63:0] generation,
 output wire [255:0] leased_snapshot,
 output wire raw_unsafe,logical_revoke,
 output wire receiver_valid,armed,neutral_proven,poller_busy,
 output wire [31:0] captured_token, output wire captured_ready,
 output wire [31:0] sequence_number,error_count
);
 (* ASYNC_REG="TRUE" *) reg [1:0] reset_release;
 always @(posedge clk or negedge rst_n)
  if(!rst_n)reset_release<=0;else reset_release<={reset_release[0],1'b1};
 wire local_rst_n=reset_release[1];
 wire [15:0] buttons,raw_buttons;wire [7:0] rx,ry,lx,ly,mode;
 wire packet_valid,timeout_pulse;wire [31:0] age;
 // Same original digital/analog neutral predicate; no testbench true override.
 assign neutral_proven=receiver_valid && armed && raw_buttons==16'hffff &&
  (mode==8'h41 || (rx>=96&&rx<=160&&ry>=96&&ry<=160&&lx>=96&&lx<=160&&ly>=96&&ly<=160));
 ps2_poller #(.CLK_HZ(CLK_HZ),.HALF_CYCLES(HALF_CYCLES),.SETUP_CYCLES(SETUP_CYCLES),.BYTE_GAP_CYCLES(BYTE_GAP_CYCLES),.POLL_CYCLES(POLL_CYCLES),.POWERUP_CYCLES(POWERUP_CYCLES),.TIMEOUT_CYCLES(TIMEOUT_CYCLES),.STALE_CYCLES(STALE_CYCLES),.ANALOG_CONFIG(ANALOG_CONFIG)) link(
 .clk(clk),.rst(!local_rst_n || runtime_apply),.ps2_dat(ps2_dat),
 .ps2_cmd(ps2_cmd),.ps2_att(ps2_att),.ps2_clk(ps2_clk),.buttons_raw(raw_buttons),.buttons(buttons),
 .rx(rx),.ry(ry),.lx(lx),.ly(ly),.mode_id(mode),.packet_valid(packet_valid),
 .receiver_valid(receiver_valid),.armed(armed),.seq(sequence_number),.age_cycles(age),
 .error_count(error_count),.busy(poller_busy),.timeout_pulse(timeout_pulse));
 cslb_bank_wrapper #(.MAX_LEASE_CYCLES(MAX_LEASE_CYCLES)) bank(
 .clk(clk),.rst_n(local_rst_n),.raw_runtime_request(raw_runtime_request),
 .buttons(buttons),.raw_buttons(raw_buttons),.axes({ly,lx,ry,rx}),.mode(mode),
 .sequence_number(sequence_number),.age(age),.error_count(error_count),
 .receiver_valid(receiver_valid),.armed(armed),.packet_valid(packet_valid),
 .acquire(acquire),.release_req(release_req),.neutral_proven(neutral_proven),
 .quiescent_recover(quiescent_recover),.external_drained(external_drained),.request_owner(request_owner),
 .apb_paddr(apb_paddr),.apb_psel(apb_psel),.apb_penable(apb_penable),.apb_pwrite(apb_pwrite),
 .apb_pwdata(apb_pwdata),.apb_pready(apb_pready),.apb_pslverror(apb_pslverror),.apb_prdata(apb_prdata),
 .captured_token(captured_token),.captured_ready(captured_ready),
 .grant(grant),.denied(denied),.release_ack(release_ack),.runtime_apply(runtime_apply),
 .lease_active(lease_active),.fault_pending(fault_pending),.sticky_fault(sticky_fault),.fatal(fatal),
 .generation(generation),.leased_snapshot(leased_snapshot),.raw_unsafe(raw_unsafe),.logical_revoke(logical_revoke));
endmodule
