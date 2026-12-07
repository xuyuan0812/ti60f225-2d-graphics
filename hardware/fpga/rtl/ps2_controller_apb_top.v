`timescale 1ns/1ps
// Integration candidate, NOT connected to the uploaded SoC or pin constraints.
module ps2_controller_apb_top #(parameter [15:0] BASE=16'h0200,
 parameter integer CLK_HZ=50000000,
 parameter integer HALF_CYCLES=CLK_HZ/100000,
 parameter integer SETUP_CYCLES=CLK_HZ/100000,
 parameter integer BYTE_GAP_CYCLES=CLK_HZ/50000,
 parameter integer POLL_CYCLES=CLK_HZ/20,
 parameter integer POWERUP_CYCLES=CLK_HZ/10,
 parameter integer TIMEOUT_CYCLES=CLK_HZ/100,
 parameter integer STALE_CYCLES=CLK_HZ/10,
 parameter integer ANALOG_CONFIG=1)(
 input wire clk, rst_n, ps2_dat,
 output wire ps2_cmd, ps2_att, ps2_clk,
 input wire [15:0] apb_paddr,
 input wire apb_psel, apb_penable, apb_pwrite,
 input wire [31:0] apb_pwdata,
 output wire apb_pready, apb_pslverror,
 output wire [31:0] apb_prdata,
 output wire irq
);
// Assert reset asynchronously; release into the shared clock in two stages.
(* ASYNC_REG="TRUE" *) reg [1:0] reset_release;
always @(posedge clk or negedge rst_n) begin
 if (!rst_n) reset_release <= 2'b00;
 else reset_release <= {reset_release[0],1'b1};
end
wire local_rst_n = reset_release[1];
wire [15:0] buttons, buttons_raw;
wire [7:0] rx,ry,lx,ly,mode_id;
wire packet_valid,receiver_valid,armed,busy,timeout_pulse;
wire [31:0] seq,age_cycles,error_count;
ps2_poller #(.CLK_HZ(CLK_HZ),.HALF_CYCLES(HALF_CYCLES),.SETUP_CYCLES(SETUP_CYCLES),
 .BYTE_GAP_CYCLES(BYTE_GAP_CYCLES),.POLL_CYCLES(POLL_CYCLES),.POWERUP_CYCLES(POWERUP_CYCLES),
 .TIMEOUT_CYCLES(TIMEOUT_CYCLES),.STALE_CYCLES(STALE_CYCLES),.ANALOG_CONFIG(ANALOG_CONFIG)) link(.clk(clk),.rst(!local_rst_n),.ps2_dat(ps2_dat),
 .ps2_cmd(ps2_cmd),.ps2_att(ps2_att),.ps2_clk(ps2_clk),
 .buttons_raw(buttons_raw),.buttons(buttons),.rx(rx),.ry(ry),.lx(lx),.ly(ly),.mode_id(mode_id),
 .packet_valid(packet_valid),.receiver_valid(receiver_valid),.armed(armed),
 .seq(seq),.age_cycles(age_cycles),.error_count(error_count),.busy(busy),.timeout_pulse(timeout_pulse));
ps2_controller_mmio #(.BASE(BASE)) mmio(.clk(clk),.rst_n(local_rst_n),
 .buttons(buttons),.raw_buttons(buttons_raw),.axes({ly,lx,ry,rx}),.mode(mode_id),
 .packet_valid(packet_valid),.receiver_valid(receiver_valid),.armed(armed),
 .sequence_number(seq),.age(age_cycles),.error_count(error_count),
 .apb_paddr(apb_paddr),.apb_psel(apb_psel),.apb_penable(apb_penable),.apb_pwrite(apb_pwrite),
 .apb_pwdata(apb_pwdata),.apb_pready(apb_pready),.apb_pslverror(apb_pslverror),.apb_prdata(apb_prdata),.irq(irq));
endmodule
