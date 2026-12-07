// Generator : SpinalHDL dev    git head : 4a21ab4cca95b35fbb12189077e7609e7b40dbb9
// Component : Interrupt

`timescale 1ns/1ps

module apb3_top (
  output reg display_enable,
  input [31:0] display_status, display_frames, display_underflows, display_errors,
  input      [15:0]   apb_paddr,
  input      [0:0]    apb_psel,
  input               apb_penable,
  output              apb_pready,
  input               apb_pwrite,
  input      [31:0]   apb_pwdata,
  output     [31:0]   apb_prdata,
  output              apb_pslverror,
  output              sig,
  output reg          ddr_probe_start,
  output reg          ddr_probe_burst4,
  input        [31:0] ddr_probe_status,
  input        [31:0] ddr_probe_data,
  input        [31:0] ddr_probe_data1,
  input        [31:0] ddr_probe_data2,
  input        [31:0] ddr_probe_data3,
  output reg   [31:0] ddr_probe_addr,
  output reg   [31:0] ddr_probe_wdata,
  output reg          ddr_probe_write_start,
  output reg          ddr_probe_write_burst4,
  input      [31:0]   ddr_probe_write_status,
  output reg          dma_test_start,
  output reg          dma_test_write,
  output reg   [31:0] dma_test_addr,
  output reg   [31:0] dma_test_beats,
  output reg   [31:0] dma_test_seed,
  output reg   [3:0]  dma_test_strb,
  output reg   [3:0]  dma_test_index,
  input        [31:0] dma_test_status,
  input        [31:0] dma_test_data,
  input        [7:0]  dma_test_error,
  input               clk,
  input               reset
);

  wire                factory_readErrorFlag;
  wire                factory_writeErrorFlag;
  wire                factory_askWrite;
  wire                factory_askRead;
  wire                factory_doWrite;
  wire                factory_doRead;
  reg                 _zz_sig;
  reg                 [15:0] color_reg;
  reg                 [7:0] cmd_reg;
  reg                 [31:0] rect_size_reg;
  reg                 [31:0] stride_reg;
  reg                 [31:0] src_addr_reg;
  reg                 [31:0] dst_addr_reg;
  reg                 [15:0] colorkey_reg;
  reg                 [7:0] alpha_reg;
  reg                 [31:0] irq_enable_reg;

  assign factory_readErrorFlag = 1'b0;
  assign factory_writeErrorFlag = 1'b0;
  assign apb_pready = 1'b1;
  assign apb_prdata =
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0280) ? {31'd0,display_enable} :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0284) ? display_status :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0288) ? display_frames :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h028C) ? display_underflows :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0290) ? display_errors :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0130)
        ? 32'h424C5431 :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0104)
        ? {24'h000000, cmd_reg} :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0108)
        ? src_addr_reg :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h010C)
        ? dst_addr_reg :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0110)
        ? rect_size_reg :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0114)
        ? stride_reg :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h011C)
        ? {16'h0000, colorkey_reg} :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0120)
        ? {24'h000000, alpha_reg} :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0118)
        ? {16'h0000, color_reg} :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h012C)
        ? irq_enable_reg :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0204)
        ? ddr_probe_status :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0208)
        ? ddr_probe_data :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h020C)
        ? ddr_probe_addr :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0210)
        ? ddr_probe_wdata :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0218)
        ? ddr_probe_write_status :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0220)
        ? ddr_probe_data1 :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0224)
        ? ddr_probe_data2 :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0228)
        ? ddr_probe_data3 :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0244)
        ? dma_test_status :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0248)
        ? dma_test_addr :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h024C)
        ? dma_test_beats :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0250)
        ? dma_test_seed :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0254)
        ? {28'd0, dma_test_strb} :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0258)
        ? {28'd0, dma_test_index} :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h025C)
        ? dma_test_data :
    (apb_psel[0] && !apb_pwrite && apb_paddr == 16'h0260)
        ? {24'd0, dma_test_error} :
          32'h00000000;

  assign factory_askWrite = ((apb_psel[0] && apb_penable) && apb_pwrite);
  assign factory_askRead = ((apb_psel[0] && apb_penable) && (! apb_pwrite));
  assign factory_doWrite = (((apb_psel[0] && apb_penable) && apb_pready) && apb_pwrite);
  assign factory_doRead = (((apb_psel[0] && apb_penable) && apb_pready) && (! apb_pwrite));
  assign apb_pslverror = ((factory_doWrite && factory_writeErrorFlag) || (factory_doRead && factory_readErrorFlag));
  assign sig = _zz_sig;
  always @(posedge clk) begin
    case(apb_paddr)
      32'h0 : begin
        if(factory_doWrite) begin
          _zz_sig <= apb_pwdata[0];
        end
      end
      default : begin
      end
    endcase
  end

always @(posedge clk) begin
    if (reset)
        color_reg <= 16'h0000;
    else if (factory_doWrite && apb_paddr == 16'h0118)
        color_reg <= apb_pwdata[15:0];
end

always @(posedge clk) begin
    if (reset)
        cmd_reg <= 8'h00;
    else if (factory_doWrite && apb_paddr == 16'h0104)
        cmd_reg <= apb_pwdata[7:0];
end

always @(posedge clk) begin
    if (reset) begin
        rect_size_reg <= 32'h00000000;
        stride_reg    <= 32'h00000000;
    end else begin
        if (factory_doWrite && apb_paddr == 16'h0110)
            rect_size_reg <= apb_pwdata;
        if (factory_doWrite && apb_paddr == 16'h0114)
            stride_reg <= apb_pwdata;
    end
end

always @(posedge clk) begin
    if (reset) begin
        src_addr_reg <= 32'h00000000;
        dst_addr_reg <= 32'h00000000;
    end else begin
        if (factory_doWrite && apb_paddr == 16'h0108)
            src_addr_reg <= apb_pwdata;
        if (factory_doWrite && apb_paddr == 16'h010C)
            dst_addr_reg <= apb_pwdata;
    end
end

always @(posedge clk) begin
    if (reset) begin
        colorkey_reg <= 16'h0000;
        alpha_reg    <= 8'h00;
    end else begin
        if (factory_doWrite && apb_paddr == 16'h011C)
            colorkey_reg <= apb_pwdata[15:0];
        if (factory_doWrite && apb_paddr == 16'h0120)
            alpha_reg <= apb_pwdata[7:0];
    end
end

always @(posedge clk) begin
    if (reset)
        irq_enable_reg <= 32'h00000000;
    else if (factory_doWrite && apb_paddr == 16'h012C)
        irq_enable_reg <= apb_pwdata & 32'h00000006;
end

always @(posedge clk) begin
    if (reset) begin
        ddr_probe_start  <= 1'b0;
        ddr_probe_burst4 <= 1'b0;
    end else begin
        ddr_probe_start  <= factory_doWrite &&
                            (apb_paddr == 16'h0200) &&
                            (|apb_pwdata[1:0]);
        if (factory_doWrite && apb_paddr == 16'h0200 &&
            (|apb_pwdata[1:0]))
            ddr_probe_burst4 <= apb_pwdata[1];
    end
end

always @(posedge clk) begin
    if (reset)
        ddr_probe_addr <= 32'h01000000;
    else if (factory_doWrite && apb_paddr == 16'h020C)
        ddr_probe_addr <= apb_pwdata;
end

always @(posedge clk) begin
    if (reset)
        ddr_probe_wdata <= 32'h00000000;
    else if (factory_doWrite && apb_paddr == 16'h0210)
        ddr_probe_wdata <= apb_pwdata;
end

always @(posedge clk) begin
    if (reset) begin
        ddr_probe_write_start  <= 1'b0;
        ddr_probe_write_burst4 <= 1'b0;
    end else begin
        ddr_probe_write_start  <= factory_doWrite &&
                                  (apb_paddr == 16'h0214) &&
                                  (|apb_pwdata[1:0]);
        if (factory_doWrite && apb_paddr == 16'h0214 &&
            (|apb_pwdata[1:0]))
            ddr_probe_write_burst4 <= apb_pwdata[1];
    end
end

always @(posedge clk) begin
    if (reset) begin
        dma_test_start <= 1'b0;
        dma_test_write <= 1'b0;
        dma_test_addr  <= 32'h00000000;
        dma_test_beats <= 32'd1;
        dma_test_seed  <= 32'h00000000;
        dma_test_strb  <= 4'hF;
        dma_test_index <= 4'd0;
    end else begin
        dma_test_start <= 1'b0;

        if (factory_doWrite && apb_paddr == 16'h0240 &&
            !dma_test_status[1] &&
            (apb_pwdata == 32'd1 || apb_pwdata == 32'd2)) begin
            dma_test_start <= 1'b1;
            dma_test_write <= (apb_pwdata == 32'd2);
        end

        if (factory_doWrite && apb_paddr == 16'h0248)
            dma_test_addr <= apb_pwdata;

        if (factory_doWrite && apb_paddr == 16'h024C)
            dma_test_beats <= apb_pwdata;

        if (factory_doWrite && apb_paddr == 16'h0250)
            dma_test_seed <= apb_pwdata;

        if (factory_doWrite && apb_paddr == 16'h0254)
            dma_test_strb <= apb_pwdata[3:0];

        if (factory_doWrite && apb_paddr == 16'h0258)
            dma_test_index <= apb_pwdata[3:0];
    end
end

always @(posedge clk) begin
    if (reset) display_enable <= 1'b0;
    else if (factory_doWrite && apb_paddr == 16'h0280)
        display_enable <= apb_pwdata[0];
end

endmodule
