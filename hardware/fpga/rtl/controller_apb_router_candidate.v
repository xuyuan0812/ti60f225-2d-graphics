`timescale 1ns/1ps
// Isolated glue candidate. Not instantiated in the actual board project.
// CTRL_BASE is a local APB offset, NOT a CPU address or an address allocation.
module controller_apb_router_candidate #(
    parameter [15:0] CTRL_BASE = 16'h0300
)(
    input  wire [15:0] paddr,
    input  wire        psel,
    output wire        formal_psel,
    output wire        legacy_psel,
    output wire        controller_psel,
    input  wire [31:0] formal_prdata,
    input  wire        formal_pready,
    input  wire        formal_pslverror,
    input  wire [31:0] legacy_prdata,
    input  wire        legacy_pready,
    input  wire        legacy_pslverror,
    input  wire [31:0] controller_prdata,
    input  wire        controller_pready,
    input  wire        controller_pslverror,
    output wire [31:0] prdata,
    output wire        pready,
    output wire        pslverror
);
// Only valid configurations are supported. These checks do not constitute
// an exhaustive address allocation policy: integration must approve the map.
initial begin
    if (CTRL_BASE[5:0] != 6'b0)
        $fatal(1, "CTRL_BASE must be 64-byte aligned");
    if (CTRL_BASE[15:8] == 8'h01)
        $fatal(1, "CTRL_BASE overlaps the entire reserved formal window");
    if ((CTRL_BASE == 16'h0000) ||
        (CTRL_BASE == 16'h0200) ||
        (CTRL_BASE == 16'h0240) ||
        (CTRL_BASE == 16'h0280))
        $fatal(1, "CTRL_BASE overlaps occupied actual-v2 legacy registers");
end
wire formal_hit = (paddr[15:8] == 8'h01);
wire controller_hit = (paddr[15:6] == CTRL_BASE[15:6]);
assign formal_psel = psel && formal_hit;
assign controller_psel = psel && controller_hit && !formal_hit;
assign legacy_psel = psel && !formal_hit && !controller_hit;
// Address-only response mux matches the original top when idle. Responses
// are not valid transactions while psel=0; no idle-data normalization added.
assign prdata = formal_hit ? formal_prdata :
                (controller_hit ? controller_prdata : legacy_prdata);
assign pready = formal_hit ? formal_pready :
                (controller_hit ? controller_pready : legacy_pready);
assign pslverror = formal_hit ? formal_pslverror :
                   (controller_hit ? controller_pslverror : legacy_pslverror);
endmodule
