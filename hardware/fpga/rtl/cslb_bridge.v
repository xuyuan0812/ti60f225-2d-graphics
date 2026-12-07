`timescale 1ns/1ps
// Standalone experiment address decoder. Queued command != accepted lease.
module cslb_bridge(
 input wire clk,rst_n,external_drained,
 input wire [1:0] request_owner,
 input wire [15:0] paddr,input wire psel,penable,pwrite,input wire [31:0] pwdata,
 output wire pready,pslverror,output reg [31:0] prdata,
 output wire bank_psel,input wire bank_pready,bank_error,input wire [31:0] bank_data,
 input wire [31:0] captured_token,input wire captured_ready,
 input wire grant,denied,release_ack,lease_active,fatal,raw_unsafe,fault_pending,sticky_fault,
 input wire [63:0] generation,
 output wire acquire,release_req,quiescent_recover,
 output wire pending
);
 localparam IDLE=0,QUEUED=1,WAIT_RESPONSE=2;
 localparam GRANTED=1,DENIED=2,RELEASED=3,RECOVERED=4,FAILED=5;
 reg [1:0] state;
 reg [31:0] expected_token,command_sequence;
 reg [2:0] opcode,result;
 reg done; reg [5:0] response_cycles;
 wire bank_region=paddr>=16'h0200&&paddr<16'h0240;
 wire csr_region=paddr>=16'h0280&&paddr<16'h02a0;
 wire [4:0] off=paddr[4:0];
 wire transfer=psel&&penable;
 wire owner_ok=request_owner==0;
 wire command_shape=pwdata>=1&&pwdata<=3;
 wire command_state=(pwdata==1&&!lease_active)||(pwdata==2&&lease_active&&!captured_ready)||(pwdata==3&&!lease_active);
 wire writable=(off==4&&state==IDLE&&!lease_active)||(off==8&&state==IDLE&&command_shape&&command_state&&command_sequence!=32'hffffffff&&!fatal);
 wire readable=off!=8;
 wire csr_error=!owner_ok||paddr[1:0]!=0||(pwrite?!writable:!readable);
 assign pending=state!=IDLE;
 assign bank_psel=psel&&bank_region&&!pending&&owner_ok;
 assign pready=bank_psel?bank_pready:1'b1;
 assign pslverror=transfer&&(bank_region?(pending||!owner_ok||bank_error):(!csr_region||csr_error));
 wire accept=transfer&&pready&&!pslverror;
 wire idle_bus=external_drained&&!psel;
 wire issue=state==QUEUED&&idle_bus;
 wire token_ok=captured_ready&&captured_token==expected_token;
 assign acquire=issue&&opcode==1&&token_ok;
 assign release_req=issue&&opcode==2;
 assign quiescent_recover=issue&&opcode==3;
 always @* begin
 prdata=0;
 if(bank_region)prdata=bank_data;
 else if(csr_region)case(off)
 0:prdata=32'h43534c42;
 4:prdata=expected_token;
 12:prdata=command_sequence;
 16:prdata={13'b0,result,5'b0,opcode,6'b0,done,pending};
 20:prdata={27'b0,sticky_fault,fault_pending,raw_unsafe,fatal,lease_active};
 24:prdata=generation[31:0];28:prdata=generation[63:32];
 default:prdata=0;
 endcase
 end
 always @(posedge clk or negedge rst_n)begin
 if(!rst_n)begin state<=IDLE;expected_token<=0;command_sequence<=0;opcode<=0;result<=0;done<=0;response_cycles<=0;end
 else begin
 if(accept&&csr_region&&pwrite)begin
 if(off==4)expected_token<=pwdata;
 if(off==8)begin opcode<=pwdata[2:0];command_sequence<=command_sequence+1'b1;result<=0;done<=0;state<=QUEUED;end
 end
 if(issue)begin
 response_cycles<=0;
 if(opcode==1&&!token_ok)begin result<=DENIED;done<=1;state<=IDLE;end
 else state<=WAIT_RESPONSE;
 end
 if(state==WAIT_RESPONSE)begin
 response_cycles<=response_cycles+1'b1;
 if(opcode==1&&(grant||denied))begin result<=grant&&lease_active&&!fatal?GRANTED:DENIED;done<=1;state<=IDLE;end
 else if(opcode==2&&release_ack&&!lease_active)begin result<=RELEASED;done<=1;state<=IDLE;end
 else if(opcode==3&&!lease_active&&!sticky_fault&&!fatal)begin result<=RECOVERED;done<=1;state<=IDLE;end
 else if(fatal||denied||response_cycles==31)begin result<=FAILED;done<=1;state<=IDLE;end
 end
 end
 end
endmodule
