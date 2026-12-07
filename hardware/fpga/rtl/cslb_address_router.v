`timescale 1ns/1ps
// Isolated proposed map, not a production allocation or qualified main build.
// Preserve original formal/legacy/controller routes. Lease commands must
// additionally see real platform outstanding-operation drain qualification.
module cslb_address_router(
 input wire [15:0] paddr,input wire psel,penable,
 input wire external_outstanding_drained,
 output wire formal_psel,legacy_psel,controller_psel,lease_psel,
 output wire [15:0] lease_paddr,output wire lease_whole_bus_drained,
 input wire [31:0] formal_prdata,legacy_prdata,controller_prdata,lease_prdata,
 input wire formal_pready,legacy_pready,controller_pready,lease_pready,
 input wire formal_error,legacy_error,controller_error,lease_error,
 output wire [31:0] prdata,output wire pready,pslverror
);
 wire formal_hit=paddr[15:8]==8'h01;
 wire controller_hit=paddr[15:6]==10'h00c;
 wire bank_hit=paddr>=16'h0400&&paddr<16'h0440;
 wire csr_hit=paddr>=16'h0480&&paddr<16'h04a0;
 wire lease_hit=bank_hit||csr_hit;
 wire aligned=paddr[1:0]==0;
 assign formal_psel=psel&&formal_hit;
 assign controller_psel=psel&&controller_hit&&!formal_hit;
 assign lease_psel=psel&&lease_hit&&aligned;
 assign legacy_psel=psel&&!formal_hit&&!controller_hit&&!lease_hit;
 // Full address select precedes translation. 0x4400 etc never alias 0x0400.
 assign lease_paddr=bank_hit?(16'h0200+(paddr-16'h0400)):
                    csr_hit?(16'h0280+(paddr-16'h0480)):16'hffff;
 assign lease_whole_bus_drained=external_outstanding_drained&&!psel;
 assign prdata=formal_hit?formal_prdata:controller_hit?controller_prdata:
               lease_hit?(aligned?lease_prdata:32'b0):legacy_prdata;
 assign pready=formal_hit?formal_pready:controller_hit?controller_pready:
               lease_hit?(aligned?lease_pready:1'b1):legacy_pready;
 assign pslverror=formal_hit?formal_error:controller_hit?controller_error:
                  lease_hit?(aligned?lease_error:(psel&&penable)):legacy_error;
endmodule
