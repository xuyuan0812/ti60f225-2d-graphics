`timescale 1ns/1ps
// RGB565 scanout from the configured framebuffer address.
// Reads 16 words per transaction into a 1024-word dual-clock FIFO.
module ddr_frame_scan #(
    parameter FRAME_BASE=32'h01000000,
    parameter FRAME_WORDS=153600,
    parameter FIFO_BITS=10,
    parameter BURST_BEATS=16
)(
    input wire user_clk, reset_n, ddr_ready, enable,
    input wire pixel_clk, video_de, video_vs,
    output wire display_mode, output wire [23:0] pixel_rgb,
    output wire req_valid, input wire req_ready,
    output wire [31:0] req_addr, output wire [4:0] req_beats,
    input wire rd_valid, output wire rd_ready, input wire [31:0] rd_data,
    input wire rd_last, input wire [1:0] rd_resp,
    input wire rsp_valid, output wire rsp_ready, input wire rsp_error,
    input wire [7:0] rsp_code,
    output wire [31:0] status, output reg [31:0] frame_count,
    output reg [31:0] underflow_count, output reg [31:0] bus_error_count
);
localparam WAIT_FRAME=0, FLUSH=1, FILL=2, REQUEST=3, RESPONSE=4, FINISHED=5;
reg [2:0] state;
reg [3:0] flush_count;
reg fifo_run, restart_pending, seen_frame, ack_frame;
reg [31:0] word_offset;
reg [4:0] beats_reg;
reg bus_fault, frame_fault;
reg vs_prev, frame_toggle, underflow_toggle;
reg mode, frame_ok, active_started, half_word, bad_frame, seen_run_low;
reg [1:0] pixel_reset;
wire pixel_reset_n = pixel_reset[1];
(* async_reg = "true" *) reg [1:0] en_p, ack_p, run_p;
(* async_reg = "true" *) reg [1:0] frame_u, under_u;
reg under_seen;
wire new_frame_p = vs_prev && !video_vs;
wire new_frame_u = frame_u[1] != seen_frame;
wire fifo_reset_n = reset_n && fifo_run;
wire fifo_wr_ready, fifo_rd_valid;
wire [31:0] fifo_rd_data;
wire [FIFO_BITS:0] fifo_used;
wire pixel_available = frame_ok && !bad_frame && run_p[1] && fifo_rd_valid;
wire [15:0] rgb565 = half_word ? fifo_rd_data[31:16] : fifo_rd_data[15:0];
assign display_mode = mode;
assign pixel_rgb = (mode && pixel_available) ?
    {rgb565[15:11],rgb565[15:13],rgb565[10:5],rgb565[10:9],rgb565[4:0],rgb565[4:2]} : 24'd0;
wire fifo_pop = mode && video_de && pixel_available && half_word;
wire fifo_push = state==RESPONSE && rd_valid && rd_ready &&
                 !restart_pending && !new_frame_u && enable && !frame_fault && rd_resp==0;
display_word_fifo #(.ADDR_BITS(FIFO_BITS)) u_pixel_fifo(
    .reset_n(fifo_reset_n), .wr_clk(user_clk), .wr_valid(fifo_push),
    .wr_ready(fifo_wr_ready), .wr_data(rd_data), .wr_used(fifo_used),
    .rd_clk(pixel_clk), .rd_pop(fifo_pop), .rd_valid(fifo_rd_valid), .rd_data(fifo_rd_data)
);
assign req_valid = reset_n && state==REQUEST;
assign req_addr = FRAME_BASE + (word_offset << 2);
assign req_beats = beats_reg;
// Capacity for the complete burst was reserved before issuing the request.
// Even on an error/restart, drain every beat and wait for final result.
assign rd_ready = reset_n && state==RESPONSE;
assign rsp_ready = reset_n && state==RESPONSE;
assign status = {28'd0,bus_fault,(underflow_count!=0),fifo_run,enable};
always @(posedge pixel_clk or negedge reset_n)
    if (!reset_n) pixel_reset<=0;
    else pixel_reset<={pixel_reset[0],1'b1};
always @(posedge pixel_clk or negedge pixel_reset_n) begin
    if (!pixel_reset_n) begin
        en_p<=0; ack_p<=0; run_p<=0; vs_prev<=0; frame_toggle<=0;
        underflow_toggle<=0; mode<=0; frame_ok<=0; active_started<=0;
        half_word<=0; bad_frame<=0; seen_run_low<=0;
    end else begin
        en_p<={en_p[0],enable}; ack_p<={ack_p[0],ack_frame}; run_p<={run_p[0],fifo_run};
        vs_prev<=video_vs;
        if (new_frame_p) begin
            frame_toggle<=!frame_toggle; mode<=en_p[1];
            frame_ok<=0; active_started<=0; half_word<=0; bad_frame<=0;
            seen_run_low<=!run_p[1];
        end else begin
            // Arm only in vertical blank, after this frame's flush acknowledgement.
            if (!run_p[1]) seen_run_low<=1;
            if (!active_started && !video_de && seen_run_low && ack_p[1]==frame_toggle && run_p[1])
                frame_ok<=1;
            if (video_de) begin
                active_started<=1;
                if (mode && !bad_frame) begin
                    if (pixel_available) half_word<=!half_word;
                    else begin
                        bad_frame<=1; underflow_toggle<=!underflow_toggle;
                    end
                end
            end
        end
    end
end
always @(posedge user_clk or negedge reset_n) begin
    if (!reset_n) begin
        state<=WAIT_FRAME; flush_count<=0; fifo_run<=0;
        restart_pending<=0; seen_frame<=0; ack_frame<=0;
        word_offset<=0; beats_reg<=0; bus_fault<=0; frame_fault<=0;
        frame_u<=0; under_u<=0; under_seen<=0;
        frame_count<=0; underflow_count<=0; bus_error_count<=0;
    end else begin
        frame_u<={frame_u[0],frame_toggle}; under_u<={under_u[0],underflow_toggle};
        if (under_u[1]!=under_seen) begin
            under_seen<=under_u[1]; underflow_count<=underflow_count+1;
        end
        if (new_frame_u) begin seen_frame<=frame_u[1]; restart_pending<=1; end
        case (state)
            WAIT_FRAME, FINISHED: begin
                if (!enable) begin fifo_run<=0; restart_pending<=0; end
                else if ((restart_pending || new_frame_u) && ddr_ready) begin
                    fifo_run<=0; flush_count<=0; state<=FLUSH; restart_pending<=0;
                end
            end
            FLUSH: begin
                if (!enable) begin state<=WAIT_FRAME; fifo_run<=0; end
                else if (flush_count==7) begin
                    fifo_run<=1; word_offset<=0; ack_frame<=seen_frame; frame_fault<=0;
                    frame_count<=frame_count+1; state<=FILL;
                end else flush_count<=flush_count+1;
            end
            FILL: begin
                if (!enable) begin fifo_run<=0; state<=WAIT_FRAME; end
                else if (restart_pending || new_frame_u) begin
                    fifo_run<=0; flush_count<=0; restart_pending<=0; state<=FLUSH;
                end else if (word_offset==FRAME_WORDS) state<=FINISHED;
                else if (ddr_ready && fifo_wr_ready && fifo_used <= (1<<FIFO_BITS)-BURST_BEATS) begin
                    beats_reg <= (FRAME_WORDS-word_offset < BURST_BEATS) ? FRAME_WORDS-word_offset : BURST_BEATS;
                    state<=REQUEST;
                end
            end
            REQUEST: if (req_valid && req_ready) state<=RESPONSE;
            RESPONSE: begin
                if (rd_valid && rd_ready && rd_resp!=0) begin bus_fault<=1; frame_fault<=1; end
                if (rsp_valid && rsp_ready) begin
                    if (rsp_error) begin bus_fault<=1; bus_error_count<=bus_error_count+1; end
                    if (!enable) begin fifo_run<=0; state<=WAIT_FRAME; end
                    else if (restart_pending || new_frame_u) begin
                        fifo_run<=0; flush_count<=0; restart_pending<=0; state<=FLUSH;
                    end else if (rsp_error || frame_fault) state<=FINISHED;
                    else begin word_offset<=word_offset+beats_reg; state<=FILL; end
                end
            end
            default: state<=WAIT_FRAME;
        endcase
    end
end
// rd_last/rsp_code are available to waveform diagnostics; the shared engine
// validates RLAST, beat count and response codes before publishing rsp.
endmodule
