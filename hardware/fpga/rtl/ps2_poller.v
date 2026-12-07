`timescale 1ns/1ps
// PS2 controller host, not PS/2 keyboard. Original project implementation.
// Synchronous active-high reset. All outputs and consumers share clk domain.
module ps2_poller #(
 parameter integer CLK_HZ=50000000,
 parameter integer HALF_CYCLES=CLK_HZ/100000, // 50 kHz clock: 10 us half-period
 parameter integer SETUP_CYCLES=CLK_HZ/100000,
 parameter integer BYTE_GAP_CYCLES=CLK_HZ/50000,
 parameter integer POLL_CYCLES=CLK_HZ/20, // conservative 50 ms post-transaction quiet gap
 parameter integer POWERUP_CYCLES=CLK_HZ/10,
 parameter integer TIMEOUT_CYCLES=CLK_HZ/100,
 parameter integer STALE_CYCLES=CLK_HZ/10,
 parameter integer ANALOG_CONFIG=1,
 parameter integer RECONFIG_ERRORS=8,
 parameter integer NEUTRAL_LOW=96,
 parameter integer NEUTRAL_HIGH=160
)(input wire clk,input wire rst,input wire ps2_dat,
 output reg ps2_cmd,output reg ps2_att,output reg ps2_clk,
 output reg [15:0] buttons_raw,output reg [15:0] buttons,
 output reg [7:0] rx,ry,lx,ly,mode_id,
 output reg packet_valid,output reg receiver_valid,output reg armed,
 output reg [31:0] seq,age_cycles,error_count,
 output wire busy,output reg timeout_pulse);
 (* ASYNC_REG="TRUE" *) reg dat_meta,dat_sync;
 always @(posedge clk) begin
  if(rst) begin dat_meta<=1;dat_sync<=1;end
  else begin dat_meta<=ps2_dat;dat_sync<=dat_meta;end
 end
 localparam IDLE=0,SETUP=1,LOW=2,HIGH=3,GAP=4,FINISH=5;
 reg [2:0] state;reg [1:0] kind; // 0 poll, 1 enter config, 2 analog, 3 exit
 reg [31:0] delay_count,transaction_age;reg [15:0] failures;
 reg [4:0] byte_index,total_bytes;reg [2:0] bit_index;
 reg [7:0] shift_rx,shift_tx;reg [7:0] data[0:20];
 assign busy=(state!=IDLE);
 function [7:0] tx_byte;
 input [1:0] k;input [4:0] n;
 begin
  tx_byte=0;
  if(n==0)tx_byte=8'h01;
  else if(n==1)case(k) 0:tx_byte=8'h42;1,3:tx_byte=8'h43;2:tx_byte=8'h44;endcase
  else if(n==3 && (k==1 || k==2))tx_byte=1;
  else if(n==4 && k==2)tx_byte=3; // analog mode locked; no rumble
  else if(n>=4 && k==3)tx_byte=8'h5a;
 end endfunction
 wire format_ok=(data[2]==8'h5a &&
                 (data[1]==8'h41 || data[1]==8'h73 || data[1]==8'h79));
 wire digital_mode=(data[1]==8'h41);
 wire neutral=(data[3]==8'hff && data[4]==8'hff &&
   (digital_mode || (data[5]>=NEUTRAL_LOW && data[5]<=NEUTRAL_HIGH &&
    data[6]>=NEUTRAL_LOW && data[6]<=NEUTRAL_HIGH &&
    data[7]>=NEUTRAL_LOW && data[7]<=NEUTRAL_HIGH &&
    data[8]>=NEUTRAL_LOW && data[8]<=NEUTRAL_HIGH)));
 task invalidate;
 begin buttons<=0;buttons_raw<=16'hffff;rx<=128;ry<=128;lx<=128;ly<=128;
 receiver_valid<=0;armed<=0;mode_id<=0;end
 endtask
 integer i;
 initial begin
  if(CLK_HZ<400000 || CLK_HZ%100000!=0 || HALF_CYCLES<4 || SETUP_CYCLES<1 || BYTE_GAP_CYCLES<1 || POLL_CYCLES<1 ||
     POWERUP_CYCLES<1 || TIMEOUT_CYCLES<1 || STALE_CYCLES<1 || RECONFIG_ERRORS<1 ||
     RECONFIG_ERRORS>65535 || NEUTRAL_LOW<0 || NEUTRAL_HIGH>255 || NEUTRAL_LOW>NEUTRAL_HIGH)
   $fatal(1,"invalid PS2 timing/neutral parameters");
 end
 always @(posedge clk) begin
  packet_valid<=0;timeout_pulse<=0;
  if(rst) begin
   state<=IDLE;kind<=ANALOG_CONFIG?1:0;delay_count<=POWERUP_CYCLES-1;
   transaction_age<=0;failures<=0;byte_index<=0;total_bytes<=5;bit_index<=0;shift_rx<=0;shift_tx<=0;
   ps2_cmd<=1;ps2_att<=1;ps2_clk<=1;seq<=0;age_cycles<=32'hffffffff;error_count<=0;
   invalidate();for(i=0;i<21;i=i+1)data[i]<=8'hff;
  end else begin
   if(age_cycles!=32'hffffffff)age_cycles<=age_cycles+1;
   if(age_cycles>=STALE_CYCLES-1)invalidate();
   if(state!=IDLE)transaction_age<=transaction_age+1;
   if(state!=IDLE && transaction_age>=TIMEOUT_CYCLES-1)begin
    state<=IDLE;ps2_att<=1;ps2_clk<=1;ps2_cmd<=1;delay_count<=POLL_CYCLES-1;
    kind<=ANALOG_CONFIG?1:0;invalidate();timeout_pulse<=1;
    if(error_count!=32'hffffffff)error_count<=error_count+1;
   end else case(state)
    IDLE:begin
     ps2_att<=1;ps2_clk<=1;ps2_cmd<=1;transaction_age<=0;
     if(delay_count!=0)delay_count<=delay_count-1;
     else begin
      ps2_att<=0;ps2_cmd<=1;byte_index<=0;bit_index<=0;shift_rx<=0;shift_tx<=8'h01;
      total_bytes<=kind==2 || kind==3?9:5;
      for(i=0;i<21;i=i+1)data[i]<=8'hff;
      delay_count<=SETUP_CYCLES-1;state<=SETUP;
     end
    end
    SETUP:if(delay_count!=0)delay_count<=delay_count-1;else begin
     ps2_clk<=0;delay_count<=HALF_CYCLES-1;state<=LOW;
    end
    LOW:if(delay_count!=0)delay_count<=delay_count-1;else begin
     // Sample synchronized DAT after full low settling interval, then raise CLK.
     shift_rx[bit_index]<=dat_sync;ps2_clk<=1;delay_count<=HALF_CYCLES-1;state<=HIGH;
    end
    HIGH:if(delay_count!=0)delay_count<=delay_count-1;else begin
     if(bit_index==7)begin
      data[byte_index]<=shift_rx;
      if(kind==0 && byte_index==1)begin
       case(shift_rx)8'h73:total_bytes<=9;8'h79:total_bytes<=21;default:total_bytes<=5;endcase
      end
      ps2_cmd<=1;
      if(byte_index==total_bytes-1)begin ps2_att<=1;state<=FINISH;end
      else begin byte_index<=byte_index+1;delay_count<=BYTE_GAP_CYCLES-1;state<=GAP;end
     end else begin
      bit_index<=bit_index+1;ps2_cmd<=shift_tx[bit_index+1];ps2_clk<=0;
      delay_count<=HALF_CYCLES-1;state<=LOW;
     end
    end
    GAP:if(delay_count!=0)delay_count<=delay_count-1;else begin
     shift_tx<=tx_byte(kind,byte_index);ps2_cmd<=tx_byte(kind,byte_index)&1;
     bit_index<=0;shift_rx<=0;delay_count<=SETUP_CYCLES-1;state<=SETUP;
    end
    FINISH:begin
     state<=IDLE;delay_count<=POLL_CYCLES-1;
     if(kind!=0)begin kind<=kind==3?0:kind+1;end
     else if(format_ok)begin
      receiver_valid<=1;packet_valid<=1;age_cycles<=0;seq<=seq+1;failures<=0;mode_id<=data[1];
      if((armed && age_cycles<STALE_CYCLES-1) || neutral)begin
       armed<=1;buttons_raw<={data[4],data[3]};buttons<=~{data[4],data[3]};
       rx<=digital_mode?128:data[5];ry<=digital_mode?128:data[6];
       lx<=digital_mode?128:data[7];ly<=digital_mode?128:data[8];
      end else begin armed<=0;buttons_raw<=16'hffff;buttons<=0;rx<=128;ry<=128;lx<=128;ly<=128;end
     end else begin
      invalidate();if(error_count!=32'hffffffff)error_count<=error_count+1;
      if(failures>=RECONFIG_ERRORS-1)begin failures<=0;kind<=ANALOG_CONFIG?1:0;end
      else failures<=failures+1;
     end
    end
    default:begin state<=IDLE;delay_count<=POLL_CYCLES-1;ps2_att<=1;ps2_clk<=1;ps2_cmd<=1;invalidate();end
   endcase
  end
 end
endmodule
