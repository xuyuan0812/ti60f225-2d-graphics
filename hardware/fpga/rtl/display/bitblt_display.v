`include "../include/bitblt_regs.vh"
`timescale 1ns/1ps

// Formal display client. Bus requests are never cancelled after VALID; closure
// and flips wait for the result, then a pixel-domain FIFO flush acknowledgement.
// The start mailbox is acknowledged in the pixel domain in vertical blank only.
// Its epoch/flags stay stable until acknowledgement (bundled-data CDC).
module bitblt_display #(
    parameter WIDTH = 640, HEIGHT = 480, FIFO_BITS = 10,
    parameter MAX_BURST_BEATS = 16
)(
    input wire user_clk, reset_n, ddr_ready,
    input wire pixel_clk, video_ready, video_de, video_vs,
    input wire video_vblank, video_flip_window,
    input wire [15:0] apb_paddr,
    input wire apb_psel, apb_penable, apb_pwrite,
    input wire [31:0] apb_pwdata,
    output wire apb_pready, apb_pslverror,
    output reg [31:0] apb_prdata,
    output wire irq, vblank,
    output wire display_mode, output wire [23:0] pixel_rgb,
    output wire req_valid, input wire req_ready,
    output reg [31:0] req_addr, output reg [4:0] req_beats,
    input wire rd_valid, output wire rd_ready,
    input wire [31:0] rd_data, input wire rd_last,
    input wire [1:0] rd_resp,
    input wire rsp_valid, output wire rsp_ready,
    input wire rsp_error, input wire [7:0] rsp_code,
    output wire [31:0] status,
    output reg [31:0] frame_count, flip_count,
    output reg [31:0] underflow_count, bus_error_count
);
localparam OFF=0, WAIT_FRAME=1, SCAN=2, REQUEST=3, RESPONSE=4,
           QUIESCE=5, FLUSH=6, START_WAIT=7, STOP_PIXEL=8;
reg [3:0] state;
reg enable_reg, enabled, active_valid, pending, flip_done, error_reg, underflow;
reg [7:0] error_code;
reg [31:0] next_addr, active_addr, pending_addr, size_reg;
reg [15:0] stride;
reg [5:3] irq_enable;
reg fifo_run, flush_toggle, start_toggle, start_epoch, start_wants_flip;
reg restart_pending;
reg [31:0] row_addr, scan_addr;
reg [15:0] row, words_left;
reg row_phase, have_carry;
reg [15:0] carry;
reg frame_fault;

// All mailbox acknowledgements/flags are held until the next request. Flags
// are sampled one bus cycle after the two-flop acknowledgement synchronizer.
reg frame_toggle, stop_ack, flush_ack, start_ack, start_accepted, flip_accepted;
reg underflow_toggle;
(* async_reg="true", syn_keep="true" *) reg [1:0] frame_s, flush_s, start_s, uf_s, blank_s, ready_s;
(* async_reg="true", syn_keep="true" *) reg [1:0] accepted_s, flipok_s;
(* async_reg="true", syn_keep="true" *) reg [1:0] stop_s;
reg seen_frame, seen_uf;
wire frame_event = frame_s[1] != seen_frame;
wire uf_event = uf_s[1] != seen_uf;
assign vblank = ready_s[1] && blank_s[1];

