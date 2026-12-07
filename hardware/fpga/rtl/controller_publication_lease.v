`timescale 1ns/1ps
// Arbitrate controller publication leases on the sideband interface.
module controller_publication_lease #(
 parameter integer SNAP_BITS=128, parameter integer GEN_BITS=64,
 parameter integer MAX_LEASE_CYCLES=1024, parameter [1:0] OWNER_ID=0
)(
 input wire clk, cfg_rst_n,
 input wire acquire, release_req, input wire [1:0] request_owner,
 input wire bus_idle, publication_safe, raw_fault, runtime_reset_request,
 input wire neutral_proven, quiescent_recover,
 input wire [SNAP_BITS-1:0] publication,
 output reg grant, denied, release_ack, runtime_apply,
 output reg lease_active, fault_pending, sticky_fault, fatal,
 output reg [GEN_BITS-1:0] generation,
 output reg [SNAP_BITS-1:0] leased_snapshot
);
 localparam [1:0] IDLE=0, HELD=1, INVALID=2, FATAL=3;
 reg [1:0] state;
 reg raw_seen, runtime_seen, runtime_pending;
 reg [31:0] lease_cycles;
 wire fault_level=raw_fault || !publication_safe;
 wire raw_event=fault_level && !raw_seen;
 wire runtime_event=runtime_reset_request && !runtime_seen;
 wire invalidation=raw_event || runtime_event;
 wire owner_ok=request_owner==OWNER_ID;
 wire conflict=acquire && release_req;
 localparam [GEN_BITS-1:0] GEN_MAX={GEN_BITS{1'b1}};
 initial begin
  if (SNAP_BITS<1 || GEN_BITS<2 || GEN_BITS>64 || MAX_LEASE_CYCLES<1)
   $fatal(1,"invalid experimental parameters");
 end
 // Only used once the owned action/bus are quiescent, or no lease exists.
 task publish_invalidation;
 begin
  lease_active<=0;fault_pending<=0;sticky_fault<=1;
  runtime_apply<=runtime_pending || runtime_event;
  runtime_pending<=0;
  if (generation>=GEN_MAX-1'b1) begin
   generation<=GEN_MAX;state<=FATAL;fatal<=1;
  end else begin generation<=generation+1'b1;state<=INVALID;end
 end
 endtask
 always @(posedge clk or negedge cfg_rst_n) begin
  if(!cfg_rst_n) begin
   state<=INVALID;raw_seen<=0;runtime_seen<=0;runtime_pending<=0;
   grant<=0;denied<=0;release_ack<=0;runtime_apply<=0;
   lease_active<=0;fault_pending<=0;sticky_fault<=1;fatal<=0;
   generation<=0;leased_snapshot<=0;lease_cycles<=0;
  end else begin
   grant<=0;denied<=0;release_ack<=0;runtime_apply<=0;
   raw_seen<=fault_level;runtime_seen<=runtime_reset_request;
   if(runtime_event)runtime_pending<=1;
   case(state)
    IDLE:begin
     if(invalidation) begin
      // Fault wins over same-edge acquire. Outstanding traffic must drain.
      fault_pending<=1;sticky_fault<=1;state<=INVALID;
      if(bus_idle)publish_invalidation();
      if(acquire || release_req)denied<=1;
     end else if(acquire && !conflict && owner_ok && bus_idle &&
                 publication_safe && !raw_fault && !runtime_reset_request &&
                 !runtime_pending && !sticky_fault)begin
      grant<=1;lease_active<=1;state<=HELD;lease_cycles<=0;
      leased_snapshot<=publication;
     end else if(acquire || release_req)denied<=1;
    end
    HELD:begin
     if(invalidation) begin fault_pending<=1;sticky_fault<=1;end
     // Timeout does not unlock or reset a still-running consumer.
     if(lease_cycles>=MAX_LEASE_CYCLES-1)begin
      fatal<=1;sticky_fault<=1;state<=FATAL;denied<=acquire||release_req;
     end else begin
      lease_cycles<=lease_cycles+1'b1;
      if(release_req && !conflict && owner_ok && bus_idle)begin
       release_ack<=1;
       if(fault_pending || invalidation)publish_invalidation();
       else begin lease_active<=0;state<=IDLE;end
      end else if(acquire || release_req)denied<=1;
     end
    end
    INVALID:begin
     if(acquire || release_req)denied<=1;
     if(invalidation)sticky_fault<=1;
     // Fault discovered with an earlier response outstanding: publish only
     // after drain, never permit recovery to overtake epoch advancement.
     if(fault_pending && bus_idle)publish_invalidation();
     else if((runtime_pending || runtime_event) && bus_idle)begin
      runtime_apply<=1;runtime_pending<=0;
     end else if(quiescent_recover && bus_idle && publication_safe &&
                 neutral_proven && !raw_fault && !runtime_reset_request &&
                 !runtime_pending && !runtime_apply && !invalidation &&
                 !fault_pending)begin
      state<=IDLE;sticky_fault<=0;
     end
    end
    FATAL:begin
     if(acquire || release_req)denied<=1;
     // Only whole-session config reset can leave FATAL. Never forced unlock.
    end
   endcase
  end
 end
endmodule
