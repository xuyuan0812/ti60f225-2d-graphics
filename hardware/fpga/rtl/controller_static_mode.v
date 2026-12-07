`timescale 1ns/1ps
// Static elaboration-only selection. Never a runtime ownership switch.
module controller_static_mode #(parameter integer MODE=0,
 parameter integer CLK_HZ=100000000,
 parameter integer HALF_CYCLES=CLK_HZ/100000,SETUP_CYCLES=CLK_HZ/100000,
 parameter integer BYTE_GAP_CYCLES=CLK_HZ/50000,POLL_CYCLES=CLK_HZ/20,
 parameter integer POWERUP_CYCLES=CLK_HZ/10,TIMEOUT_CYCLES=CLK_HZ/100,
 parameter integer STALE_CYCLES=CLK_HZ/10,ANALOG_CONFIG=1,parameter integer MAX_LEASE_CYCLES=12000)(
 input wire clk,rst_n,ps2_dat,raw_runtime_request,external_drained,
 input wire [1:0] request_owner,
 output wire ps2_cmd,ps2_att,ps2_clk,
 input wire [15:0] apb_paddr,input wire apb_psel,apb_penable,apb_pwrite,input wire [31:0] apb_pwdata,
 input wire [31:0] formal_data,legacy_data,input wire formal_ready,formal_error,legacy_ready,legacy_error,
 output wire formal_sel,legacy_sel,output wire [31:0] apb_prdata,output wire apb_pready,apb_pslverror,irq,
 output wire grant,denied,release_ack,runtime_apply,lease_active,fault_pending,sticky_fault,fatal,pending,
 output wire [63:0] generation,output wire [255:0] leased_snapshot,
 output wire raw_unsafe,logical_revoke,receiver_valid,armed,neutral_proven,poller_busy,captured_ready,
 output wire [31:0] sequence_number,error_count,captured_token,
 output wire whole_drained);
 initial if(MODE!=0&&MODE!=1)$fatal(1,"MODE must be0 or1; no hot switch");
 generate if(MODE==0)begin:g_legacy
 wire oldsel,ready,error;wire[31:0]data;
 controller_apb_router_candidate #(.CTRL_BASE(16'h0300)) router(
 .paddr(apb_paddr),.psel(apb_psel),.formal_psel(formal_sel),.legacy_psel(legacy_sel),.controller_psel(oldsel),
 .formal_prdata(formal_data),.formal_pready(formal_ready),.formal_pslverror(formal_error),
 .legacy_prdata(legacy_data),.legacy_pready(legacy_ready),.legacy_pslverror(legacy_error),
 .controller_prdata(data),.controller_pready(ready),.controller_pslverror(error),
 .prdata(apb_prdata),.pready(apb_pready),.pslverror(apb_pslverror));
 ps2_controller_apb_top #(.BASE(16'h0300),.CLK_HZ(CLK_HZ),.HALF_CYCLES(HALF_CYCLES),.SETUP_CYCLES(SETUP_CYCLES),.BYTE_GAP_CYCLES(BYTE_GAP_CYCLES),.POLL_CYCLES(POLL_CYCLES),.POWERUP_CYCLES(POWERUP_CYCLES),.TIMEOUT_CYCLES(TIMEOUT_CYCLES),.STALE_CYCLES(STALE_CYCLES),.ANALOG_CONFIG(ANALOG_CONFIG)) controller(
 .clk(clk),.rst_n(rst_n),.ps2_dat(ps2_dat),.ps2_cmd(ps2_cmd),.ps2_att(ps2_att),.ps2_clk(ps2_clk),
 .apb_paddr(apb_paddr),.apb_psel(oldsel),.apb_penable(apb_penable),.apb_pwrite(apb_pwrite),.apb_pwdata(apb_pwdata),
 .apb_pready(ready),.apb_pslverror(error),.apb_prdata(data),.irq(irq));
 assign {grant,denied,release_ack,runtime_apply,lease_active,fault_pending,sticky_fault,fatal,pending}=0;
 assign generation=0;assign leased_snapshot=0;
 assign {raw_unsafe,logical_revoke,receiver_valid,armed,neutral_proven,poller_busy,captured_ready}=0;
 assign sequence_number=0;assign error_count=0;assign captured_token=0;
 assign whole_drained=external_drained&&!apb_psel;
 end else begin:g_lease
 wire oldsel,lease_sel,lease_ready,lease_error,bank_psel,bank_ready,bank_error;
 wire [15:0]lease_addr;wire[31:0]lease_data,bank_data;
 wire acquire,release_req,quiescent_recover;
 cslb_address_router router(.paddr(apb_paddr),.psel(apb_psel),.penable(apb_penable),.external_outstanding_drained(external_drained),
 .formal_psel(formal_sel),.legacy_psel(legacy_sel),.controller_psel(oldsel),.lease_psel(lease_sel),.lease_paddr(lease_addr),.lease_whole_bus_drained(whole_drained),
 .formal_prdata(formal_data),.legacy_prdata(legacy_data),.controller_prdata(32'b0),.lease_prdata(lease_data),
 .formal_pready(formal_ready),.legacy_pready(legacy_ready),.controller_pready(1'b1),.lease_pready(lease_ready),
 .formal_error(formal_error),.legacy_error(legacy_error),.controller_error(oldsel&&apb_penable),.lease_error(lease_error),
 .prdata(apb_prdata),.pready(apb_pready),.pslverror(apb_pslverror));
 cslb_bridge bridge(.clk(clk),.rst_n(rst_n),.external_drained(whole_drained),.request_owner(request_owner),
 .paddr(lease_addr),.psel(lease_sel),.penable(apb_penable),.pwrite(apb_pwrite),.pwdata(apb_pwdata),
 .pready(lease_ready),.pslverror(lease_error),.prdata(lease_data),.bank_psel(bank_psel),.bank_pready(bank_ready),.bank_error(bank_error),.bank_data(bank_data),
 .captured_token(captured_token),.captured_ready(captured_ready),.grant(grant),.denied(denied),.release_ack(release_ack),.lease_active(lease_active),.fatal(fatal),
 .raw_unsafe(raw_unsafe),.fault_pending(fault_pending),.sticky_fault(sticky_fault),.generation(generation),.acquire(acquire),.release_req(release_req),.quiescent_recover(quiescent_recover),.pending(pending));
 cslb_serial_core_parameterized #(.CLK_HZ(CLK_HZ),.HALF_CYCLES(HALF_CYCLES),.SETUP_CYCLES(SETUP_CYCLES),.BYTE_GAP_CYCLES(BYTE_GAP_CYCLES),.POLL_CYCLES(POLL_CYCLES),.POWERUP_CYCLES(POWERUP_CYCLES),.TIMEOUT_CYCLES(TIMEOUT_CYCLES),.STALE_CYCLES(STALE_CYCLES),.ANALOG_CONFIG(ANALOG_CONFIG),.MAX_LEASE_CYCLES(MAX_LEASE_CYCLES)) controller(
 .clk(clk),.rst_n(rst_n),.ps2_dat(ps2_dat),.raw_runtime_request(raw_runtime_request),
 .ps2_cmd(ps2_cmd),.ps2_att(ps2_att),.ps2_clk(ps2_clk),.acquire(acquire),.release_req(release_req),.quiescent_recover(quiescent_recover),
 .external_drained(whole_drained),.request_owner(request_owner),.apb_paddr(lease_addr),.apb_psel(bank_psel),.apb_penable(apb_penable),.apb_pwrite(apb_pwrite),.apb_pwdata(apb_pwdata),
 .apb_pready(bank_ready),.apb_pslverror(bank_error),.apb_prdata(bank_data),.grant(grant),.denied(denied),.release_ack(release_ack),
 .runtime_apply(runtime_apply),.lease_active(lease_active),.fault_pending(fault_pending),.sticky_fault(sticky_fault),.fatal(fatal),.generation(generation),.leased_snapshot(leased_snapshot),
 .raw_unsafe(raw_unsafe),.logical_revoke(logical_revoke),.receiver_valid(receiver_valid),.armed(armed),.neutral_proven(neutral_proven),.poller_busy(poller_busy),
 .captured_token(captured_token),.captured_ready(captured_ready),.sequence_number(sequence_number),.error_count(error_count));
 assign irq=0;
 end endgenerate
endmodule