wire [7:0] offset = apb_paddr[7:0];
wire access = reset_n && apb_psel && apb_penable;
wire selected = apb_paddr[15:8] == 8'h01;
wire aligned = apb_paddr[1:0] == 0;
reg writable, blocked;
always @* begin
    writable=1; blocked=0;
    case (offset)
        `BLT_REG_DISP_CTRL: blocked=pending || (!enable_reg && enabled);
        `BLT_REG_DISP_STATUS, `BLT_REG_DISP_NEXT_ADDR: blocked=pending;
        `BLT_REG_DISP_STRIDE, `BLT_REG_DISP_SIZE:
            blocked=enable_reg || enabled || pending;
        `BLT_REG_DISP_FLIP: blocked=pending || (!enable_reg && enabled);
        `BLT_REG_DISP_IRQ_ENABLE: begin end
        default: writable=0;
    endcase
end
assign apb_pready=1;
assign apb_pslverror=access && (!selected || !aligned ||
                                 (apb_pwrite && (!writable || blocked)));
wire write_fire=access && apb_pwrite && !apb_pslverror;
wire flip_request=write_fire && offset==`BLT_REG_DISP_FLIP && apb_pwdata[0];
wire closing=!enable_reg || !ddr_ready || !ready_s[1] || frame_fault;
assign status={25'd0,active_valid,underflow,error_reg,flip_done,pending,vblank,enabled};
assign irq=reset_n && (|(status[5:3] & irq_enable));
always @* begin
    apb_prdata=0;
    if (reset_n && apb_psel && !apb_pwrite && selected && aligned)
        case(offset)
            `BLT_REG_DISP_CTRL: apb_prdata={31'd0,enable_reg};
            `BLT_REG_DISP_STATUS: apb_prdata=status;
            `BLT_REG_DISP_NEXT_ADDR: apb_prdata=next_addr;
            `BLT_REG_DISP_ACTIVE_ADDR: apb_prdata=active_addr;
            `BLT_REG_DISP_STRIDE: apb_prdata={16'd0,stride};
            `BLT_REG_DISP_SIZE: apb_prdata=size_reg;
            `BLT_REG_DISP_ERROR_CODE: apb_prdata={24'd0,error_code};
            `BLT_REG_DISP_IRQ_ENABLE: apb_prdata={26'd0,irq_enable,3'd0};
            `BLT_REG_DISP_FRAME_COUNT: apb_prdata=frame_count;
            `BLT_REG_DISP_FLIP_COUNT: apb_prdata=flip_count;
            default: begin end
        endcase
end

// The complete bounding rectangle must lie in one graphics slot. 64-bit
// arithmetic prevents multiplication/addition truncation before validation.
wire geometry_ok=size_reg[15:0]==WIDTH && size_reg[31:16]==HEIGHT && stride>=WIDTH;
wire [63:0] span=2*((64'd0+HEIGHT-1)*stride+WIDTH);
wire [63:0] end_addr={32'd0,next_addr}+span;
wire range_ok=(next_addr>=`BLT_FRAME_A_BASE && end_addr<=`BLT_FRAME_B_BASE) ||
              (next_addr>=`BLT_FRAME_B_BASE && end_addr<=`BLT_ASSET_BASE) ||
              (next_addr>=`BLT_ASSET_BASE && end_addr<=`BLT_GRAPHICS_END);
wire [7:0] validation_error=!geometry_ok ? `BLT_HWERR_GEOMETRY :
    next_addr[0] ? `BLT_HWERR_ALIGNMENT : !range_ok ? `BLT_HWERR_RANGE :
    (!ddr_ready || !ready_s[1]) ? `BLT_HWERR_NOT_READY : `BLT_HWERR_NONE;

wire fifo_ready, fifo_valid;
wire [31:0] fifo_data;
wire [FIFO_BITS:0] fifo_used;
wire discard=closing || restart_pending || frame_event;
wire pack_word=!row_phase || have_carry;
wire push=state==RESPONSE && rd_valid && rd_ready && !discard &&
          rd_resp==0 && pack_word;
wire [31:0] packed_word=row_phase ? {rd_data[15:0],carry} : rd_data;
reg half, frame_armed, bad_frame;
wire pop=video_de && frame_armed && !bad_frame && fifo_valid && half;
display_word_fifo #(.ADDR_BITS(FIFO_BITS)) u_fifo(
    .reset_n(reset_n && fifo_run), .wr_clk(user_clk),
    .wr_valid(push), .wr_ready(fifo_ready), .wr_data(packed_word), .wr_used(fifo_used),
    .rd_clk(pixel_clk), .rd_pop(pop), .rd_valid(fifo_valid), .rd_data(fifo_data)
);
assign req_valid=reset_n && state==REQUEST;
assign rd_ready=state==RESPONSE; // Capacity reserved for the whole burst.
assign rsp_ready=state==RESPONSE;
wire [12:0] page_words=(13'd4096-{1'b0,scan_addr[11:0]})>>2;
wire [15:0] max_words=words_left<MAX_BURST_BEATS ? words_left : MAX_BURST_BEATS;
wire [4:0] burst_words=max_words<page_words ? max_words[4:0] : page_words[4:0];
wire [31:0] following_row=row_addr+{15'd0,stride,1'b0};
wire [31:0] selected_base=pending && start_wants_flip && flipok_s[1] ? pending_addr : active_addr;

always @(posedge user_clk or negedge reset_n) begin
    if (!reset_n) begin
        frame_s<=0; flush_s<=0; start_s<=0; uf_s<=0; blank_s<=0; ready_s<=0;
        accepted_s<=0; flipok_s<=0; stop_s<=0; seen_frame<=0; seen_uf<=0;
    end else begin
        frame_s<={frame_s[0],frame_toggle}; flush_s<={flush_s[0],flush_ack};
        start_s<={start_s[0],start_ack}; uf_s<={uf_s[0],underflow_toggle};
        blank_s<={blank_s[0],video_vblank}; ready_s<={ready_s[0],video_ready};
        accepted_s<={accepted_s[0],start_accepted}; flipok_s<={flipok_s[0],flip_accepted};
        stop_s<={stop_s[0],stop_ack};
        seen_frame<=frame_s[1]; seen_uf<=uf_s[1];
    end
end

always @(posedge user_clk or negedge reset_n) begin
    if (!reset_n) begin
        state<=OFF; enable_reg<=0; enabled<=0; active_valid<=0; pending<=0;
        flip_done<=0; error_reg<=0; underflow<=0; error_code<=0;
        next_addr<=0; active_addr<=0; pending_addr<=0; size_reg<=0; stride<=0;
        irq_enable<=0; fifo_run<=0; flush_toggle<=0; start_toggle<=0;
        start_epoch<=0; start_wants_flip<=0; restart_pending<=0;
        row_addr<=0; scan_addr<=0; row<=0; words_left<=0;
        row_phase<=0; have_carry<=0; carry<=0; frame_fault<=0;
        req_addr<=0; req_beats<=0; frame_count<=0; flip_count<=0;
        underflow_count<=0; bus_error_count<=0;
    end else begin
        if (write_fire) case(offset)
            `BLT_REG_DISP_CTRL: begin
                if (!apb_pwdata[0]) enable_reg<=0;
                else if (active_valid && geometry_ok && ddr_ready && ready_s[1])
                    enable_reg<=1;
                else begin error_reg<=1; error_code<=active_valid && geometry_ok ?
                    `BLT_HWERR_NOT_READY : `BLT_HWERR_GEOMETRY; end
            end
            `BLT_REG_DISP_STATUS: begin
                if (apb_pwdata[3]) flip_done<=0;
                if (apb_pwdata[4]) begin error_reg<=0; error_code<=0; end
                if (apb_pwdata[5]) underflow<=0;
            end
            `BLT_REG_DISP_NEXT_ADDR: next_addr<=apb_pwdata;
            `BLT_REG_DISP_STRIDE: begin stride<=apb_pwdata[15:0]; active_valid<=0; end
            `BLT_REG_DISP_SIZE: begin size_reg<=apb_pwdata; active_valid<=0; end
            `BLT_REG_DISP_IRQ_ENABLE: irq_enable<=apb_pwdata[5:3];
            default: begin end
        endcase
        if (flip_request) begin
            flip_done<=0; error_reg<=0; error_code<=0;
            if (validation_error!=0) begin
                error_reg<=1; error_code<=validation_error;
            end else if (!enabled && !enable_reg) begin
                active_addr<=next_addr; active_valid<=1; flip_done<=1;
                flip_count<=flip_count+1'b1;
            end else begin pending<=1; pending_addr<=next_addr; end
        end
        if (frame_event && enabled) begin
            frame_count<=frame_count+1'b1; restart_pending<=1;
        end
        case(state)
            OFF: if (enable_reg) begin
                enabled<=1; frame_fault<=0; state<=WAIT_FRAME;
            end
            WAIT_FRAME: if (closing || frame_event || restart_pending) state<=QUIESCE;
            SCAN: begin
                if (discard) state<=QUIESCE;
                else if (fifo_used+MAX_BURST_BEATS < (1<<FIFO_BITS)) begin
                    req_addr<=scan_addr; req_beats<=burst_words; state<=REQUEST;
                end
            end
            REQUEST: if (req_ready) state<=RESPONSE;
            RESPONSE: begin
                if (rd_valid && !discard) begin
                    if (rd_resp!=0) frame_fault<=1;
                    if (row_phase) begin carry<=rd_data[31:16]; have_carry<=1; end
                end
                if (rsp_valid) begin
                    if (rsp_error || frame_fault) begin
                        enable_reg<=0; frame_fault<=1; error_reg<=1;
                        error_code<=`BLT_HWERR_BUS; bus_error_count<=bus_error_count+1'b1;
                        state<=QUIESCE;
                    end else if (discard) state<=QUIESCE;
                    else if (words_left==req_beats) begin
                        if (row==HEIGHT-1) state<=WAIT_FRAME;
                        else begin
                            row<=row+1'b1; row_addr<=following_row;
                            scan_addr<={following_row[31:2],2'b00};
                            row_phase<=following_row[1]; have_carry<=0;
                            words_left<=(WIDTH+following_row[1]+1)>>1;
                            state<=SCAN;
                        end
                    end else begin
                        scan_addr<=scan_addr+{25'd0,req_beats,2'd0};
                        words_left<=words_left-req_beats; state<=SCAN;
                    end
                end
            end
            QUIESCE: begin
                flush_toggle<=!flush_toggle; state<=STOP_PIXEL;
            end
            STOP_PIXEL: if (stop_s[1]==flush_toggle) begin fifo_run<=0; state<=FLUSH; end
            FLUSH: if (flush_s[1]==flush_toggle) begin
                if (closing) begin
                    enable_reg<=0; enabled<=0; pending<=0; state<=OFF;
                end else begin
                    start_epoch<=frame_s[1]; start_wants_flip<=pending;
                    start_toggle<=!start_toggle; restart_pending<=0; state<=START_WAIT;
                end
            end
            START_WAIT: if (start_s[1]==start_toggle) begin
                if (closing) state<=QUIESCE;
                else if (accepted_s[1] && start_epoch==frame_s[1] && !frame_event) begin
                    if (pending && start_wants_flip && flipok_s[1]) begin
                        active_addr<=pending_addr; pending<=0; flip_done<=1;
                        flip_count<=flip_count+1'b1;
                    end
                    row_addr<=selected_base; scan_addr<={selected_base[31:2],2'd0};
                    row<=0; words_left<=(WIDTH+selected_base[1]+1)>>1;
                    row_phase<=selected_base[1]; have_carry<=0;
                    fifo_run<=1; restart_pending<=0; state<=SCAN;
                end else state<=WAIT_FRAME;
            end
            default: state<=QUIESCE;
        endcase
        if (enabled && (!ddr_ready || !ready_s[1])) begin
            enable_reg<=0; error_reg<=1; error_code<=`BLT_HWERR_NOT_READY;
        end
        if (uf_event) begin underflow<=1; underflow_count<=underflow_count+1'b1; end
    end
end

(* async_reg="true", syn_keep="true" *) reg [1:0] enable_p, active_p, run_p, flush_p, start_p, epoch_p;
(* async_reg="true", syn_keep="true" *) reg [1:0] pixel_reset;
wire pixel_reset_n=pixel_reset[1];
always @(posedge pixel_clk or negedge reset_n)
    if (!reset_n) pixel_reset<=0;
    else pixel_reset<={pixel_reset[0],1'b1};
reg blank_d, active_started, scan_frame;
wire new_frame=video_ready && video_vblank && !blank_d;
wire [15:0] pixel=half ? fifo_data[31:16] : fifo_data[15:0];
assign display_mode=active_p[1] || enable_p[1];
assign pixel_rgb=enable_p[1] && frame_armed && !bad_frame && fifo_valid ?
    {pixel[15:11],pixel[15:13],pixel[10:5],pixel[10:9],pixel[4:0],pixel[4:2]} : 24'd0;
always @(posedge pixel_clk or negedge pixel_reset_n) begin
    if (!pixel_reset_n) begin
        enable_p<=0; active_p<=0; run_p<=0; flush_p<=0; start_p<=0; epoch_p<=0; scan_frame<=0;
        blank_d<=0; active_started<=0; frame_toggle<=0; stop_ack<=0; flush_ack<=0; start_ack<=0;
        start_accepted<=0; flip_accepted<=0; underflow_toggle<=0;
        frame_armed<=0; half<=0; bad_frame<=0;
    end else begin
        enable_p<={enable_p[0],enable_reg}; active_p<={active_p[0],active_valid};
        run_p<={run_p[0],fifo_run}; flush_p<={flush_p[0],flush_toggle};
        start_p<={start_p[0],start_toggle}; epoch_p<={epoch_p[0],start_epoch};
        blank_d<=video_ready && video_vblank;
        if (video_de) active_started<=1;
        if (new_frame) begin
            frame_toggle<=!frame_toggle; active_started<=0;
            frame_armed<=0; half<=0; bad_frame<=0; scan_frame<=enable_p[1];
        end
        if (!enable_p[1] || !video_ready) begin frame_armed<=0; half<=0; scan_frame<=0; end
        if (flush_p[1]!=stop_ack) begin
            frame_armed<=0; half<=0; scan_frame<=0; stop_ack<=flush_p[1];
        end
        if (flush_p[1]!=flush_ack && !run_p[1]) begin
            frame_armed<=0; half<=0; flush_ack<=flush_p[1];
        end
        if (start_p[1]!=start_ack) begin
            start_ack<=start_p[1]; start_accepted<=0; flip_accepted<=0;
            if (enable_p[1] && video_ready && video_vblank && !video_de &&
                !active_started && !new_frame && epoch_p[1]==frame_toggle) begin
                start_accepted<=1; flip_accepted<=video_flip_window;
                frame_armed<=1; half<=0; bad_frame<=0; scan_frame<=1;
            end
        end
        if (video_de && enable_p[1] && scan_frame && flush_p[1]==stop_ack && !new_frame && !bad_frame) begin
            if (frame_armed && fifo_valid) half<=!half;
            else begin
                bad_frame<=1; frame_armed<=0; underflow_toggle<=!underflow_toggle;
            end
        end
    end
end
// rd_last/rsp_code are checked and translated by the shared AXI executor.
endmodule
