//***************************************************************/
//
// Moudel Name    : ddr3_example_top.v
// Version        : 1.1
// Date Created   : 2023-02-23 10:37:59
// Last Modified  : 2023-02-24 15:27:41
// Abstract       : ---
//
//***************************************************************/
//Modification History
//1.initial
//***************************************************************/
`include "ddr3_controller/ddr3_parameter.vh"

`define Efinity_Debug
`timescale 1ps/1ps
// `define SOFT_JTAG

module ddr3_example_top #
(
parameter integer               CONTROLLER_MODE    = 0,       // elaboration only; default legacy
parameter                       RANK_RATIO         = 1,       // # of unique CS outputs per rank
parameter                       CK_RATIO           = `CK_RATIO, 
parameter                       ASYN_AXI_CLK       = `ASYN_AXI_CLK, 
parameter                       RANKS              = `RANKS,
parameter                       CK_WIDTH           = `CK_WIDTH,       // # of CK/CK# outputs to memory   
parameter                       CKE_WIDTH          = `CKE_WIDTH,       // # of cke outputs
parameter                       CS_WIDTH           = `CS_WIDTH,       // # of unique CS outputs
parameter                       BANK_WIDTH         = `BANK_WIDTH,       // # of bank bits
parameter                       ROW_WIDTH          = `ROW_WIDTH,       // DRAM address bus width
parameter                       COL_WIDTH          = `COL_WIDTH,      // column address width
parameter                       DM_WIDTH           = `DM_WIDTH,       // # of DM (data mask)
parameter                       DQS_WIDTH          = `DQS_WIDTH,       // # of DQS (strobe)
parameter                       DQ_WIDTH           = `DQ_WIDTH,      // # of DQ (data)
parameter                       ODT_WIDTH          = `ODT_WIDTH,
parameter                       DQ_CNT_WIDTH       = `DQ_CNT_WIDTH,       // = ceil(log2(DQ_WIDTH))
parameter                       DQS_CNT_WIDTH      = `DQS_CNT_WIDTH,       // = ceil(log2(DQS_WIDTH))  
parameter                       DRAM_WIDTH         = `DRAM_WIDTH,       // # of DQ per DQS   
parameter                       DATA_WIDTH         = `DATA_WIDTH,
parameter                       ADDR_WIDTH         = `ADDR_WIDTH,    
parameter                       AXI_ID_WIDTH       = `AXI_ID_WIDTH,
parameter                       AXI_ADDR_WIDTH     = `AXI_ADDR_WIDTH,
parameter                       AXI_DATA_WIDTH     = `AXI_DATA_WIDTH
)
(

   // Logic-only controller candidate. Physical pins intentionally unassigned.
   input                              ps2_dat,
   output                             ps2_cmd, ps2_att, ps2_clk,

   // Clock and reset ports
   input                              cpu_clk,      // CPU only @125MHz; peripherals/DDR/GPU stay100MHz
   input                              axi_clk,      
   input                              core_clk,     // CORE CLK @ 100MHz
   input                              sdram_clk,    // SDRAM CK @ 400MHz
   input                              rx_cal_clk,   // SDRAM CK @ 400MHz
   input                              tx_cal_clk,   // SDRAM CK @ 400MHz
   input                              tx_cal_clk_90edge,   // SDRAM CK @ 400MHz
   input                              pll_locked,
   input                              user_pll_locked,
  //  input                              peripheralClk,
   //&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&
   output  wire                       system_uart_0_io_txd,
   input                              system_uart_0_io_rxd,   
   input  [3:0]                       soc_gpio_IN,
   output [3:0]                       soc_gpio_OUT,
   output [3:0]                       soc_gpio_OE,
    // debug core ports
`ifdef  Efinity_Debug  //&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&& 
`ifdef SOFT_JTAG
  input                               io_jtag_tms,
  input                               io_jtag_tdi,
  output  wire                        io_jtag_tdo,
  input                               io_jtag_tck,
`else
  input                               jtag_inst1_CAPTURE ,
  input                               jtag_inst1_DRCK    ,
  input                               jtag_inst1_RESET   ,
  input                               jtag_inst1_RUNTEST ,
  input                               jtag_inst1_SEL     ,
  input                               jtag_inst1_SHIFT   ,
  input                               jtag_inst1_TCK     ,
  input                               jtag_inst1_TDI     ,
  input                               jtag_inst1_TMS     ,
  input                               jtag_inst1_UPDATE  ,
  output                              jtag_inst1_TDO     ,
`endif 

`endif  //&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&&
   // PLL status flags  
   output [2:0]                       pll_shift,  
   output [4:0]                       pll_shift_sel,
   output                             pll_shift_ena,  
   // memory interface ports
   output                             ddr_ck_hi,
   output                             ddr_ck_lo,
   output                             ddr_reset_n,
   output [CKE_WIDTH-1:0]             ddr_cke,     
   output [ROW_WIDTH-1:0]             ddr_addr,
   output [BANK_WIDTH-1:0]            ddr_ba,
   output                             ddr_cas_n,

   output [CS_WIDTH*RANK_RATIO-1:0]   ddr_cs_n,
   output                             ddr_ras_n,
   output                             ddr_we_n,
   
   input  [DQS_WIDTH-1:0]             ddr_dqs_in_hi,
   input  [DQS_WIDTH-1:0]             ddr_dqs_in_lo,
   input  [DQ_WIDTH-1:0]              ddr_dq_in_hi,
   input  [DQ_WIDTH-1:0]              ddr_dq_in_lo,
   
   output [DQS_WIDTH-1:0]             ddr_dqs_oe,
   output [DQS_WIDTH-1:0]             ddr_dqs_oe_n,
   output [DQ_WIDTH-1:0]              ddr_dq_oe,  
   output [DQS_WIDTH-1:0]             ddr_dqs_out_hi,
   output [DQS_WIDTH-1:0]             ddr_dqs_out_lo,
   output [DQ_WIDTH-1:0]              ddr_dq_out_hi,
   output [DQ_WIDTH-1:0]              ddr_dq_out_lo,
   output [DM_WIDTH-1:0]              ddr_dm_hi,
   output [DM_WIDTH-1:0]              ddr_dm_lo,
   output [ODT_WIDTH-1:0]             ddr_odt,

   input                              system_spi_0_io_data_0_IN,
   input                              system_spi_0_io_data_1_IN,
   output                             system_spi_0_io_ss,
   output                             system_spi_0_io_sclk_write,
   output                             system_spi_0_io_data_0_OUT,
   output                             system_spi_0_io_data_0_OE,
   output                             system_spi_0_io_data_1_OUT,
   output                             system_spi_0_io_data_1_OE,

   // HDMI color bar
   input                              hdmi_tx_locked,
   input                              hdmi_tx_slow_clk,

   output [9:0]                       tmds_data0_o,
   output [9:0]                       tmds_data1_o,
   output [9:0]                       tmds_data2_o,
   output [9:0]                       tmds_clk_o,

   output                             tmds_data0_TX_OE,
   output                             tmds_data1_TX_OE,
   output                             tmds_data2_TX_OE,
   output                             tmds_clk_TX_OE,
   output                             tmds_data0_TX_RST,
   output                             tmds_data1_TX_RST,
   output                             tmds_data2_TX_RST,
   output                             tmds_clk_TX_RST

   );

      
//Parameter Define
parameter FREQ = 200;			// default is 100 MHz.  Redefine as needed.
`ifndef SIM
    localparam CNT_INIT = 1.5*FREQ*1000;
`else
    localparam CNT_INIT = 10;
