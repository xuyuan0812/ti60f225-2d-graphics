// Compute the existing stageB way index at its existing register boundary.
// Both hit and invalidate inputs are the stageA values which the original
// registers sample under this SAME enable. No request/response latency changes.
module dcache_way_predecode (
  input wire clk,
  input wire enable,
  input wire [7:0] hits_a,
  input wire [7:0] invalid_a,
  input wire [7:0] errors_a,
  input wire [63:0] data0, data1, data2, data3,
  input wire [63:0] data4, data5, data6, data7,
  output wire [63:0] selected,
  output wire any_hit, selected_tag_error
);
  wire [7:0] effective_a = hits_a & ~invalid_a;
  wire [2:0] index_a = {(|(effective_a & 8'hf0)),
                         (|(effective_a & 8'hcc)),
                         (|(effective_a & 8'haa))};
  // Two local drivers, one for each32-bit consumer bank.
  // Deliberately unreset, matching the original hit/invalidate registers.
  // CPU reset clears WB valid; the first advance establishes the invariant.
  (* syn_keep = "true", syn_preserve = "true" *) reg [2:0] index_lo;
  (* syn_keep = "true", syn_preserve = "true" *) reg [2:0] index_hi;
  (* syn_keep = "true", syn_preserve = "true" *) reg hit_b;
  (* syn_keep = "true", syn_preserve = "true" *) reg tag_error_b;
  assign any_hit = hit_b;
  assign selected_tag_error = tag_error_b;
  always @(posedge clk) begin
    if(enable) begin
      index_lo <= index_a;
      index_hi <= index_a;
      hit_b <= |effective_a;
      tag_error_b <= |(effective_a & errors_a);
    end
  end
  function [31:0] mux32;
    input [2:0] index;
    input [31:0] a0,a1,a2,a3,a4,a5,a6,a7;
    begin
      case(index)
        3'd0: mux32=a0; 3'd1: mux32=a1;
        3'd2: mux32=a2; 3'd3: mux32=a3;
        3'd4: mux32=a4; 3'd5: mux32=a5;
        3'd6: mux32=a6; default: mux32=a7;
      endcase
    end
  endfunction
  assign selected={mux32(index_hi,data0[63:32],data1[63:32],data2[63:32],data3[63:32],data4[63:32],data5[63:32],data6[63:32],data7[63:32]),
                   mux32(index_lo,data0[31:0],data1[31:0],data2[31:0],data3[31:0],data4[31:0],data5[31:0],data6[31:0],data7[31:0])};
endmodule