`endif    
  localparam   AIW               = AXI_ID_WIDTH      ;
  localparam   ADW               = AXI_DATA_WIDTH    ;
  localparam   ABN               = AXI_DATA_WIDTH/8   ;
  /////////////////////////////////////////////////////////
  // Wire declarations
  reg  [19:0]                       cnt;    
  wire                              clk;
  wire                              rst;
  wire                              mmcm_locked;
  reg                               aresetn;
  wire                              app_sr_active;
  wire                              app_ref_ack;
  wire                              app_zq_ack;

  wire                              cal_done;

  // Slave Interface Write Address Ports
  wire [AXI_ID_WIDTH-1:0]           s_axi_awid;
  wire [AXI_ADDR_WIDTH-1:0]         s_axi_awaddr;
  wire [7:0]                        s_axi_awlen;
  wire [2:0]                        s_axi_awsize;
  wire [1:0]                        s_axi_awburst;
  wire [0:0]                        s_axi_awlock;
  wire [3:0]                        s_axi_awcache;
  wire [2:0]                        s_axi_awprot;
  wire                              s_axi_awvalid;
  wire                              s_axi_awready;
   // Slave Interface Write Data Ports
  wire [AXI_DATA_WIDTH-1:0]         s_axi_wdata;
  wire [(AXI_DATA_WIDTH/8)-1:0]     s_axi_wstrb;
  wire                              s_axi_wlast;
  wire                              s_axi_wvalid;
  wire                              s_axi_wready;
   // Slave Interface Write Response Ports
  wire                              s_axi_bready;
  wire [AXI_ID_WIDTH-1:0]           s_axi_bid;
  wire [1:0]                        s_axi_bresp;
  wire                              s_axi_bvalid;
   // Slave Interface Read Address Ports
  wire [AXI_ID_WIDTH-1:0]           s_axi_arid;
  wire [AXI_ADDR_WIDTH-1:0]         s_axi_araddr;
  wire [7:0]                        s_axi_arlen;
  wire [2:0]                        s_axi_arsize;
  wire [1:0]                        s_axi_arburst;
  wire [0:0]                        s_axi_arlock;
  wire [3:0]                        s_axi_arcache;
  wire [2:0]                        s_axi_arprot;
  wire                              s_axi_arvalid;
  wire                              s_axi_arready;
   // Slave Interface Read Data Ports
  wire                              s_axi_rready;
  wire [AXI_ID_WIDTH-1:0]           s_axi_rid;
  wire [AXI_DATA_WIDTH-1:0]         s_axi_rdata;
  wire [1:0]                        s_axi_rresp;
  wire                              s_axi_rlast;
  wire                              s_axi_rvalid;


//***************************************************************************
  wire [2:0]                        vio_pll_shift;  
  wire [4:0]                        vio_pll_shift_sel;
  wire                              vio_pll_shift_ena; 
  wire                              pos_pll_shift_ena; 
  wire [2:0]                        phy_pll_shift;  
  wire [4:0]                        phy_pll_shift_sel;
  wire                              phy_pll_shift_ena; 
  wire                              ddr_reset; 
  wire                              sys_rst;
  wire  [2:0]                       phy_wr_pll_shift;
  wire                              idelay_ld       ;
  wire                              mpr_rdlvl_dly   ;
  wire  [7:0]                       wrlvl_dq_check  ;
  wire  [7:0]                       rd_level_dqs_check;  
  wire  [2:0]                       rdlvl_shift;  
  wire  [2:0]                       wrlvl_shift;  
  wire  [15:0]                      debug_fifo;  
  wire  [15:0]                      overflow_fifo;  
  wire  [6:0]                       init_cur_state;  
  wire  [35:0]                      ddr_debug_port;  
  wire                              app_rdy;  
  wire                              user_clk;  
  reg                               ddr_rstn;  
  wire                              ddr_master_reset;
  wire                              ddr_test_ready;
  wire                                phy_rddata_valid;
  wire [2*CK_RATIO*DQ_WIDTH-1:0]      phy_rd_data;
  wire [2*CK_RATIO*DATA_WIDTH-1:0]    app_rd_data_to_axi; 
  wire                                app_rd_data_end;
  wire                                app_rd_data_valid;
  wire [2*CK_RATIO*DQ_WIDTH-1:0]      rd_data;          
  wire                                rd_data_en;            
  wire                                rd_data_end;   
   
  assign ddr_test_ready = cal_done && !ddr_master_reset;
// Start of User Design top instance
//***************************************************************************
// The User design is instantiated below. The memory interface ports are
// connected to the top-level and the application interface ports are
// connected to the traffic generator module. This provides a reference
// for connecting the memory controller to system.
//***************************************************************************
always @(posedge user_clk or negedge sys_rst) begin
	if (!sys_rst)
		cnt <= 0;
    else if (cnt != CNT_INIT) 
        cnt <= cnt + 20'd1;
	else 
        cnt <= cnt;
end
// Register the terminal decode before the DDR-domain reset chains.
// Release is one user_clk cycle later; assertion still follows sys_rst.
always @(posedge user_clk or negedge sys_rst) begin
    if (!sys_rst)
        ddr_rstn <= 1'b0;
    else
        ddr_rstn <= (cnt == CNT_INIT);
end


generate
if (ASYN_AXI_CLK) begin
assign user_clk = axi_clk;

end else begin
assign user_clk = core_clk;
end
endgenerate
//***************************************************************************
// The traffic generation module instantiated below drives traffic (patterns)
// on the application interface of the memory controller
//***************************************************************************
//***************************************************************************

assign sys_rst       = pll_locked & user_pll_locked;

//***************************************************************************
ddr3_top                 u_ddr3_top
      (
      
    .axi_clk                (user_clk             ),
    .core_clk               (core_clk            ),
    .sdram_clk              (sdram_clk           ),  
    .rx_cal_clk             (rx_cal_clk          ),
    .tx_cal_clk             (tx_cal_clk          ),
    .tx_cal_clk_90edge      (tx_cal_clk_90edge   ),
    .rstn                   (ddr_rstn            ),      
    .pll_shift              (pll_shift           ),
    .pll_shift_sel          (pll_shift_sel       ),
    .pll_shift_ena          (pll_shift_ena       ), 
///////////////DDR BUS
    .ddr_ck_hi              (ddr_ck_hi           ),
    .ddr_ck_lo              (ddr_ck_lo           ),
    .ddr_cke                (ddr_cke             ),    
    .ddr_reset_n            (ddr_reset_n         ),
    .ddr_cs_n               (ddr_cs_n            ),
    .ddr_ras_n              (ddr_ras_n           ),
    .ddr_cas_n              (ddr_cas_n           ),
    .ddr_we_n               (ddr_we_n            ),     
    .ddr_addr               (ddr_addr            ),
    .ddr_ba                 (ddr_ba              ),

    .ddr_dqs_oe             (ddr_dqs_oe          ),
    .ddr_dqs_oe_n           (ddr_dqs_oe_n        ),
    .ddr_dq_oe              (ddr_dq_oe           ),
    .ddr_dqs_in_hi          (ddr_dqs_in_hi       ),
    .ddr_dqs_in_lo          (ddr_dqs_in_lo       ),
    .ddr_dq_in_hi           (ddr_dq_in_hi        ),
    .ddr_dq_in_lo           (ddr_dq_in_lo        ),

    .ddr_dqs_out_hi         (ddr_dqs_out_hi      ),
    .ddr_dqs_out_lo         (ddr_dqs_out_lo      ),
    .ddr_dq_out_hi          (ddr_dq_out_hi       ),
    .ddr_dq_out_lo          (ddr_dq_out_lo       ),
    
    .ddr_dm_hi              (ddr_dm_hi           ),
    .ddr_dm_lo              (ddr_dm_lo           ),
    .ddr_odt                (ddr_odt             ),

// Application interface ports
       .app_sr_req                     (1'b0),
       .app_ref_req                    (1'b0),
       .app_zq_req                     (1'b0),
       .app_sr_active                  (app_sr_active),
       .app_ref_ack                    (app_ref_ack),
       .app_zq_ack                     (app_zq_ack),

// Slave Interface Write Address Ports
       .s_axi_awid                     (s_axi_awid        ),
       .s_axi_awaddr                   (s_axi_awaddr      ),
       .s_axi_awlen                    (s_axi_awlen       ),
       .s_axi_awsize                   (s_axi_awsize      ),
       .s_axi_awburst                  (s_axi_awburst     ),
       .s_axi_awlock                   (s_axi_awlock      ),
       .s_axi_awcache                  (s_axi_awcache     ),
       .s_axi_awprot                   (s_axi_awprot      ),
       .s_axi_awqos                    (4'h0              ),
       .s_axi_awvalid                  (s_axi_awvalid     ),
       .s_axi_awready                  (s_axi_awready     ),
// Slave Interface Write Data Ports
       .s_axi_wdata                    (s_axi_wdata       ),
       .s_axi_wstrb                    (s_axi_wstrb       ),
       .s_axi_wlast                    (s_axi_wlast       ),
       .s_axi_wvalid                   (s_axi_wvalid      ),
       .s_axi_wready                   (s_axi_wready      ),
// Slave Interface Write Response Ports
       .s_axi_bid                      (s_axi_bid         ),
       .s_axi_bresp                    (s_axi_bresp       ),
       .s_axi_bvalid                   (s_axi_bvalid      ),
       .s_axi_bready                   (s_axi_bready      ),
// Slave Interface Read Address Ports
       .s_axi_arid                     (s_axi_arid        ),
       .s_axi_araddr                   (s_axi_araddr      ),
       .s_axi_arlen                    (s_axi_arlen       ),
       .s_axi_arsize                   (s_axi_arsize      ),
       .s_axi_arburst                  (s_axi_arburst     ),
       .s_axi_arlock                   (s_axi_arlock      ),
       .s_axi_arcache                  (s_axi_arcache     ),
       .s_axi_arprot                   (s_axi_arprot      ),
       .s_axi_arqos                    (4'h0              ),
       .s_axi_arvalid                  (s_axi_arvalid     ),
       .s_axi_arready                  (s_axi_arready     ),
// Slave Interface Read Data Ports
       .s_axi_rid                      (s_axi_rid         ),
       .s_axi_rdata                    (s_axi_rdata       ),
       .s_axi_rresp                    (s_axi_rresp       ),
       .s_axi_rlast                    (s_axi_rlast       ),
       .s_axi_rvalid                   (s_axi_rvalid      ),
       .s_axi_rready                   (s_axi_rready      ),
//DEBUG       
       .wrlvl_dq_check                 (wrlvl_dq_check    ) ,
       .rd_level_dqs_check             (rd_level_dqs_check) ,
       .rdlvl_shift                    (rdlvl_shift) ,
       .wrlvl_shift                    (wrlvl_shift) ,
       .init_cur_state                 (init_cur_state    ) ,
       .idelay_ld                      (idelay_ld         ) ,
       .mpr_rdlvl_dly                  (mpr_rdlvl_dly     ) ,
       .ddr_debug_port                 (ddr_debug_port    ) ,
       .cal_done                       (cal_done          ) 
       );
// End of User Design top instance

//***************************************************************************


//***************************************************************************
wire [15:0] apb_paddr;
wire        apb_psel;
wire        apb_penable;
wire        apb_pready;
wire        apb_pwrite;
wire [31:0] apb_pwdata;
wire [31:0] apb_prdata;
wire        apb_pslverror;
wire        sig;
wire        ddr_probe_start;
wire        ddr_probe_burst4;
wire [31:0] ddr_probe_addr;
wire        probe_write_start;
wire        probe_write_burst4;
wire [31:0] probe_write_data;
wire [31:0] probe_write_status;
wire        probe_ar_valid;
wire        probe_ar_ready;
wire [31:0] probe_ar_addr;
wire        probe_r_valid;
wire        probe_r_ready;
wire [31:0] probe_r_data;
wire [1:0]  probe_r_resp;
wire        probe_r_last;

// DMA test APB controls
wire        dma_test_start;
wire        dma_test_write;
wire [31:0] dma_test_addr;
wire [31:0] dma_test_beats;
wire [31:0] dma_test_seed;
wire [3:0]  dma_test_strb;
wire [3:0]  dma_test_index;
wire [31:0] dma_test_status;
wire [31:0] dma_test_data;
wire [7:0]  dma_test_error;

// DMA test adapter to AXI engine
wire        dma_req_valid;
wire        dma_req_ready;
wire        dma_req_write;
wire [31:0] dma_req_addr;
wire [4:0]  dma_req_beats;

wire        dma_wr_valid;
wire        dma_wr_ready;
wire [31:0] dma_wr_data;
wire [3:0]  dma_wr_strb;
wire        dma_wr_last;

wire        dma_rd_valid;
wire        dma_rd_ready;
wire [31:0] dma_rd_data;
wire        dma_rd_last;
wire [1:0]  dma_rd_resp;

wire        dma_rsp_valid;
wire        dma_rsp_ready;
wire        dma_rsp_error;
wire [7:0]  dma_rsp_code;

// DMA engine to SoC DDR master
wire        dma_axi_awvalid;
wire        dma_axi_awready;
wire [31:0] dma_axi_awaddr;
wire [7:0]  dma_axi_awlen;

wire        dma_axi_wvalid;
wire        dma_axi_wready;
wire [31:0] dma_axi_wdata;
wire [3:0]  dma_axi_wstrb;
wire        dma_axi_wlast;

wire        dma_axi_bvalid;
wire        dma_axi_bready;
wire [1:0]  dma_axi_bresp;

wire        dma_axi_arvalid;
wire        dma_axi_arready;
wire [31:0] dma_axi_araddr;
wire [7:0]  dma_axi_arlen;

wire        dma_axi_rvalid;
wire        dma_axi_rready;
wire [31:0] dma_axi_rdata;
wire [1:0]  dma_axi_rresp;
wire        dma_axi_rlast;

// Shared DMA reset and burst configuration
localparam DMA_MAX_BURST_BEATS = 16;

localparam USE_DMA_TEST = 1'b1;

// Display client and shared executor signals
wire engine_req_valid;
wire engine_req_ready;
wire engine_req_write;
wire [31:0] engine_req_addr;
wire [4:0] engine_req_beats;
wire engine_wr_valid;
wire engine_wr_ready;
wire [31:0] engine_wr_data;
wire [3:0] engine_wr_strb;
wire engine_wr_last;
wire engine_rd_valid;
wire engine_rd_ready;
wire [31:0] engine_rd_data;
wire engine_rd_last;
wire [1:0] engine_rd_resp;
wire engine_rsp_valid;
wire engine_rsp_ready;
wire engine_rsp_error;
wire [7:0] engine_rsp_code;
wire scan_req_valid;
wire scan_req_ready;
wire [31:0] scan_req_addr;
wire [4:0] scan_req_beats;
wire scan_rd_valid;
wire scan_rd_ready;
wire [31:0] scan_rd_data;
wire scan_rd_last;
wire [1:0] scan_rd_resp;
wire scan_rsp_valid;
wire scan_rsp_ready;
wire scan_rsp_error;
wire [7:0] scan_rsp_code;
wire display_enable, display_mode, display_de, display_vs;
wire display_vblank, display_flip_window, display_video_ready;
wire [31:0] display_flips;
wire [23:0] display_rgb;
wire [31:0] display_status, display_frames, display_underflows, display_errors;


// SoC DDR master return signals
wire        ddr_port_awready;
wire        ddr_port_wready;
wire        ddr_port_bvalid;
wire [1:0]  ddr_port_bresp;
wire        ddr_port_arready;
wire        ddr_port_rvalid;
wire [31:0] ddr_port_rdata;
wire [1:0]  ddr_port_rresp;
wire        ddr_port_rlast;

wire        dma_reset_source_n;
wire        dma_rst_n;
(* async_reg = "true" *) reg [1:0] dma_reset_sync;

localparam [1:0] PROBE_IDLE    = 2'd0;
localparam [1:0] PROBE_SEND_AR = 2'd1;
localparam [1:0] PROBE_WAIT_R  = 2'd2;
localparam [1:0] PROBE_DONE    = 2'd3;
localparam [2:0] WRITE_IDLE    = 3'd0;
localparam [2:0] WRITE_AW      = 3'd1;
localparam [2:0] WRITE_B       = 3'd3;
localparam [2:0] WRITE_DONE    = 3'd4;

reg [1:0]  probe_state;
reg [31:0] probe_addr_reg;
reg [31:0] probe_data_reg;
reg [31:0] probe_data1_reg;
reg [31:0] probe_data2_reg;
reg [31:0] probe_data3_reg;
reg        probe_burst4_reg;
reg [2:0]  probe_r_count;
reg [1:0]  probe_resp_reg;
reg [23:0] probe_wait_count;
reg        probe_timeout;
reg        probe_bad_last;
reg        probe_ar_accepted;
reg        probe_ddr_ar_seen;
reg        probe_ddr_rvalid_seen;
reg        probe_ddr_rfire_seen;
reg        probe_addr_invalid;
wire       probe_addr_ok;

reg  [2:0]  probe_write_state;
reg  [31:0] probe_write_addr_reg;
reg  [31:0] probe_write_data_reg;
reg         probe_write_burst4_reg;
reg  [1:0]  probe_write_w_index;
reg  [1:0]  probe_write_resp_reg;
reg         probe_write_invalid;
reg         probe_write_aw_seen;
reg         probe_write_w_seen;
reg         probe_write_b_seen;
wire        probe_write_addr_ok;
wire        probe_write_aw_valid;
wire        probe_write_aw_ready;
wire        probe_write_w_valid;
wire        probe_write_w_ready;
wire [31:0] probe_write_w_data;
wire        probe_write_w_last;
wire        probe_write_b_valid;
wire        probe_write_b_ready;
wire [1:0]  probe_write_b_resp;

assign probe_write_addr_ok =
    (ddr_probe_addr[31:16] == 16'h02FF) &&
    (ddr_probe_addr[1:0] == 2'b00) &&
    (!probe_write_burst4 ||
     ((ddr_probe_addr[15:0] <= 16'hFFF0) &&
      (ddr_probe_addr[11:0] <= 12'hFF0)));
assign probe_write_aw_valid = (probe_write_state == WRITE_AW) && !probe_write_aw_seen;
assign probe_write_w_valid  = (probe_write_state == WRITE_AW) && !probe_write_w_seen;
assign probe_write_w_data  = probe_write_data_reg + {30'd0, probe_write_w_index};
assign probe_write_w_last  = !probe_write_burst4_reg ||
                             (probe_write_w_index == 2'd3);
assign probe_write_b_ready  = (probe_write_state == WRITE_B);
assign probe_write_status = {
    23'd0,
    probe_write_b_seen,
    probe_write_w_seen,
    probe_write_aw_seen,
    probe_write_resp_reg,
    probe_write_invalid,
    (probe_write_state == WRITE_AW ||
     probe_write_state == WRITE_B),
    (probe_write_state == WRITE_DONE),
    ddr_test_ready
};
assign probe_addr_ok =
    (ddr_probe_addr[31:28] == 4'b0000) &&
    (ddr_probe_addr[1:0] == 2'b00) &&
    (!ddr_probe_burst4 ||
     ((ddr_probe_addr[31:16] == 16'h02FF) &&
      (ddr_probe_addr[15:0] <= 16'hFFF0) &&
      (ddr_probe_addr[11:0] <= 12'hFF0)));
assign probe_ar_valid = (probe_state == PROBE_SEND_AR);
assign probe_ar_addr = probe_addr_reg;
assign probe_r_ready  = (probe_state == PROBE_WAIT_R);

always @(posedge user_clk) begin
    if (!ddr_rstn || ddr_master_reset) begin
        probe_state           <= PROBE_IDLE;
        probe_addr_reg        <= 32'h01000000;
        probe_data_reg        <= 32'd0;
        probe_data1_reg       <= 32'd0;
        probe_data2_reg       <= 32'd0;
        probe_data3_reg       <= 32'd0;
        probe_burst4_reg      <= 1'b0;
        probe_r_count         <= 3'd0;
        probe_resp_reg        <= 2'd0;
        probe_wait_count      <= 24'd0;
        probe_timeout         <= 1'b0;
        probe_bad_last        <= 1'b0;
        probe_ar_accepted     <= 1'b0;
        probe_ddr_ar_seen     <= 1'b0;
        probe_ddr_rvalid_seen <= 1'b0;
        probe_ddr_rfire_seen  <= 1'b0;
        probe_addr_invalid    <= 1'b0;
    end else begin
        if ((probe_state == PROBE_SEND_AR ||
             probe_state == PROBE_WAIT_R) &&
            s_axi_arvalid && s_axi_arready &&
            s_axi_araddr == probe_addr_reg[27:0])
            probe_ddr_ar_seen <= 1'b1;

        if (probe_state == PROBE_WAIT_R && s_axi_rvalid) begin
            probe_ddr_rvalid_seen <= 1'b1;
            if (s_axi_rready)
                probe_ddr_rfire_seen <= 1'b1;
        end

        case (probe_state)
            PROBE_IDLE, PROBE_DONE: begin
                if (!USE_DMA_TEST && ddr_probe_start &&
                    ddr_test_ready &&
                    (probe_write_state == WRITE_IDLE ||
                     probe_write_state == WRITE_DONE)) begin
                    probe_addr_reg        <= ddr_probe_addr;
                    probe_burst4_reg      <= ddr_probe_burst4;
                    probe_addr_invalid    <= !probe_addr_ok;
                    probe_state           <= probe_addr_ok
                                             ? PROBE_SEND_AR : PROBE_DONE;
                    probe_data_reg        <= 32'd0;
                    probe_data1_reg       <= 32'd0;
                    probe_data2_reg       <= 32'd0;
                    probe_data3_reg       <= 32'd0;
                    probe_r_count         <= 3'd0;
                    probe_resp_reg        <= 2'd0;
                    probe_wait_count      <= 24'd0;
                    probe_timeout         <= 1'b0;
                    probe_bad_last        <= 1'b0;
                    probe_ar_accepted     <= 1'b0;
                    probe_ddr_ar_seen     <= 1'b0;
                    probe_ddr_rvalid_seen <= 1'b0;
                    probe_ddr_rfire_seen  <= 1'b0;
                end
            end

            PROBE_SEND_AR: begin
                if (probe_ar_valid && probe_ar_ready) begin
                    probe_ar_accepted <= 1'b1;
                    probe_state       <= PROBE_WAIT_R;
                    probe_wait_count  <= 24'd0;
                end else if (probe_wait_count == 24'hFFFFFF)
                    probe_timeout <= 1'b1;
                else
                    probe_wait_count <= probe_wait_count + 1'b1;
            end

            PROBE_WAIT_R: begin
                if (probe_r_valid && probe_r_ready) begin
                    case (probe_r_count)
                        3'd0: probe_data_reg  <= probe_r_data;
                        3'd1: probe_data1_reg <= probe_r_data;
                        3'd2: probe_data2_reg <= probe_r_data;
                        3'd3: probe_data3_reg <= probe_r_data;
                        default: begin
                        end
                    endcase

                    if (probe_r_count < 3'd4)
                        probe_r_count <= probe_r_count + 3'd1;

                    if (probe_r_resp != 2'b00 &&
                        probe_resp_reg == 2'b00)
                        probe_resp_reg <= probe_r_resp;

                    if (probe_r_last !=
                        (probe_burst4_reg
                         ? (probe_r_count == 3'd3)
                         : (probe_r_count == 3'd0)))
                        probe_bad_last <= 1'b1;

                    probe_wait_count <= 24'd0;
                    if (probe_r_last)
                        probe_state <= PROBE_DONE;
                end else if (probe_wait_count == 24'hFFFFFF)
                    probe_timeout <= 1'b1;
                else
                    probe_wait_count <= probe_wait_count + 1'b1;
            end

            default: probe_state <= PROBE_IDLE;
        endcase
    end
end

always @(posedge user_clk) begin
    if (!ddr_rstn || ddr_master_reset) begin
        probe_write_state      <= WRITE_IDLE;
        probe_write_addr_reg   <= 32'd0;
        probe_write_data_reg   <= 32'd0;
        probe_write_burst4_reg <= 1'b0;
        probe_write_w_index    <= 2'd0;
        probe_write_resp_reg   <= 2'd0;
        probe_write_invalid    <= 1'b0;
        probe_write_aw_seen    <= 1'b0;
        probe_write_w_seen     <= 1'b0;
        probe_write_b_seen     <= 1'b0;
    end else begin
        case (probe_write_state)
            WRITE_IDLE, WRITE_DONE: begin
                if (!USE_DMA_TEST && probe_write_start &&
                    ddr_test_ready &&
                    (probe_state == PROBE_IDLE ||
                     probe_state == PROBE_DONE)) begin
                    probe_write_addr_reg   <= ddr_probe_addr;
                    probe_write_data_reg   <= probe_write_data;
                    probe_write_burst4_reg <= probe_write_burst4;
                    probe_write_w_index    <= 2'd0;
                    probe_write_resp_reg   <= 2'd0;
                    probe_write_invalid    <= !probe_write_addr_ok;
                    probe_write_aw_seen    <= 1'b0;
                    probe_write_w_seen     <= 1'b0;
                    probe_write_b_seen     <= 1'b0;
                    probe_write_state      <= probe_write_addr_ok
                                       ? WRITE_AW : WRITE_DONE;
                end
            end

            WRITE_AW: begin
                if (probe_write_aw_valid && probe_write_aw_ready)
                    probe_write_aw_seen <= 1'b1;

                if (probe_write_w_valid && probe_write_w_ready) begin
                    if (probe_write_w_last)
                        probe_write_w_seen <= 1'b1;
                    else
                        probe_write_w_index <= probe_write_w_index + 1'b1;
                end
                if ((probe_write_aw_seen || (probe_write_aw_valid && probe_write_aw_ready)) &&
                    (probe_write_w_seen  || (probe_write_w_valid  && probe_write_w_ready &&
                                             probe_write_w_last)))
                    probe_write_state <= WRITE_B;
            end

            WRITE_B: begin
                if (probe_write_b_valid && probe_write_b_ready) begin
                    probe_write_resp_reg <= probe_write_b_resp;
                    probe_write_b_seen   <= 1'b1;
                    probe_write_state    <= WRITE_DONE;
                end
            end

            default: probe_write_state <= WRITE_IDLE;
        endcase
    end
end

assign dma_axi_awready = USE_DMA_TEST && ddr_port_awready;
assign dma_axi_wready  = USE_DMA_TEST && ddr_port_wready;
assign dma_axi_bvalid  = USE_DMA_TEST && ddr_port_bvalid;
assign dma_axi_bresp   = ddr_port_bresp;
assign dma_axi_arready = USE_DMA_TEST && ddr_port_arready;
assign dma_axi_rvalid  = USE_DMA_TEST && ddr_port_rvalid;
assign dma_axi_rdata   = ddr_port_rdata;
assign dma_axi_rresp   = ddr_port_rresp;
assign dma_axi_rlast   = ddr_port_rlast;

assign probe_write_aw_ready = !USE_DMA_TEST && ddr_port_awready;
assign probe_write_w_ready  = !USE_DMA_TEST && ddr_port_wready;
assign probe_write_b_valid  = !USE_DMA_TEST && ddr_port_bvalid;
assign probe_write_b_resp   = ddr_port_bresp;
assign probe_ar_ready       = !USE_DMA_TEST && ddr_port_arready;
assign probe_r_valid        = !USE_DMA_TEST && ddr_port_rvalid;
assign probe_r_data         = ddr_port_rdata;
assign probe_r_resp         = ddr_port_rresp;
assign probe_r_last         = ddr_port_rlast;
assign dma_reset_source_n = sys_rst && ddr_rstn &&
                            !ddr_master_reset;
assign dma_rst_n = dma_reset_sync[1];

always @(posedge user_clk or negedge dma_reset_source_n) begin
    if (!dma_reset_source_n)
        dma_reset_sync <= 2'b00;
    else
        dma_reset_sync <= {dma_reset_sync[0], 1'b1};
end

// Formal graphics client replaces the temporary DMA client statically.
// CAPS is an explicit candidate-build setting, not a board acceptance record.
wire [31:0] formal_prdata, legacy_prdata;
wire formal_ready, formal_error, legacy_ready, legacy_error;
wire formal_psel, legacy_psel;
// Isolated static-mode fork: default old protocol. No runtime mode switch.
// MODE1 is NOT platform-qualified: no drain assertion or runtime-reset lease bridge.
// dma_rst_n retains the original destructive peripheral-reset semantics.
controller_static_mode #(.MODE(CONTROLLER_MODE), .CLK_HZ(100000000)) u_controller_mode (
    .clk(user_clk), .rst_n(dma_rst_n), .ps2_dat(ps2_dat),
    .ps2_cmd(ps2_cmd), .ps2_att(ps2_att), .ps2_clk(ps2_clk),
    .apb_paddr(apb_paddr), .apb_psel(apb_psel), .apb_penable(apb_penable),
    .apb_pwrite(apb_pwrite), .apb_pwdata(apb_pwdata),
    .formal_data(formal_prdata), .formal_ready(formal_ready), .formal_error(formal_error),
    .legacy_data(legacy_prdata), .legacy_ready(legacy_ready), .legacy_error(legacy_error),
    .formal_sel(formal_psel), .legacy_sel(legacy_psel),
    .apb_prdata(apb_prdata), .apb_pready(apb_pready), .apb_pslverror(apb_pslverror),
    .raw_runtime_request(1'b0), .external_drained(1'b0), .request_owner(2'b00), .irq()
);
assign dma_test_status = 32'd0;
assign dma_test_data = 32'd0;
assign dma_test_error = 8'd0;
bitblt_platform #(.MAX_BURST_BEATS(DMA_MAX_BURST_BEATS),
             .CAPABILITIES(32'h00000dff)) u_bitblt_apb(
    .user_clk(user_clk), .dma_rst_n(dma_rst_n), .ddr_ready(ddr_test_ready),
    .apb_paddr(apb_paddr), .apb_psel(formal_psel),
    .apb_penable(apb_penable), .apb_pwrite(apb_pwrite), .apb_pwdata(apb_pwdata),
    .pixel_clk(hdmi_tx_slow_clk), .video_ready(display_video_ready),
    .video_de(display_de), .video_vs(display_vs), .video_vblank(display_vblank),
    .video_flip_window(display_flip_window),
    .display_mode(display_mode), .pixel_rgb(display_rgb),
    .display_status(display_status), .display_frames(display_frames), .display_flips(display_flips),
    .display_underflows(display_underflows), .display_errors(display_errors),
    .disp_req_valid(scan_req_valid), .disp_req_ready(scan_req_ready),
    .disp_req_addr(scan_req_addr), .disp_req_beats(scan_req_beats),
    .disp_rd_valid(scan_rd_valid), .disp_rd_ready(scan_rd_ready),
    .disp_rd_data(scan_rd_data), .disp_rd_last(scan_rd_last), .disp_rd_resp(scan_rd_resp),
    .disp_rsp_valid(scan_rsp_valid), .disp_rsp_ready(scan_rsp_ready),
    .disp_rsp_error(scan_rsp_error), .disp_rsp_code(scan_rsp_code),
    .apb_pready(formal_ready), .apb_prdata(formal_prdata),
    .apb_pslverror(formal_error), .irq(),
    .req_valid(dma_req_valid), .req_ready(dma_req_ready), .req_write(dma_req_write),
    .req_addr(dma_req_addr), .req_beats(dma_req_beats),
    .wr_valid(dma_wr_valid), .wr_ready(dma_wr_ready), .wr_data(dma_wr_data),
    .wr_strb(dma_wr_strb), .wr_last(dma_wr_last),
    .rd_valid(dma_rd_valid), .rd_ready(dma_rd_ready), .rd_data(dma_rd_data),
    .rd_last(dma_rd_last), .rd_resp(dma_rd_resp),
    .rsp_valid(dma_rsp_valid), .rsp_ready(dma_rsp_ready),
    .rsp_error(dma_rsp_error), .rsp_code(dma_rsp_code)
);

bitblt_axi_engine #
(
    .MAX_BURST_BEATS                    (DMA_MAX_BURST_BEATS                ),
 .EXTENDED_READS(1)
)
u_bitblt_axi_engine
(
    .user_clk                           (user_clk                           ),
    .dma_rst_n                          (dma_rst_n                          ),
    .ddr_ready                          (ddr_test_ready && USE_DMA_TEST     ),

    .req_valid                          (engine_req_valid                      ),
    .req_ready                          (engine_req_ready                      ),
    .req_write                          (engine_req_write                      ),
    .req_addr                           (engine_req_addr                       ),
    .req_beats                          (engine_req_beats                      ),

    .wr_valid                           (engine_wr_valid                       ),
    .wr_ready                           (engine_wr_ready                       ),
    .wr_data                            (engine_wr_data                        ),
    .wr_strb                            (engine_wr_strb                        ),
    .wr_last                            (engine_wr_last                        ),

    .rd_valid                           (engine_rd_valid                       ),
    .rd_ready                           (engine_rd_ready                       ),
    .rd_data                            (engine_rd_data                        ),
    .rd_last                            (engine_rd_last                        ),
    .rd_resp                            (engine_rd_resp                        ),

    .rsp_valid                          (engine_rsp_valid                      ),
    .rsp_ready                          (engine_rsp_ready                      ),
    .rsp_error                          (engine_rsp_error                      ),
    .rsp_code                           (engine_rsp_code                       ),

    .m_axi_awvalid                      (dma_axi_awvalid                    ),
    .m_axi_awready                      (dma_axi_awready                    ),
    .m_axi_awaddr                       (dma_axi_awaddr                     ),
    .m_axi_awlen                        (dma_axi_awlen                      ),

    .m_axi_wvalid                       (dma_axi_wvalid                     ),
    .m_axi_wready                       (dma_axi_wready                     ),
    .m_axi_wdata                        (dma_axi_wdata                      ),
    .m_axi_wstrb                        (dma_axi_wstrb                      ),
    .m_axi_wlast                        (dma_axi_wlast                      ),

    .m_axi_bvalid                       (dma_axi_bvalid                     ),
    .m_axi_bready                       (dma_axi_bready                     ),
    .m_axi_bresp                        (dma_axi_bresp                      ),

    .m_axi_arvalid                      (dma_axi_arvalid                    ),
    .m_axi_arready                      (dma_axi_arready                    ),
    .m_axi_araddr                       (dma_axi_araddr                     ),
    .m_axi_arlen                        (dma_axi_arlen                      ),

    .m_axi_rvalid                       (dma_axi_rvalid                     ),
    .m_axi_rready                       (dma_axi_rready                     ),
    .m_axi_rdata                        (dma_axi_rdata                      ),
    .m_axi_rresp                        (dma_axi_rresp                      ),
    .m_axi_rlast                        (dma_axi_rlast                      )
);

display_dma_arbiter u_display_arbiter(
    .clk(user_clk), .reset_n(dma_rst_n),
    .c0_req_valid(dma_req_valid),
    .c0_req_ready(dma_req_ready),
    .c0_req_write(dma_req_write),
    .c0_req_addr(dma_req_addr),
    .c0_req_beats(dma_req_beats),
    .c0_wr_valid(dma_wr_valid),
    .c0_wr_ready(dma_wr_ready),
    .c0_wr_data(dma_wr_data),
    .c0_wr_strb(dma_wr_strb),
    .c0_wr_last(dma_wr_last),
    .c0_rd_valid(dma_rd_valid),
    .c0_rd_ready(dma_rd_ready),
    .c0_rd_data(dma_rd_data),
    .c0_rd_last(dma_rd_last),
    .c0_rd_resp(dma_rd_resp),
    .c0_rsp_valid(dma_rsp_valid),
    .c0_rsp_ready(dma_rsp_ready),
    .c0_rsp_error(dma_rsp_error),
    .c0_rsp_code(dma_rsp_code),
    .c1_req_valid(scan_req_valid),
    .c1_req_ready(scan_req_ready),
    .c1_req_addr(scan_req_addr),
    .c1_req_beats(scan_req_beats),
    .c1_rd_valid(scan_rd_valid),
    .c1_rd_ready(scan_rd_ready),
    .c1_rd_data(scan_rd_data),
    .c1_rd_last(scan_rd_last),
    .c1_rd_resp(scan_rd_resp),
    .c1_rsp_valid(scan_rsp_valid),
    .c1_rsp_ready(scan_rsp_ready),
    .c1_rsp_error(scan_rsp_error),
    .c1_rsp_code(scan_rsp_code),
    .req_valid(engine_req_valid),
    .req_ready(engine_req_ready),
    .req_write(engine_req_write),
    .req_addr(engine_req_addr),
    .req_beats(engine_req_beats),
    .wr_valid(engine_wr_valid),
    .wr_ready(engine_wr_ready),
    .wr_data(engine_wr_data),
    .wr_strb(engine_wr_strb),
    .wr_last(engine_wr_last),
    .rd_valid(engine_rd_valid),
    .rd_ready(engine_rd_ready),
    .rd_data(engine_rd_data),
    .rd_last(engine_rd_last),
    .rd_resp(engine_rd_resp),
    .rsp_valid(engine_rsp_valid),
    .rsp_ready(engine_rsp_ready),
    .rsp_error(engine_rsp_error),
    .rsp_code(engine_rsp_code)
);
// Static scanner removed: only the formal display client owns c1.

// V4 KEY0/KEY1 are active-low inputs, including during old gpioDemo startup.
wire [3:0] soc_gpio_cpu_oe;
assign soc_gpio_OE = {soc_gpio_cpu_oe[3:2], 2'b00};

// NEW NO_EXTERNAL_IO BOARD PROFILE; source-only, not deployed.
// IRQ producers and physical I2C pads are deliberately absent in this profile.
// I2C constants are unsupported-interface idle inputs, NOT physical feedback.
// Firmware capability contract must forbid I2C/PLIC-external/AXI-A use.
wire soc_user_irq_level = 1'b0;
wire soc_axi_a_irq_level = 1'b0;
wire soc_i2c_scl_feedback = 1'b1;
wire soc_i2c_sda_feedback = 1'b1;
wire soc_i2c_scl_write_intent, soc_i2c_sda_write_intent;
wire soc_axi_a_protocol_fault;
// Intent/fault outputs stay internal; they are not package pins or ready gates.

// Original authored wiring: unsupported AXI-A aperture returns DECERR.
wire soc_public_system_reset;
wire soc_public_peripheral_reset;
wire unused_axiA_awready;
wire [7:0] unused_axiA_awlen;
wire [2:0] unused_axiA_awsize;
wire [1:0] unused_axiA_arburst;
wire unused_axiA_awlock;
wire [3:0] unused_axiA_arcache;
wire [3:0] unused_axiA_awqos;
wire [2:0] unused_axiA_awprot;
wire [2:0] unused_axiA_arsize;
wire [3:0] unused_axiA_arregion;
wire unused_axiA_arready;
wire [3:0] unused_axiA_arqos;
wire [2:0] unused_axiA_arprot;
wire unused_axiA_arlock;
wire [7:0] unused_axiA_arlen;
wire [7:0] unused_axiA_arid;
wire [3:0] unused_axiA_awcache;
wire [1:0] unused_axiA_awburst;
wire [31:0] unused_axiA_awaddr;
wire unused_axiA_rlast;
wire [31:0] unused_axiA_araddr;
wire unused_axiA_wvalid;
wire unused_axiA_wready;
wire [31:0] unused_axiA_wdata;
wire [3:0] unused_axiA_wstrb;
wire unused_axiA_wlast;
wire unused_axiA_bvalid;
wire unused_axiA_bready;
wire [7:0] unused_axiA_bid;
wire [1:0] unused_axiA_bresp;
wire unused_axiA_rvalid;
wire unused_axiA_rready;
wire [31:0] unused_axiA_rdata;
wire [7:0] unused_axiA_rid;
wire [1:0] unused_axiA_rresp;
wire unused_axiA_arvalid;
wire [7:0] unused_axiA_awid;
wire [3:0] unused_axiA_awregion;
wire unused_axiA_awvalid;
axi_a_decerr u_unimplemented_axi_a (
 .clk(user_clk), .reset_n(!soc_public_peripheral_reset),
 .awid(unused_axiA_awid),
 .awaddr(unused_axiA_awaddr),
 .awlen(unused_axiA_awlen),
 .awsize(unused_axiA_awsize),
 .awburst(unused_axiA_awburst),
 .awvalid(unused_axiA_awvalid),
 .awready(unused_axiA_awready),
 .wdata(unused_axiA_wdata),
 .wstrb(unused_axiA_wstrb),
 .wlast(unused_axiA_wlast),
 .wvalid(unused_axiA_wvalid),
 .wready(unused_axiA_wready),
 .bid(unused_axiA_bid),
 .bresp(unused_axiA_bresp),
 .bvalid(unused_axiA_bvalid),
 .bready(unused_axiA_bready),
 .arid(unused_axiA_arid),
 .araddr(unused_axiA_araddr),
 .arlen(unused_axiA_arlen),
 .arsize(unused_axiA_arsize),
 .arburst(unused_axiA_arburst),
 .arvalid(unused_axiA_arvalid),
 .arready(unused_axiA_arready),
 .rid(unused_axiA_rid),
 .rdata(unused_axiA_rdata),
 .rresp(unused_axiA_rresp),
 .rlast(unused_axiA_rlast),
 .rvalid(unused_axiA_rvalid),
 .rready(unused_axiA_rready),
 .protocol_fault(soc_axi_a_protocol_fault)
);

soc u_sapphire_soc(
 .axiA_awready(unused_axiA_awready),
 .axiA_awlen(unused_axiA_awlen),
 .axiA_awsize(unused_axiA_awsize),
 .axiA_arburst(unused_axiA_arburst),
 .axiA_awlock(unused_axiA_awlock),
 .axiA_arcache(unused_axiA_arcache),
 .axiA_awqos(unused_axiA_awqos),
 .axiA_awprot(unused_axiA_awprot),
 .axiA_arsize(unused_axiA_arsize),
 .axiA_arregion(unused_axiA_arregion),
 .axiA_arready(unused_axiA_arready),
 .axiA_arqos(unused_axiA_arqos),
 .axiA_arprot(unused_axiA_arprot),
 .axiA_arlock(unused_axiA_arlock),
 .axiA_arlen(unused_axiA_arlen),
 .axiA_arid(unused_axiA_arid),
 .axiA_awcache(unused_axiA_awcache),
 .axiA_awburst(unused_axiA_awburst),
 .axiA_awaddr(unused_axiA_awaddr),
 .axiA_rlast(unused_axiA_rlast),
 .axiA_araddr(unused_axiA_araddr),
 .axiA_wvalid(unused_axiA_wvalid),
 .axiA_wready(unused_axiA_wready),
 .axiA_wdata(unused_axiA_wdata),
 .axiA_wstrb(unused_axiA_wstrb),
 .axiA_wlast(unused_axiA_wlast),
 .axiA_bvalid(unused_axiA_bvalid),
 .axiA_bready(unused_axiA_bready),
 .axiA_bid(unused_axiA_bid),
 .axiA_bresp(unused_axiA_bresp),
 .axiA_rvalid(unused_axiA_rvalid),
 .axiA_rready(unused_axiA_rready),
 .axiA_rdata(unused_axiA_rdata),
 .axiA_rid(unused_axiA_rid),
 .axiA_rresp(unused_axiA_rresp),
 .axiA_arvalid(unused_axiA_arvalid),
 .axiA_awid(unused_axiA_awid),
 .axiA_awregion(unused_axiA_awregion),
 .axiA_awvalid(unused_axiA_awvalid),
 .userInterruptA(soc_user_irq_level),
 .axiAInterrupt(soc_axi_a_irq_level),
 .system_i2c_0_io_scl_read(soc_i2c_scl_feedback),
 .system_i2c_0_io_sda_read(soc_i2c_sda_feedback),
 .system_i2c_0_io_scl_write(soc_i2c_scl_write_intent),
 .system_i2c_0_io_sda_write(soc_i2c_sda_write_intent),

    .io_asyncReset                      (!pll_locked || !user_pll_locked),
    .io_systemClk                       (cpu_clk),
    .io_peripheralClk                  (user_clk),
    .io_peripheralReset                (soc_public_peripheral_reset),

    //UART 0
    .system_uart_0_io_txd               (system_uart_0_io_txd               ),
    .system_uart_0_io_rxd               (system_uart_0_io_rxd               ),
    .io_memoryClk                       (user_clk                           ),
    .io_ddrMasters_0_clk                (user_clk                           ),
    .io_ddrMasters_0_reset              (ddr_master_reset                   ),
    .io_ddrMasters_0_aw_valid           (USE_DMA_TEST
                                        ? dma_axi_awvalid : probe_write_aw_valid),
    .io_ddrMasters_0_aw_ready           (ddr_port_awready                   ),
    .io_ddrMasters_0_aw_payload_addr    (USE_DMA_TEST
                                        ? dma_axi_awaddr : probe_write_addr_reg),
    .io_ddrMasters_0_aw_payload_id      (4'd0                               ),
    .io_ddrMasters_0_aw_payload_region  (4'd0                               ),
    .io_ddrMasters_0_aw_payload_len     (USE_DMA_TEST
                                        ? dma_axi_awlen
                                        : (probe_write_burst4_reg ? 8'd3 : 8'd0)),
    .io_ddrMasters_0_aw_payload_size    (3'd2                               ),
    .io_ddrMasters_0_aw_payload_burst   (2'b01                              ),
    .io_ddrMasters_0_aw_payload_lock    (1'b0                               ),
    .io_ddrMasters_0_aw_payload_cache   (4'b0000                            ),
    .io_ddrMasters_0_aw_payload_qos     (4'd0                               ),
    .io_ddrMasters_0_aw_payload_prot    (3'b000                             ),

    .io_ddrMasters_0_w_valid            (USE_DMA_TEST
                                         ? dma_axi_wvalid : probe_write_w_valid),
    .io_ddrMasters_0_w_ready            (ddr_port_wready                    ),
    .io_ddrMasters_0_w_payload_data     (USE_DMA_TEST
                                        ? dma_axi_wdata : probe_write_w_data),
    .io_ddrMasters_0_w_payload_strb     (USE_DMA_TEST
                                        ? dma_axi_wstrb : 4'hF),
    .io_ddrMasters_0_w_payload_last     (USE_DMA_TEST
                                        ? dma_axi_wlast : probe_write_w_last),

    .io_ddrMasters_0_b_valid            (ddr_port_bvalid                    ),
    .io_ddrMasters_0_b_ready            (USE_DMA_TEST
                                         ? dma_axi_bready : probe_write_b_ready),
    .io_ddrMasters_0_b_payload_resp     (ddr_port_bresp                     ),
    .io_ddrMasters_0_ar_valid           (USE_DMA_TEST
                                        ? dma_axi_arvalid : probe_ar_valid  ),
    .io_ddrMasters_0_ar_payload_addr    (USE_DMA_TEST
                                        ? dma_axi_araddr : probe_ar_addr    ),
    .io_ddrMasters_0_ar_ready           (ddr_port_arready                   ),
    .io_ddrMasters_0_r_valid            (ddr_port_rvalid                    ),
    .io_ddrMasters_0_r_ready            (USE_DMA_TEST
                                        ? dma_axi_rready : probe_r_ready    ),
    .io_ddrMasters_0_r_payload_data     (ddr_port_rdata                     ),
    .io_ddrMasters_0_r_payload_resp     (ddr_port_rresp                     ),
    .io_ddrMasters_0_r_payload_last     (ddr_port_rlast                     ),

    .io_memoryReset                     (                                   ),
    .io_systemReset                     (soc_public_system_reset            ),
    //External Memory AXI4 Interface
    .io_ddrA_aw_payload_prot            (                                  ),//(                                  ),
    .io_ddrA_aw_payload_qos             (                                  ),//(                                  ),
    .io_ddrA_aw_payload_cache           (                                  ),//(                                  ),
    .io_ddrA_aw_payload_lock            (s_axi_awlock                     ),//(m1_axi_awlock                     ),
    .io_ddrA_aw_payload_burst           (s_axi_awburst                    ),//(m1_axi_awburst                    ),
    .io_ddrA_aw_payload_size            (s_axi_awsize                     ),//(m1_axi_awsize                     ),
    .io_ddrA_aw_payload_len             (s_axi_awlen                      ),//(m1_axi_awlen                      ),
    .io_ddrA_aw_payload_region          (                                 ),//(                                  ),
    .io_ddrA_aw_payload_id              (s_axi_awid                       ),//(m1_axi_awid                       ),
    .io_ddrA_aw_payload_addr            (s_axi_awaddr                     ),//(m1_axi_awaddr                     ),
    .io_ddrA_aw_ready                   (s_axi_awready                    ),//(m1_axi_awready                    ),
    .io_ddrA_aw_valid                   (s_axi_awvalid                    ),//(m1_axi_awvalid                    ),
    .io_ddrA_w_payload_last             (s_axi_wlast                      ),//(m1_axi_wlast                      ),
    .io_ddrA_w_ready                    (s_axi_wready                     ),//(m1_axi_wready                     ),
    .io_ddrA_w_valid                    (s_axi_wvalid                     ),//(m1_axi_wvalid                     ),    
    .io_ddrA_w_payload_strb             (s_axi_wstrb                      ),//(m1_axi_wstrb                      ),
    .io_ddrA_w_payload_data             (s_axi_wdata                      ),//(m1_axi_wdata                      ),
    .io_ddrA_b_payload_resp             (s_axi_bresp                      ),//(                                  ),
    .io_ddrA_b_payload_id               (s_axi_bid                        ),//(m1_axi_bid                        ),
    .io_ddrA_b_ready                    (s_axi_bready                     ),//(m1_axi_bready                     ),
    .io_ddrA_b_valid                    (s_axi_bvalid                     ),//(m1_axi_bvalid                     ),
    .io_ddrA_ar_payload_prot            (                                 ),//(                                  ),
    .io_ddrA_ar_payload_qos             (                                 ),//(                                  ),
    .io_ddrA_ar_payload_cache           (                                 ),//(                                  ),
    .io_ddrA_ar_payload_region          (                                 ),//(                                  ),
    .io_ddrA_ar_payload_lock            (s_axi_arlock                     ),//(m1_axi_arlock                     ),
    .io_ddrA_ar_payload_burst           (s_axi_arburst                    ),//(m1_axi_arburst                    ),
    .io_ddrA_ar_payload_size            (s_axi_arsize                     ),//(m1_axi_arsize                     ),
    .io_ddrA_ar_payload_len             (s_axi_arlen                      ),//(m1_axi_arlen                      ),
    .io_ddrA_ar_payload_id              (s_axi_arid                       ),//(m1_axi_arid                       ),
    .io_ddrA_ar_payload_addr            (s_axi_araddr                     ),//(m1_axi_araddr                     ),
    .io_ddrMasters_0_ar_payload_id      (4'd0                             ),
    .io_ddrMasters_0_ar_payload_region  (4'd0                             ),
    .io_ddrMasters_0_ar_payload_len     (USE_DMA_TEST
                                        ? dma_axi_arlen
                                        : (probe_burst4_reg ? 8'd3 : 8'd0)),
    .io_ddrMasters_0_ar_payload_size    (3'd2                             ),
    .io_ddrMasters_0_ar_payload_burst   (2'b01                            ),
    .io_ddrMasters_0_ar_payload_lock    (1'b0                             ),
    .io_ddrMasters_0_ar_payload_cache   (4'b0000                          ),
    .io_ddrMasters_0_ar_payload_qos     (4'd0                             ),
    .io_ddrMasters_0_ar_payload_prot    (3'b000                           ),
    .io_ddrA_ar_ready                   (s_axi_arready                    ),//(m1_axi_arready                    ),
    .io_ddrA_ar_valid                   (s_axi_arvalid                    ),//(m1_axi_arvalid                    ),
    .io_ddrA_r_payload_last             (s_axi_rlast                      ),//(m1_axi_rlast                      ),
    .io_ddrA_r_payload_resp             (s_axi_rresp                      ),//(m1_axi_rresp                      ),
    .io_ddrA_r_payload_id               (s_axi_rid                        ),//(m1_axi_rid                        ),
    .io_ddrA_r_payload_data             (s_axi_rdata                      ),//(m1_axi_rdata                      ),
    .io_ddrA_r_ready                    (s_axi_rready                     ),//(m1_axi_rready                     ),
    .io_ddrA_r_valid                    (s_axi_rvalid                     ),//(m1_axi_rvalid                     ),
     //SPI 0
    .system_spi_0_io_sclk_write         (system_spi_0_io_sclk_write         ),
    .system_spi_0_io_data_0_writeEnable (system_spi_0_io_data_0_OE ),
    .system_spi_0_io_data_0_read        (system_spi_0_io_data_0_IN        ),
    .system_spi_0_io_data_0_write       (system_spi_0_io_data_0_OUT       ),
    .system_spi_0_io_data_1_writeEnable (system_spi_0_io_data_1_OE ),
    .system_spi_0_io_data_1_read        (system_spi_0_io_data_1_IN        ),
    .system_spi_0_io_data_1_write       (system_spi_0_io_data_1_OUT       ),
    .system_spi_0_io_data_2_writeEnable (                                   ),
    .system_spi_0_io_data_2_read        (                                   ),
    .system_spi_0_io_data_2_write       (                                   ),
    .system_spi_0_io_data_3_writeEnable (                                   ),
    .system_spi_0_io_data_3_read        (                                   ),
    .system_spi_0_io_data_3_write       (                                   ),
    .system_spi_0_io_ss                 (system_spi_0_io_ss                 ),
    //APB 0
    .io_apbSlave_0_PADDR                (apb_paddr                          ),
    .io_apbSlave_0_PSEL                 (apb_psel                           ),
    .io_apbSlave_0_PENABLE              (apb_penable                        ),
    .io_apbSlave_0_PREADY               (apb_pready                         ),
    .io_apbSlave_0_PWRITE               (apb_pwrite                         ),
    .io_apbSlave_0_PWDATA               (apb_pwdata                         ),
    .io_apbSlave_0_PRDATA               (apb_prdata                         ),
    .io_apbSlave_0_PSLVERROR            (apb_pslverror                      ),

    .system_gpio_0_io_write             ( soc_gpio_OUT                      ),//,
    .system_gpio_0_io_read              ( soc_gpio_IN                       ),//
    .system_gpio_0_io_writeEnable       ( soc_gpio_cpu_oe                       ),//, 


    //Hard Jtag Tap
    .jtagCtrl_tck                       (jtag_inst1_TCK                     ),
    .jtagCtrl_tdi                       (jtag_inst1_TDI                     ),
    .jtagCtrl_tdo                       (jtag_inst1_TDO                     ),
    .jtagCtrl_enable                    (jtag_inst1_SEL                     ),
    .jtagCtrl_capture                   (jtag_inst1_CAPTURE                 ),
    .jtagCtrl_shift                     (jtag_inst1_SHIFT                   ),
    .jtagCtrl_update                    (jtag_inst1_UPDATE                  ),
    .jtagCtrl_reset                     (jtag_inst1_RESET                   )

);


apb3_top u_apb3_top(
    .display_enable(display_enable), .display_status(display_status),
    .display_frames(display_frames), .display_underflows(display_underflows),
    .display_errors(display_errors),
    .clk                                (user_clk                           ),
    .reset                              (!dma_rst_n                         ),
    .apb_paddr                          (apb_paddr                          ),
    .apb_psel                           (legacy_psel                        ),
    .apb_penable                        (apb_penable                        ),
    .apb_pready                         (legacy_ready                       ),
    .apb_pwrite                         (apb_pwrite                         ),
    .apb_pwdata                         (apb_pwdata                         ),
    .apb_prdata                         (legacy_prdata                      ),
    .apb_pslverror                      (legacy_error                       ),
    .sig                                (sig                                ),
    .ddr_probe_start                    (ddr_probe_start                    ),
    .ddr_probe_burst4                   (ddr_probe_burst4                   ),
    .ddr_probe_status ({21'd0, probe_addr_invalid,
                    probe_ddr_rfire_seen, probe_ddr_rvalid_seen,
                    probe_ddr_ar_seen, probe_ar_accepted, probe_resp_reg,
                    probe_bad_last, probe_timeout,
                    (probe_state == PROBE_DONE), ddr_test_ready}),
    .ddr_probe_data                     (probe_data_reg                     ),
    .ddr_probe_data1                    (probe_data1_reg                    ),
    .ddr_probe_data2                    (probe_data2_reg                    ),
    .ddr_probe_data3                    (probe_data3_reg                    ),
    .ddr_probe_addr                     (ddr_probe_addr                     ),
    .ddr_probe_wdata                    (probe_write_data                   ),
    .ddr_probe_write_start              (probe_write_start                  ),
    .ddr_probe_write_burst4             (probe_write_burst4                 ),
    .ddr_probe_write_status             (probe_write_status                 ),
    .dma_test_start                     (dma_test_start                     ),
    .dma_test_write                     (dma_test_write                     ),
    .dma_test_addr                      (dma_test_addr                      ),
    .dma_test_beats                     (dma_test_beats                     ),
    .dma_test_seed                      (dma_test_seed                      ),
    .dma_test_strb                      (dma_test_strb                      ),
    .dma_test_index                     (dma_test_index                     ),
    .dma_test_status                    (dma_test_status                    ),
    .dma_test_data                      (dma_test_data                      ),
    .dma_test_error                     (dma_test_error                     )
);    

//***************************************************************************


//***************************************************************************

//***************************************************************************
// HDMI color bar
//***************************************************************************
hdmi_colorbar_top u_hdmi_colorbar_top
(
    .platform_reset_n(dma_rst_n),
    .external_mode(display_mode), .external_rgb(display_rgb),
    .scan_de(display_de), .scan_vs(display_vs),
    .scan_vblank(display_vblank), .scan_flip_window(display_flip_window),
    .scan_ready(display_video_ready),
    .hdmi_tx_locked                     (hdmi_tx_locked                     ),
    .hdmi_tx_slow_clk                   (hdmi_tx_slow_clk                   ),

    .tmds_data0_o                       (tmds_data0_o                       ),
    .tmds_data1_o                       (tmds_data1_o                       ),
    .tmds_data2_o                       (tmds_data2_o                       ),
    .tmds_clk_o                         (tmds_clk_o                         ),

    .tmds_data0_TX_OE                   (tmds_data0_TX_OE                   ),
    .tmds_data1_TX_OE                   (tmds_data1_TX_OE                   ),
    .tmds_data2_TX_OE                   (tmds_data2_TX_OE                   ),
    .tmds_clk_TX_OE                     (tmds_clk_TX_OE                     ),

    .tmds_data0_TX_RST                  (tmds_data0_TX_RST                  ),
    .tmds_data1_TX_RST                  (tmds_data1_TX_RST                  ),
    .tmds_data2_TX_RST                  (tmds_data2_TX_RST                  ),
    .tmds_clk_TX_RST                    (tmds_clk_TX_RST                    )
);

endmodule
