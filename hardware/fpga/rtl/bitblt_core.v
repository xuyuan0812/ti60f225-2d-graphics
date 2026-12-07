//***************************************************************/
// Module Name   : bitblt_core.v
// Abstract      : BitBlt compute core (FILL / COPY / COLORKEY / ALPHA / KEY_ALPHA)
//                 Pure client of bitblt_axi_engine.v
//
// Commands:
//   0x01 FILL        solid rectangle fill
//   0x02 COPY        rectangle copy (no overlap)
//   0x03 COLORKEY    copy, skipping pixels equal to COLORKEY
//   0x04 ALPHA       dst = blend(src, dst, ALPHA)
//   0x05 KEY_ALPHA   key first, then blend
// Anything else -> COMMAND(1).
//
// The engine accepts only one outstanding transaction, so a copy-family task
// works per pixel chunk: read source (and, for blending, destination) into a
// byte buffer, then write the chunk back with per-byte wstrb, reconciling
// source/destination half-word alignment and per-pixel keying.
//
// Status: the published done/error are LEVEL outputs. They stay high until
// either (a) the APB layer clears them via status_clr (a STATUS.DONE/ERROR W1C
// write), or (b) the next accepted start latches a new task. status_clr forces
// them low in the SAME cycle, so a cleared status is NOT re-set by a still-high
// register and an APB latch with "set priority" still clears; each new failing
// task then re-raises error from 0, so consecutive illegal commands are
// reported separately. status_clr is ignored while busy.
//
// Rectangles are validated against FRAME_A, FRAME_B or ASSET bounds.
// Each rectangle is contained in a single slot.
// Boundary violations return RANGE(4) before DDR submission.
// Source and destination slots are selected independently.
//***************************************************************/
`include "include/bitblt_regs.vh"
`timescale 1ps/1ps

module bitblt_core #
(
    parameter                       MAX_BURST_BEATS = `BLT_DMA_MAX_BEATS,
    parameter EXTENDED_READS=0
)
(
    // Clock, reset and platform status
    input  wire                     user_clk,
    input  wire                     dma_rst_n,
    input  wire                     ddr_ready,

    // Upstream latched command and parameters (no APB here)
    input  wire [7:0]               cmd,
    input  wire [31:0]              src_addr,      // ignored by FILL
    input  wire [31:0]              dst_addr,
    input  wire [15:0]              w,             // pixels
    input  wire [15:0]              h,             // pixels
    input  wire [15:0]              src_stride,    // ignored by FILL
    input  wire [15:0]              dst_stride,    // pixels
    input  wire [15:0]              color,         // FILL colour, RGB565
    input  wire [15:0]              colorkey,      // COLORKEY / KEY_ALPHA
    input  wire [7:0]               alpha,         // ALPHA / KEY_ALPHA
    input  wire                     start,         // one-cycle pulse
    input  wire                     status_clr,    // high: clear DONE/ERROR/ERROR_CODE
                                                   // (APB STATUS W1C); ignored while busy

    output wire                     busy,
    output wire                     done,          // = done_r, forced low while status_clr
    output wire                     error,         // = error_r, forced low while status_clr
    output reg  [7:0]               error_code,

    // Engine client: request
    output wire                     req_valid,
    input  wire                     req_ready,
    output wire                     req_write,
    output wire [31:0]              req_addr,
    output wire [4:0]               req_beats,

    // Engine client: write data
    output wire                     wr_valid,
    input  wire                     wr_ready,
    output wire [31:0]              wr_data,
    output wire [3:0]               wr_strb,
    output wire                     wr_last,

    // Engine client: read data
    input  wire                     rd_valid,
    input  wire [31:0]              rd_data,
    input  wire                     rd_last,
    input  wire [1:0]               rd_resp,
    output wire                     rd_ready,

    // Engine client: transaction result
    input  wire                     rsp_valid,
    output wire                     rsp_ready,
    input  wire                     rsp_error,
    input  wire [7:0]               rsp_code
);

// State encoding
localparam [2:0] S_IDLE   = 3'd0;
localparam [2:0] S_REQ    = 3'd1;
localparam [2:0] S_STREAM = 3'd2;
localparam [2:0] S_WAIT   = 3'd3;
localparam [2:0] S_DONE   = 3'd4;
localparam [2:0] S_ERR    = 3'd5;
localparam [2:0] S_RD     = 3'd6;
localparam [2:0] S_BLEND  = 3'd7;  // latch one beat's operands before Alpha

// Copy phases
localparam [1:0] PH_SRC = 2'd0;   // read source
localparam [1:0] PH_DST = 2'd1;   // read destination (blend only)
localparam [1:0] PH_WR  = 2'd2;   // write destination

localparam [16:0] MB = MAX_BURST_BEATS;

reg  [2:0]  state;
reg         start_d;

// Latched parameters
reg  [7:0]  cmd_r;
reg  [31:0] src_addr_r;
reg  [31:0] dst_addr_r;
reg  [15:0] w_r;
reg  [15:0] h_r;
reg  [15:0] src_stride_r;
reg  [15:0] dst_stride_r;
reg  [15:0] color_r;
reg  [15:0] colorkey_r;
reg  [7:0]  alpha_r;
reg         copy_r;                 // task uses src/dst (0x02..0x05)
reg         blend_r;                // 0x04 / 0x05
reg         key_r;                  // 0x03 / 0x05

// FILL traversal state
reg  [15:0] row_y;
reg  [31:0] row_start;
reg  [16:0] word_k;

// Copy traversal state
reg  [15:0] cp_y;
reg  [31:0] cp_src_row;
reg  [31:0] cp_dst_row;
reg  [16:0] cp_px;                  // pixel offset within the row
reg  [1:0]  cp_phase;               // PH_SRC / PH_DST / PH_WR
reg  [16:0] cp_word_off;            // words consumed in current phase

// Byte assembly buffer: [0:63] source, [64:127] destination
reg  [7:0]  bbuf [0:127];

// Current transaction
reg  [31:0] req_addr_r;
reg  [4:0]  req_beats_r;
reg  [4:0]  beat_i;
reg  [4:0]  rd_i;

wire start_pulse = start & ~start_d;

//-----------------------------------------------------------------
// Result registers (level, held until cleared)
//-----------------------------------------------------------------
// The published outputs are gated low while status_clr is asserted, so a
// STATUS W1C takes effect in the SAME cycle the APB layer issues it. That
// matters because an APB latch that gives priority to "set" (the priority the
// map specifies for DISP_STATUS) would otherwise be pinned at 1 forever: the
// core level is still high on the clear cycle.
// They are ALSO gated low during the start pulse, which (a) makes "cleared by
// the next start" true at the signal level too, and (b) guarantees every task
// raises done/error as a fresh 0->1 edge, so consecutive illegal commands are
// separate events for ANY APB latch.
reg         done_r;
reg         error_r;
wire        result_clr = status_clr | start_pulse;
assign done  = done_r  & ~result_clr;
assign error = error_r & ~result_clr;

//-----------------------------------------------------------------
// ALPHA blend: out = (src*A + dst*(255-A) + 127) / 255 per channel
//-----------------------------------------------------------------
function [15:0] blend16;
    input [15:0] s;
    input [15:0] d;
    input [7:0]  a;
    reg   [7:0]  ia;
    reg   [15:0] xr, xg, xb;
    reg   [7:0]  rr, gg, bb;
begin
    ia = 8'd255 - a;
    // operands widened explicitly: a 5/6-bit channel times an 8-bit weight
    // needs more than 8 bits, do not rely on context-determined sizing
    xr = ({11'd0, s[15:11]} * {8'd0, a}) + ({11'd0, d[15:11]} * {8'd0, ia}) + 16'd127;
    xg = ({10'd0, s[10:5]}  * {8'd0, a}) + ({10'd0, d[10:5]}  * {8'd0, ia}) + 16'd127;
    xb = ({11'd0, s[4:0]}   * {8'd0, a}) + ({11'd0, d[4:0]}   * {8'd0, ia}) + 16'd127;
    rr = xr / 16'd255;
    gg = xg / 16'd255;
    bb = xb / 16'd255;
    blend16 = {rr[4:0], gg[5:0], bb[4:0]};
end
endfunction

//-----------------------------------------------------------------
// Task-level validation (priority 1 -> 2 -> 3 -> 4 -> 5 -> 7)
//-----------------------------------------------------------------
wire is_fill = (cmd == `BLT_CMD_FILL);
wire is_copf = (cmd >= `BLT_CMD_COPY) && (cmd <= `BLT_CMD_KEY_ALPHA);

// For h>=1: rows<=65534 and area<=65535*65535<2^32.
// A 32-bit address plus twice that area needs at most34 bits. Height0
// is rejected by the higher-priority geometry check before any DDR access;
// its wrapped intermediate value is deliberately not used for acceptance.
// Keep the input-width bound explicit to avoid a64-bit DSP cascade.
wire [15:0] rows_m1  = h - 16'd1;
wire [31:0] dst_area = (rows_m1 * dst_stride) + {16'd0, w};
wire [31:0] src_area = (rows_m1 * src_stride) + {16'd0, w};
wire [33:0] dst_env  = {2'd0, dst_addr} + {1'b0, dst_area, 1'b0};
wire [33:0] src_env  = {2'd0, src_addr} + {1'b0, src_area, 1'b0};

wire cmd_bad     = !(is_fill || is_copf);
wire geom_bad    = (w == 16'd0) || (h == 16'd0) || (dst_stride < w) ||
                   (is_copf && (src_stride < w));
wire align_bad   = dst_addr[0] || (is_copf && src_addr[0]);
// A rectangle must lie entirely inside ONE frame slot (FRAME_A / FRAME_B /
// ASSET); otherwise the whole task is rejected up front with RANGE(4) and no
// DDR access happens at all (the engine's per-request slot check would only
// catch it after part of the rectangle had already been written).
wire [31:0] dst_slot_end = (dst_addr < `BLT_FRAME_B_BASE) ? `BLT_FRAME_B_BASE :
                           (dst_addr < `BLT_ASSET_BASE)   ? `BLT_ASSET_BASE   :
                                                            `BLT_GRAPHICS_END;
wire [31:0] src_slot_end = (src_addr < `BLT_FRAME_B_BASE) ? `BLT_FRAME_B_BASE :
                           (src_addr < `BLT_ASSET_BASE)   ? `BLT_ASSET_BASE   :
                                                            `BLT_GRAPHICS_END;

wire source_legacy_ok = src_addr>=`BLT_FRAME_A_BASE && src_env<={2'd0,src_slot_end};
wire source_extended_ok = EXTENDED_READS &&
    ((src_addr>=32'h00001000 && src_env<=34'h00400000) ||
     (src_addr>=32'h04000000 && src_env<=34'h08000000));
wire range_bad = (dst_addr<`BLT_FRAME_A_BASE) || (dst_env>{2'd0,dst_slot_end}) ||
                 (is_copf && !source_legacy_ok && !source_extended_ok);
wire overlap_bad = is_copf &&
                   !((src_env <= {2'd0, dst_addr}) ||
                     (dst_env <= {2'd0, src_addr}));
wire ready_bad   = !ddr_ready;

wire [7:0] verr =
    cmd_bad     ? `BLT_HWERR_COMMAND   :
    geom_bad    ? `BLT_HWERR_GEOMETRY  :
    align_bad   ? `BLT_HWERR_ALIGNMENT :
    range_bad   ? `BLT_HWERR_RANGE     :
    overlap_bad ? `BLT_HWERR_OVERLAP   :
    ready_bad   ? `BLT_HWERR_NOT_READY :
                  `BLT_HWERR_NONE;

//-----------------------------------------------------------------
// FILL geometry
//-----------------------------------------------------------------
wire [31:0] f_len   = {15'd0, w_r, 1'b0};
wire [31:0] f_end   = row_start + f_len;
wire [31:0] f_al    = {row_start[31:2], 2'b00};
wire [31:0] f_span  = f_len + {30'd0, row_start[1:0]};
wire [16:0] f_words = (f_span + 32'd3) >> 2;

wire [31:0] f_addr  = f_al + {13'd0, word_k, 2'b00};
wire [16:0] f_rem   = f_words - word_k;
wire [16:0] f_pg    = (13'd4096 - f_addr[11:0]) >> 2;
wire [16:0] f_l1    = (f_rem < MB) ? f_rem : MB;
wire [16:0] f_l2    = (f_l1  < f_pg) ? f_l1  : f_pg;
wire [4:0]  f_beats = f_l2[4:0];

//-----------------------------------------------------------------
// Copy chunk geometry
//-----------------------------------------------------------------
wire [31:0] cp_s_lo  = cp_src_row + {15'd0, cp_px, 1'b0};
wire [31:0] cp_d_lo  = cp_dst_row + {15'd0, cp_px, 1'b0};
wire [31:0] cp_s_al  = {cp_s_lo[31:2], 2'b00};
wire [31:0] cp_d_al  = {cp_d_lo[31:2], 2'b00};
wire [1:0]  cp_off_s = cp_s_lo[1:0];
wire [1:0]  cp_off_d = cp_d_lo[1:0];

wire [16:0] cp_rem    = w_r - cp_px;
wire [31:0] cp_mb_s32 = ((MB << 2) - {30'd0, cp_off_s}) >> 1;
wire [31:0] cp_mb_d32 = ((MB << 2) - {30'd0, cp_off_d}) >> 1;
wire [16:0] cp_mb_s   = cp_mb_s32[16:0];
wire [16:0] cp_mb_d   = cp_mb_d32[16:0];
wire [16:0] cp_q1     = (cp_rem < cp_mb_s) ? cp_rem : cp_mb_s;
wire [16:0] cp_q2     = (cp_q1  < cp_mb_d) ? cp_q1  : cp_mb_d;
wire [16:0] cp_m      = (cp_q2  < 17'd30)  ? cp_q2  : 17'd30;

wire [31:0] cp_d_hi   = cp_d_lo + ({15'd0, cp_m} << 1);
wire [31:0] cp_span_s = {30'd0, cp_off_s} + ({15'd0, cp_m} << 1);
wire [31:0] cp_span_d = {30'd0, cp_off_d} + ({15'd0, cp_m} << 1);
wire [16:0] cp_R      = (cp_span_s + 32'd3) >> 2;
wire [16:0] cp_W      = (cp_span_d + 32'd3) >> 2;

wire [16:0] cp_total = (cp_phase == PH_SRC) ? cp_R : cp_W;
wire [31:0] cp_al    = (cp_phase == PH_SRC) ? cp_s_al : cp_d_al;
wire [31:0] cp_addr  = cp_al + {14'd0, cp_word_off, 2'b00};
wire [16:0] cp_left  = cp_total - cp_word_off;
wire [16:0] cp_pg    = (13'd4096 - cp_addr[11:0]) >> 2;
wire [16:0] cp_l1    = (cp_left < MB) ? cp_left : MB;
wire [16:0] cp_l2    = (cp_l1   < cp_pg) ? cp_l1 : cp_pg;
wire [4:0]  cp_beats = cp_l2[4:0];

//-----------------------------------------------------------------
// Engine client outputs
//-----------------------------------------------------------------
assign req_valid = (state == S_REQ);
assign req_write = copy_r ? (cp_phase == PH_WR) : 1'b1;
assign req_addr  = copy_r ? cp_addr  : f_addr;
assign req_beats = copy_r ? cp_beats : f_beats;

assign wr_valid  = (state == S_STREAM);
assign wr_last   = (beat_i == (req_beats_r - 5'd1));

wire [31:0] beat_addr = req_addr_r + {25'd0, beat_i, 2'b00};

// FILL write data / strb
wire [32:0] fa33 = {1'b0, beat_addr};
wire [32:0] fs33 = {1'b0, row_start};
wire [32:0] fe33 = {1'b0, f_end};
wire [3:0] fill_strb = {
    (fa33 + 33'd3 >= fs33) && (fa33 + 33'd3 < fe33),
    (fa33 + 33'd2 >= fs33) && (fa33 + 33'd2 < fe33),
    (fa33 + 33'd1 >= fs33) && (fa33 + 33'd1 < fe33),
    (fa33 + 33'd0 >= fs33) && (fa33 + 33'd0 < fe33)
};

// Copy write data / strb
wire [32:0] ca33 = {1'b0, beat_addr};
wire [32:0] cl33 = {1'b0, cp_d_lo};
wire [32:0] ch33 = {1'b0, cp_d_hi};
wire cs0x = (ca33 + 33'd0 >= cl33) && (ca33 + 33'd0 < ch33);
wire cs1x = (ca33 + 33'd1 >= cl33) && (ca33 + 33'd1 < ch33);
wire cs2x = (ca33 + 33'd2 >= cl33) && (ca33 + 33'd2 < ch33);
wire cs3x = (ca33 + 33'd3 >= cl33) && (ca33 + 33'd3 < ch33);

// byte indices: source buffer at 0, destination buffer at 64
wire [7:0]  wr_off = {3'd0, (cp_word_off[4:0] + beat_i), 2'b00};
wire [7:0]  i_s0   = {6'd0, cp_off_s} + wr_off - {6'd0, cp_off_d};
wire [7:0]  i_s1   = i_s0 + 8'd1;
wire [7:0]  i_s2   = i_s0 + 8'd2;
wire [7:0]  i_s3   = i_s0 + 8'd3;
wire [7:0]  i_d0   = wr_off + 8'd64;
wire [7:0]  i_d1   = i_d0 + 8'd1;
wire [7:0]  i_d2   = i_d0 + 8'd2;
wire [7:0]  i_d3   = i_d0 + 8'd3;

wire [15:0] s_lo = {bbuf[i_s1[6:0]], bbuf[i_s0[6:0]]};
wire [15:0] s_hi = {bbuf[i_s3[6:0]], bbuf[i_s2[6:0]]};
wire [15:0] d_lo = {bbuf[i_d1[6:0]], bbuf[i_d0[6:0]]};
wire [15:0] d_hi = {bbuf[i_d3[6:0]], bbuf[i_d2[6:0]]};

// ADV2: separate byte selection from the Alpha DSP/divide path.
// Only blend-family writes use this stage. Hold operands through back-pressure.
reg [15:0] blend_s_lo, blend_s_hi, blend_d_lo, blend_d_hi;
wire [15:0] o_lo = blend_r ? blend16(blend_s_lo, blend_d_lo, alpha_r) : s_lo;
wire [15:0] o_hi = blend_r ? blend16(blend_s_hi, blend_d_hi, alpha_r) : s_hi;
wire k_lo = key_r && (s_lo == colorkey_r);
wire k_hi = key_r && (s_hi == colorkey_r);

wire m0 = cs0x && !k_lo;
wire m1 = cs1x && !k_lo;
wire m2 = cs2x && !k_hi;
wire m3 = cs3x && !k_hi;

wire [7:0] cb0 = m0 ? o_lo[7:0]  : 8'h00;
wire [7:0] cb1 = m1 ? o_lo[15:8] : 8'h00;
wire [7:0] cb2 = m2 ? o_hi[7:0]  : 8'h00;
wire [7:0] cb3 = m3 ? o_hi[15:8] : 8'h00;

assign wr_data = copy_r ? {cb3, cb2, cb1, cb0} : {color_r, color_r};
assign wr_strb = copy_r ? {m3, m2, m1, m0} : fill_strb;

assign rd_ready  = (state == S_RD);
assign rsp_ready = (state == S_RD) || (state == S_BLEND) ||
                   (state == S_STREAM) || (state == S_WAIT);
assign busy      = (state == S_REQ) || (state == S_RD) || (state == S_BLEND) ||
                   (state == S_STREAM) || (state == S_WAIT);

// read assembly: source buffer at 0, destination buffer at 64
wire [7:0]  rd_woff = {3'd0, (cp_word_off[4:0] + rd_i), 2'b00};
wire [7:0]  rd_base = (cp_phase == PH_SRC) ? 8'd0 : 8'd64;
wire [7:0]  rd_widx = rd_base + rd_woff;

//-----------------------------------------------------------------
// FSM
//-----------------------------------------------------------------
always @(posedge user_clk or negedge dma_rst_n) begin
    if (!dma_rst_n) begin
        state        <= S_IDLE;
        start_d      <= 1'b0;
        done_r       <= 1'b0;
        error_r      <= 1'b0;
        error_code   <= `BLT_HWERR_NONE;
        cmd_r        <= 8'd0;
        src_addr_r   <= 32'd0;
        dst_addr_r   <= 32'd0;
        w_r          <= 16'd0;
        h_r          <= 16'd0;
        src_stride_r <= 16'd0;
        dst_stride_r <= 16'd0;
        color_r      <= 16'd0;
        colorkey_r   <= 16'd0;
        alpha_r      <= 8'd0;
        copy_r       <= 1'b0;
        blend_r      <= 1'b0;
        key_r        <= 1'b0;
        row_y        <= 16'd0;
        row_start    <= 32'd0;
        word_k       <= 17'd0;
        cp_y         <= 16'd0;
        cp_src_row   <= 32'd0;
        cp_dst_row   <= 32'd0;
        cp_px        <= 17'd0;
        cp_phase     <= PH_SRC;
        cp_word_off  <= 17'd0;
        req_addr_r   <= 32'd0;
        req_beats_r  <= 5'd0;
        beat_i       <= 5'd0;
        rd_i         <= 5'd0;
        blend_s_lo   <= 16'd0;
        blend_s_hi   <= 16'd0;
        blend_d_lo   <= 16'd0;
        blend_d_hi   <= 16'd0;
    end else begin
        start_d <= start;

        case (state)
            S_IDLE, S_DONE, S_ERR: begin
                if (start_pulse) begin
                    cmd_r        <= cmd;
                    src_addr_r   <= src_addr;
                    dst_addr_r   <= dst_addr;
                    w_r          <= w;
                    h_r          <= h;
                    src_stride_r <= src_stride;
                    dst_stride_r <= dst_stride;
                    color_r      <= color;
                    colorkey_r   <= colorkey;
                    alpha_r      <= alpha;
                    copy_r       <= is_copf;
                    blend_r      <= (cmd == `BLT_CMD_ALPHA) ||
                                    (cmd == `BLT_CMD_KEY_ALPHA);
                    key_r        <= (cmd == `BLT_CMD_COLORKEY) ||
                                    (cmd == `BLT_CMD_KEY_ALPHA);

                    if (verr != `BLT_HWERR_NONE) begin
                        done_r       <= 1'b0;
                        error_r      <= 1'b1;
                        error_code <= verr;
                        state      <= S_ERR;
                    end else begin
                        done_r       <= 1'b0;
                        error_r      <= 1'b0;
                        error_code <= `BLT_HWERR_NONE;
                        row_y      <= 16'd0;
                        row_start  <= dst_addr;
                        word_k     <= 17'd0;
                        cp_y       <= 16'd0;
                        cp_src_row <= src_addr;
                        cp_dst_row <= dst_addr;
                        cp_px      <= 17'd0;
                        cp_phase   <= PH_SRC;
                        cp_word_off<= 17'd0;
                        state      <= S_REQ;
                    end
                end else if (status_clr) begin
                    // APB W1C of STATUS.DONE / STATUS.ERROR. Dropping the level
                    // here is what prevents an immediately re-set status, and
                    // makes the next failing task a fresh 0->1 edge.
                    done_r       <= 1'b0;
                    error_r      <= 1'b0;
                    error_code <= `BLT_HWERR_NONE;
                    state      <= S_IDLE;
                end
            end

            S_REQ: begin
                if (req_valid && req_ready) begin
                    req_addr_r  <= req_addr;
                    req_beats_r <= req_beats;
                    beat_i      <= 5'd0;
                    rd_i        <= 5'd0;
                    state       <= (copy_r && (cp_phase != PH_WR)) ? S_RD :
                                   (blend_r ? S_BLEND : S_STREAM);
                end
            end

            S_RD: begin
                if (rsp_valid) begin
                    done_r       <= 1'b0;
                    error_r      <= 1'b1;
                    error_code <= rsp_error ? rsp_code : `BLT_HWERR_BUS;
                    state      <= S_ERR;
                end else if (rd_valid && rd_ready) begin
                    bbuf[rd_widx + 8'd0] <= rd_data[7:0];
                    bbuf[rd_widx + 8'd1] <= rd_data[15:8];
                    bbuf[rd_widx + 8'd2] <= rd_data[23:16];
                    bbuf[rd_widx + 8'd3] <= rd_data[31:24];
                    if (rd_i == (req_beats_r - 5'd1))
                        state <= S_WAIT;
                    else
                        rd_i <= rd_i + 5'd1;
                end
            end

            S_BLEND: begin
                // A rejected write request can return here before any W beat.
                if (rsp_valid) begin
                    done_r     <= 1'b0;
                    error_r    <= 1'b1;
                    error_code <= rsp_error ? rsp_code : `BLT_HWERR_BUS;
                    state      <= S_ERR;
                end else begin
                    blend_s_lo <= s_lo;
                    blend_s_hi <= s_hi;
                    blend_d_lo <= d_lo;
                    blend_d_hi <= d_hi;
                    state      <= S_STREAM;
                end
            end

            S_STREAM: begin
                if (rsp_valid) begin
                    done_r       <= 1'b0;
                    error_r      <= 1'b1;
                    error_code <= rsp_error ? rsp_code : `BLT_HWERR_BUS;
                    state      <= S_ERR;
                end else if (wr_valid && wr_ready) begin
                    if (beat_i == (req_beats_r - 5'd1))
                        state <= S_WAIT;
                    else begin
                        beat_i <= beat_i + 5'd1;
                        if (blend_r)
                            state <= S_BLEND;
                    end
                end
            end

            S_WAIT: begin
                if (rsp_valid) begin
                    if (rsp_error) begin
                        done_r       <= 1'b0;
                        error_r      <= 1'b1;
                        error_code <= rsp_code;
                        state      <= S_ERR;
                    end else if (!copy_r) begin
                        // ---------------- FILL advance ----------------
                        word_k <= word_k + {12'd0, req_beats_r};
                        if ((word_k + {12'd0, req_beats_r}) >= f_words) begin
                            if (row_y == (h_r - 16'd1)) begin
                                done_r       <= 1'b1;
                                error_r      <= 1'b0;
                                state <= S_DONE;
                            end else begin
                                row_y     <= row_y + 16'd1;
                                row_start <= row_start + {15'd0, dst_stride_r, 1'b0};
                                word_k    <= 17'd0;
                                state     <= S_REQ;
                            end
                        end else begin
                            state <= S_REQ;
                        end
                    end else if (cp_phase == PH_SRC) begin
                        // ---------------- COPY: source read ----------------
                        if ((cp_word_off + {12'd0, req_beats_r}) >= cp_R) begin
                            cp_phase    <= blend_r ? PH_DST : PH_WR;
                            cp_word_off <= 17'd0;
                        end else begin
                            cp_word_off <= cp_word_off + {12'd0, req_beats_r};
                        end
                        state <= S_REQ;
                    end else if (cp_phase == PH_DST) begin
                        // ---------------- COPY: destination read ----------------
                        if ((cp_word_off + {12'd0, req_beats_r}) >= cp_W) begin
                            cp_phase    <= PH_WR;
                            cp_word_off <= 17'd0;
                        end else begin
                            cp_word_off <= cp_word_off + {12'd0, req_beats_r};
                        end
                        state <= S_REQ;
                    end else begin
                        // ---------------- COPY: write ----------------
                        if ((cp_word_off + {12'd0, req_beats_r}) < cp_W) begin
                            cp_word_off <= cp_word_off + {12'd0, req_beats_r};
                            state       <= S_REQ;
                        end else if ((cp_px + cp_m) >= w_r) begin
                            if (cp_y == (h_r - 16'd1)) begin
                                done_r       <= 1'b1;
                                error_r      <= 1'b0;
                                state <= S_DONE;
                            end else begin
                                cp_y       <= cp_y + 16'd1;
                                cp_src_row <= cp_src_row + {15'd0, src_stride_r, 1'b0};
                                cp_dst_row <= cp_dst_row + {15'd0, dst_stride_r, 1'b0};
                                cp_px      <= 17'd0;
                                cp_phase   <= PH_SRC;
                                cp_word_off<= 17'd0;
                                state      <= S_REQ;
                            end
                        end else begin
                            cp_px       <= cp_px + cp_m;
                            cp_phase    <= PH_SRC;
                            cp_word_off <= 17'd0;
                            state       <= S_REQ;
                        end
                    end
                end
            end

            default: begin
                state <= S_IDLE;
            end
        endcase
    end
end

endmodule

// Exact Q16 nearest sampling of a16x16 RGB565 texture. Queue-only prototype.
// The source/version pair identifies immutable pixels; bump version after any
// source modification. Four textures are cached after complete DMA responses.
// Destination writes retain key pixels through byte strobes, without a read.
`include "include/bitblt_regs.vh"
`timescale 1ps/1ps
module bitblt_affine_source_core(
 input wire user_clk,dma_rst_n,ddr_ready,start,status_clr,cache_invalidate,
 input wire [31:0] src_addr,dst_addr,source_version,
 input wire [15:0] w,h,dst_stride,colorkey,
 input wire signed [31:0] qa,qb,qc,qd,qe,qf,
 output wire busy,done,error,output reg [7:0] error_code,
 output wire req_valid,input wire req_ready,output wire req_write,
 output wire [31:0] req_addr,output wire [4:0] req_beats,
 output wire wr_valid,input wire wr_ready,output wire [31:0] wr_data,
 output wire [3:0] wr_strb,output wire wr_last,
 input wire rd_valid,output wire rd_ready,input wire [31:0] rd_data,
 input wire rd_last,input wire [1:0] rd_resp,
 input wire rsp_valid,output wire rsp_ready,input wire rsp_error,
 input wire [7:0] rsp_code
);
localparam [3:0] IDLE=0,LOAD_REQ=1,LOAD_READ=2,LOAD_RSP=3,
 ROW_INIT=4,WRITE_PREP=5,SAMPLE=6,USE_PIXEL=7,WRITE_REQ=8,WRITE_DATA=9,WRITE_RSP=10;
reg [3:0] state;
reg start_d,done_r,error_r,read_bad;
reg [3:0] cache_valid;
reg [31:0] cache_source[0:3],cache_version[0:3];
reg [1:0] cache_slot,cache_next;
reg [31:0] texture_words[0:511],texture_words_second[0:511];
reg [31:0] texture_read,texture_read_second;
reg [15:0] row_low[0:24],row_high[0:24];
reg [1:0] row_low_mask[0:24],row_high_mask[0:24];
reg [31:0] source_r,row_addr;
reg [15:0] width_r,height_r,stride_r,key_r;
reg signed [31:0] ax,bx,ay,by,row_x,row_y,sample_x,sample_y;
reg [7:0] texture_pos;
reg [4:0] read_beat,load_beats,row_words,clear_pos,write_pos,write_beat,write_beats;
reg [5:0] column,row;
reg [4:0] row_first,row_end,write_end;
reg half_pad,sample_high,sample_valid,sample_high_second,sample_valid_second;
reg sample_pipe_valid,sample_dest_high;
reg [4:0] sample_dest_word;
wire [31:0] source_read_addr=source_r+{22'd0,texture_pos,2'd0};
wire [10:0] source_page_words=(13'd4096-{1'b0,source_read_addr[11:0]})>>2;
wire [8:0] source_remaining=9'd128-{1'b0,texture_pos};
wire [4:0] next_load_beats=source_remaining<16 ?
                          (source_remaining<source_page_words ? source_remaining[4:0]:source_page_words[4:0]) :
                          source_page_words<16 ? source_page_words[4:0] : 5'd16;
wire [31:0] dest_write_addr={row_addr[31:2],2'b00}+{25'd0,write_pos,2'd0};
wire [10:0] dest_page_words=(13'd4096-{1'b0,dest_write_addr[11:0]})>>2;
wire [5:0] dest_remaining={1'b0,write_end}-{1'b0,write_pos};
wire [4:0] next_write_beats=dest_remaining<16 ?
    (dest_remaining<dest_page_words ? dest_remaining[4:0]:dest_page_words[4:0]) :
    (dest_page_words<16 ? dest_page_words[4:0]:5'd16);
wire [5:0] sample_offset={1'b0,column}+half_pad;
wire [4:0] sample_word=sample_offset[5:1];
wire [15:0] sampled_color=sample_high?texture_read[31:16]:texture_read[15:0];
wire pixel_opaque=sample_valid&&(sampled_color!=key_r);
wire [15:0] sampled_second=sample_high_second?texture_read_second[31:16]:texture_read_second[15:0];
wire pixel_opaque_second=sample_valid_second&&(sampled_second!=key_r);
wire signed [31:0] sample_second_x=sample_x+ax,sample_second_y=sample_y+ay;
wire [1:0] pair_count=(column==0&&half_pad)?2'd1:
                    ({10'd0,column}+16'd1<width_r?2'd2:2'd1);
wire [6:0] column_after={1'b0,column}+{5'd0,pair_count};
wire [8:0] second_read_index={cache_slot,sample_second_y[19:16],sample_second_x[19:17]};
wire [8:0] texture_read_index={cache_slot,sample_y[19:16],sample_x[19:17]};
wire [8:0] texture_write_index={cache_slot,7'd0}+{1'b0,texture_pos}+read_beat;
wire [31:0] span_pixels=(h-1'b1)*dst_stride+w;
wire [32:0] destination_end={1'b0,dst_addr}+({1'b0,span_pixels}<<1);
wire [31:0] destination_slot_end=dst_addr<`BLT_FRAME_B_BASE ? `BLT_FRAME_B_BASE :
    dst_addr<`BLT_ASSET_BASE ? `BLT_ASSET_BASE : `BLT_GRAPHICS_END;
wire destination_ok=dst_addr>=`BLT_FRAME_A_BASE&&destination_end<={1'b0,destination_slot_end};
wire [32:0] source_end={1'b0,src_addr}+33'd512;
wire [31:0] source_slot_end=src_addr<`BLT_FRAME_B_BASE ? `BLT_FRAME_B_BASE :
    src_addr<`BLT_ASSET_BASE ? `BLT_ASSET_BASE : `BLT_GRAPHICS_END;
wire source_ok=(src_addr>=32'h00001000&&source_end<=33'h00400000)||
    (src_addr>=32'h04000000&&source_end<=33'h08000000)||
    (src_addr>=`BLT_FRAME_A_BASE&&source_end<={1'b0,source_slot_end});
reg cache_hit;reg [1:0] hit_slot;
integer i;
always @*begin
 cache_hit=0;hit_slot=0;
 for(integer k=0;k<4;k=k+1)if(cache_valid[k]&&cache_source[k]==src_addr&&cache_version[k]==source_version)begin
  cache_hit=1;hit_slot=k;
 end
end
assign busy=state!=IDLE;
assign done=done_r&&!status_clr;
assign error=error_r&&!status_clr;
assign req_valid=(state==LOAD_REQ)||(state==WRITE_REQ);
assign req_write=state==WRITE_REQ;
assign req_addr=state==LOAD_REQ?source_read_addr:dest_write_addr;
assign req_beats=state==LOAD_REQ?next_load_beats:next_write_beats;
assign wr_valid=state==WRITE_DATA;
assign wr_data={row_high[write_pos+write_beat],row_low[write_pos+write_beat]};
assign wr_strb={row_high_mask[write_pos+write_beat],row_low_mask[write_pos+write_beat]};
assign wr_last=write_beat==write_beats-1'b1;
assign rd_ready=state==LOAD_READ;
assign rsp_ready=(state==LOAD_READ)||(state==LOAD_RSP)||(state==WRITE_RSP);
// One synchronous RAM read and one optional RAM write, in disjoint phases.
always @(posedge user_clk)begin
 if(state==SAMPLE)begin
  texture_read<=texture_words[texture_read_index];
  texture_read_second<=texture_words_second[second_read_index];
 end
 if(state==LOAD_READ&&rd_valid&&rd_ready)begin
  texture_words[texture_write_index]<=rd_data;
  texture_words_second[texture_write_index]<=rd_data;
 end
end
task fail;
 input [7:0] code;
 begin state<=IDLE;done_r<=0;error_r<=1;error_code<=code;end
endtask
task read_complete;
 begin
  if({1'b0,texture_pos}+load_beats==128)begin
   cache_valid[cache_slot]<=1;state<=ROW_INIT;
  end else begin texture_pos<=texture_pos+load_beats;state<=LOAD_REQ;end
 end
endtask
// Retire an entirely transparent row without a destination transaction.
task row_complete;
 begin
  if(row==height_r-1'b1)begin state<=IDLE;done_r<=1;error_r<=0;error_code<=0;end
  else begin row<=row+1'b1;row_addr<=row_addr+{15'd0,stride_r,1'b0};row_x<=row_x+bx;row_y<=row_y+by;state<=ROW_INIT;end
 end
endtask
task commit_sample;
 begin
    // A leading odd halfword is sampled alone. All other pairs start at the
    // low half of one destination word; a final single pixel clears high mask.
    if(sample_dest_high)begin
     row_low[sample_dest_word]<=0;row_low_mask[sample_dest_word]<=0;
     row_high[sample_dest_word]<=pixel_opaque?sampled_color:16'd0;
     row_high_mask[sample_dest_word]<=pixel_opaque?2'b11:2'b00;
    end else begin
     row_low[sample_dest_word]<=pixel_opaque?sampled_color:16'd0;
     row_low_mask[sample_dest_word]<=pixel_opaque?2'b11:2'b00;
     row_high[sample_dest_word]<=pixel_opaque_second?sampled_second:16'd0;
     row_high_mask[sample_dest_word]<=pixel_opaque_second?2'b11:2'b00;
    end
    if(pixel_opaque||pixel_opaque_second)begin
     if(sample_dest_word<row_first)row_first<=sample_dest_word;
     row_end<=sample_dest_word+1'b1;
    end
 end
endtask
always @(posedge user_clk or negedge dma_rst_n)begin
 if(!dma_rst_n)begin
  state<=IDLE;start_d<=0;done_r<=0;error_r<=0;error_code<=0;cache_valid<=0;
  cache_slot<=0;cache_next<=0;source_r<=0;row_addr<=0;width_r<=0;height_r<=0;stride_r<=0;key_r<=0;
  ax<=0;bx<=0;ay<=0;by<=0;row_x<=0;row_y<=0;sample_x<=0;sample_y<=0;
  texture_pos<=0;read_beat<=0;load_beats<=0;row_words<=0;clear_pos<=0;
  write_pos<=0;write_beat<=0;write_beats<=0;column<=0;row<=0;row_first<=25;row_end<=0;write_end<=0;
  half_pad<=0;sample_high<=0;sample_valid<=0;sample_high_second<=0;sample_valid_second<=0;sample_pipe_valid<=0;sample_dest_high<=0;sample_dest_word<=0;read_bad<=0;
  for(i=0;i<4;i=i+1)begin cache_source[i]<=0;cache_version[i]<=0;end
 end else begin
  start_d<=start;
  if(cache_invalidate&&!busy)cache_valid<=0;
  if(status_clr&&!busy)begin done_r<=0;error_r<=0;error_code<=0;end
  if(start&&!start_d&&!busy)begin
   sample_pipe_valid<=0;
   done_r<=0;error_r<=0;error_code<=0;
   if(!w||!h||w>48||h>48||dst_stride<w)fail(`BLT_HWERR_GEOMETRY);
   else if(src_addr[1:0]!=0||dst_addr[0])fail(`BLT_HWERR_ALIGNMENT);
   else if(!source_ok||!destination_ok)fail(`BLT_HWERR_RANGE);
   else if(!ddr_ready)fail(`BLT_HWERR_NOT_READY);
   else begin
    source_r<=src_addr;row_addr<=dst_addr;width_r<=w;height_r<=h;stride_r<=dst_stride;key_r<=colorkey;
    ax<=qa;bx<=qb;ay<=qd;by<=qe;row_x<=qc;row_y<=qf;row<=0;
    texture_pos<=0;read_bad<=0;
    if(cache_hit)begin cache_slot<=hit_slot;state<=ROW_INIT;end
    else begin
     cache_slot<=cache_next;cache_next<=cache_next+1'b1;cache_valid[cache_next]<=0;
     cache_source[cache_next]<=src_addr;cache_version[cache_next]<=source_version;state<=LOAD_REQ;
    end
   end
  end
  case(state)
   LOAD_REQ:if(req_ready)begin load_beats<=next_load_beats;read_beat<=0;read_bad<=0;state<=LOAD_READ;end
   LOAD_READ:begin
    if(rd_valid)begin
     if(rd_resp!=0||rd_last!=(read_beat==load_beats-1'b1))read_bad<=1;
     if(rd_last||read_beat==load_beats-1'b1)state<=LOAD_RSP;
     else read_beat<=read_beat+1'b1;
    end
    if(rsp_valid)begin
     if(rsp_error||read_bad||!rd_valid||!rd_last||read_beat!=load_beats-1'b1||rd_resp!=0)fail(`BLT_HWERR_BUS);
     else read_complete();
    end
   end
   LOAD_RSP:if(rsp_valid)begin if(rsp_error||read_bad)fail(`BLT_HWERR_BUS);else read_complete();end
   ROW_INIT:begin
    sample_pipe_valid<=0;
    half_pad<=row_addr[1];row_words<=(width_r+row_addr[1]+1'b1)>>1;
    column<=0;sample_x<=row_x;sample_y<=row_y;row_first<=25;row_end<=0;state<=SAMPLE;
   end
   WRITE_PREP:begin
    if(row_end==0)row_complete();
    else begin write_pos<=row_first;write_end<=row_end;state<=WRITE_REQ;end
   end
   SAMPLE:begin
    if(sample_pipe_valid)commit_sample();
    sample_valid<=sample_x[31:20]==0&&sample_y[31:20]==0;
    sample_high<=sample_x[16];
    sample_valid_second<=pair_count==2&&sample_second_x[31:20]==0&&sample_second_y[31:20]==0;
    sample_high_second<=sample_second_x[16];
    sample_dest_word<=sample_word;sample_dest_high<=sample_offset[0];sample_pipe_valid<=1;
    if(column_after>=width_r)state<=USE_PIXEL;
    else begin
     column<=column_after[5:0];
     sample_x<=sample_x+(pair_count==2?(ax<<<1):ax);
     sample_y<=sample_y+(pair_count==2?(ay<<<1):ay);
    end
   end
   USE_PIXEL:begin
    if(sample_pipe_valid)commit_sample();
    sample_pipe_valid<=0;state<=WRITE_PREP;
   end
   WRITE_REQ:if(req_ready)begin write_beats<=next_write_beats;write_beat<=0;state<=WRITE_DATA;end
   WRITE_DATA:if(wr_ready)begin
    if(wr_last)state<=WRITE_RSP;else write_beat<=write_beat+1'b1;
   end
   WRITE_RSP:if(rsp_valid)begin
    if(rsp_error)fail(`BLT_HWERR_BUS);
    else if(write_pos+write_beats<write_end)begin write_pos<=write_pos+write_beats;state<=WRITE_REQ;end
    else row_complete();
   end
   default:begin end
  endcase
 end
end
endmodule
module bitblt_affine_core(
 input wire user_clk,dma_rst_n,ddr_ready,start,status_clr,cache_invalidate,
 input wire [31:0] src_addr,dst_addr,source_version,
 input wire [15:0] w,h,dst_stride,colorkey,
 input wire signed [31:0] qa,qb,qc,qd,qe,qf,
 output wire busy,done,error,output wire [7:0] error_code,
 output wire req_valid,input wire req_ready,output wire req_write,
 output wire [31:0] req_addr,output wire [4:0] req_beats,
 output wire wr_valid,input wire wr_ready,output wire [31:0] wr_data,
 output wire [3:0] wr_strb,output wire wr_last,
 input wire rd_valid,output wire rd_ready,input wire [31:0] rd_data,
 input wire rd_last,input wire [1:0] rd_resp,
 input wire rsp_valid,output wire rsp_ready,input wire rsp_error,
 input wire [7:0] rsp_code
);
wire source_busy,source_done,source_error,fifo_pending,fifo_fatal;
wire [7:0] source_error_code;
reg external_start_d;
always @(posedge user_clk or negedge dma_rst_n)begin
 if(!dma_rst_n)external_start_d<=0;else external_start_d<=start;
end
wire c_req_valid;
wire c_req_ready;
wire c_req_write;
wire [31:0] c_req_addr;
wire [4:0] c_req_beats;
wire c_wr_valid;
wire c_wr_ready;
wire [31:0] c_wr_data;
wire [3:0] c_wr_strb;
wire c_wr_last;
wire c_rd_valid;
wire c_rd_ready;
wire [31:0] c_rd_data;
wire c_rd_last;
wire [1:0] c_rd_resp;
wire c_rsp_valid;
wire c_rsp_ready;
wire c_rsp_error;
wire [7:0] c_rsp_code;
assign busy=source_busy||fifo_pending;
assign done=source_done&&!fifo_pending&&!source_error&&!fifo_fatal&&!status_clr;
assign error=(source_error||fifo_fatal)&&!status_clr;
assign error_code=fifo_fatal?8'd6:source_error_code;
bitblt_affine_source_core u_source(
.user_clk(user_clk),
.dma_rst_n(dma_rst_n&&!fifo_fatal),
.ddr_ready(ddr_ready),
.start(start&&!external_start_d&&!fifo_pending&&!fifo_fatal),
.status_clr(status_clr&&!fifo_pending),
.cache_invalidate(cache_invalidate&&!fifo_pending),
.src_addr(src_addr),
.dst_addr(dst_addr),
.source_version(source_version),
.w(w),
.h(h),
.dst_stride(dst_stride),
.colorkey(colorkey),
.qa(qa),
.qb(qb),
.qc(qc),
.qd(qd),
.qe(qe),
.qf(qf),
.busy(source_busy),
.done(source_done),
.error(source_error),
.error_code(source_error_code),
.req_valid(c_req_valid),
.req_ready(c_req_ready),
.req_write(c_req_write),
.req_addr(c_req_addr),
.req_beats(c_req_beats),
.wr_valid(c_wr_valid),
.wr_ready(c_wr_ready),
.wr_data(c_wr_data),
.wr_strb(c_wr_strb),
.wr_last(c_wr_last),
.rd_valid(c_rd_valid),
.rd_ready(c_rd_ready),
.rd_data(c_rd_data),
.rd_last(c_rd_last),
.rd_resp(c_rd_resp),
.rsp_valid(c_rsp_valid),
.rsp_ready(c_rsp_ready),
.rsp_error(c_rsp_error),
.rsp_code(c_rsp_code));
affine_write_fifo u_write_fifo(
 .clk(user_clk),.reset_n(dma_rst_n),.clear_error(status_clr),
 .pending(fifo_pending),.fatal(fifo_fatal),
.u_req_valid(c_req_valid),
.d_req_valid(req_valid),
.u_req_ready(c_req_ready),
.d_req_ready(req_ready),
.u_req_write(c_req_write),
.d_req_write(req_write),
.u_req_addr(c_req_addr),
.d_req_addr(req_addr),
.u_req_beats(c_req_beats),
.d_req_beats(req_beats),
.u_wr_valid(c_wr_valid),
.d_wr_valid(wr_valid),
.u_wr_ready(c_wr_ready),
.d_wr_ready(wr_ready),
.u_wr_data(c_wr_data),
.d_wr_data(wr_data),
.u_wr_strb(c_wr_strb),
.d_wr_strb(wr_strb),
.u_wr_last(c_wr_last),
.d_wr_last(wr_last),
.u_rd_valid(c_rd_valid),
.d_rd_valid(rd_valid),
.u_rd_ready(c_rd_ready),
.d_rd_ready(rd_ready),
.u_rd_data(c_rd_data),
.d_rd_data(rd_data),
.u_rd_last(c_rd_last),
.d_rd_last(rd_last),
.u_rd_resp(c_rd_resp),
.d_rd_resp(rd_resp),
.u_rsp_valid(c_rsp_valid),
.d_rsp_valid(rsp_valid),
.u_rsp_ready(c_rsp_ready),
.d_rsp_ready(rsp_ready),
.u_rsp_error(c_rsp_error),
.d_rsp_error(rsp_error),
.u_rsp_code(c_rsp_code),
.d_rsp_code(rsp_code));
endmodule
// Affine-only two-packet write FIFO. The unchanged producer emits legal
// aligned packets of 1..16 beats. Complete headers, data and strobes travel
// together. Reads wait for all preceding writes; wrapper DONE waits for drain.
module affine_write_fifo(
 input wire clk,reset_n,clear_error,
 output wire pending,output reg fatal,
 input wire u_req_valid,output wire u_req_ready,input wire u_req_write,
 input wire [31:0] u_req_addr,input wire [4:0] u_req_beats,
 input wire u_wr_valid,output wire u_wr_ready,input wire [31:0] u_wr_data,
 input wire [3:0] u_wr_strb,input wire u_wr_last,
 output wire u_rd_valid,input wire u_rd_ready,output wire [31:0] u_rd_data,
 output wire u_rd_last,output wire [1:0] u_rd_resp,
 output wire u_rsp_valid,input wire u_rsp_ready,output wire u_rsp_error,
 output wire [7:0] u_rsp_code,
 output wire d_req_valid,input wire d_req_ready,output wire d_req_write,
 output wire [31:0] d_req_addr,output wire [4:0] d_req_beats,
 output wire d_wr_valid,input wire d_wr_ready,output wire [31:0] d_wr_data,
 output wire [3:0] d_wr_strb,output wire d_wr_last,
 input wire d_rd_valid,output wire d_rd_ready,input wire [31:0] d_rd_data,
 input wire d_rd_last,input wire [1:0] d_rd_resp,
 input wire d_rsp_valid,output wire d_rsp_ready,input wire d_rsp_error,
 input wire [7:0] d_rsp_code
);
localparam U_IDLE=0,U_DATA=1,U_RSP=2,U_READ=3;
localparam W_IDLE=0,W_REQ=1,W_DATA=2,W_RSP=3;
reg [1:0] u_state,w_state,reserved,complete;
reg producer_slot,consumer_slot;
reg [3:0] input_beat,output_beat;
reg [31:0] addresses[0:1];
reg [4:0] lengths[0:1];
(* syn_ramstyle = "block_ram" *) reg [35:0] packets[0:31];
reg [35:0] output_word;
wire reserve=u_state==U_IDLE&&!fatal&&u_req_valid&&u_req_write&&!reserved[producer_slot];
wire read_header=u_state==U_IDLE&&!fatal&&!u_req_write&&reserved==0&&w_state==W_IDLE;
wire consume_data=u_state==U_DATA&&u_wr_valid&&!fatal;
wire last_input={1'b0,input_beat}+5'd1==lengths[producer_slot];
wire last_output={1'b0,output_beat}+5'd1==lengths[consumer_slot];
wire writing=w_state==W_REQ||w_state==W_DATA||w_state==W_RSP;
wire read_next=w_state==W_REQ||(w_state==W_DATA&&d_wr_ready&&!last_output);
wire [3:0] next_output=w_state==W_DATA?output_beat+1'b1:4'd0;
always @(posedge clk)begin
 if(consume_data)packets[{producer_slot,input_beat}]<={u_wr_strb,u_wr_data};
 if(read_next)output_word<=packets[{consumer_slot,next_output}];
end
assign pending=(reserved!=0)||(u_state!=U_IDLE)||(w_state!=W_IDLE);
assign u_req_ready=!fatal&&u_state==U_IDLE&&(u_req_write?!reserved[producer_slot]:(read_header&&d_req_ready));
assign u_wr_ready=u_state==U_DATA&&!fatal;
assign u_rd_valid=u_state==U_READ&&d_rd_valid&&!fatal;
assign u_rd_data=d_rd_data;assign u_rd_last=d_rd_last;assign u_rd_resp=d_rd_resp;
assign u_rsp_valid=!fatal&&(u_state==U_RSP||(u_state==U_READ&&d_rsp_valid));
assign u_rsp_error=u_state==U_READ?d_rsp_error:1'b0;
assign u_rsp_code=u_state==U_READ?d_rsp_code:8'd0;
assign d_req_valid=!fatal&&(w_state==W_REQ||(read_header&&u_req_valid));
assign d_req_write=writing;
assign d_req_addr=writing?addresses[consumer_slot]:u_req_addr;
assign d_req_beats=writing?lengths[consumer_slot]:u_req_beats;
assign d_wr_valid=w_state==W_DATA&&!fatal;
assign d_wr_data=output_word[31:0];assign d_wr_strb=output_word[35:32];
assign d_wr_last=last_output;
assign d_rd_ready=u_state==U_READ&&u_rd_ready&&!fatal;
assign d_rsp_ready=!fatal&&(w_state==W_RSP||(u_state==U_READ&&u_rsp_ready));
always @(posedge clk or negedge reset_n)begin
 if(!reset_n)begin
  u_state<=U_IDLE;w_state<=W_IDLE;reserved<=0;complete<=0;fatal<=0;
  producer_slot<=0;consumer_slot<=0;input_beat<=0;output_beat<=0;
  addresses[0]<=0;addresses[1]<=0;lengths[0]<=0;lengths[1]<=0;
 end else begin
  if(clear_error&&!pending)fatal<=0;
  if(!fatal)begin
   case(u_state)
    U_IDLE:begin
     if(reserve)begin
      reserved[producer_slot]<=1;addresses[producer_slot]<=u_req_addr;
      lengths[producer_slot]<=u_req_beats;input_beat<=0;u_state<=U_DATA;
     end else if(read_header&&u_req_valid&&d_req_ready)u_state<=U_READ;
    end
    U_DATA:if(u_wr_valid)begin
     if(last_input)begin complete[producer_slot]<=1;u_state<=U_RSP;end
     else input_beat<=input_beat+1'b1;
    end
    U_RSP:if(u_rsp_ready)begin producer_slot<=!producer_slot;u_state<=U_IDLE;end
    U_READ:if(d_rsp_valid&&u_rsp_ready)u_state<=U_IDLE;
   endcase
   case(w_state)
    W_IDLE:if(complete[consumer_slot])begin output_beat<=0;w_state<=W_REQ;end
    W_REQ:if(d_req_ready)w_state<=W_DATA;
    W_DATA:if(d_wr_ready)begin
     if(last_output)w_state<=W_RSP;else output_beat<=output_beat+1'b1;
    end
    W_RSP:if(d_rsp_valid)begin
     reserved[consumer_slot]<=0;complete[consumer_slot]<=0;
     consumer_slot<=!consumer_slot;w_state<=W_IDLE;
     if(d_rsp_error)begin
      // No downstream transaction remains after this terminal response.
      // Discard unissued packets and reset the producer via wrapper fatal.
      fatal<=1;reserved<=0;complete<=0;u_state<=U_IDLE;
      producer_slot<=0;consumer_slot<=0;input_beat<=0;output_beat<=0;
     end
    end
   endcase
  end
 end
end
endmodule


// Immutable 16-byte instances: binary32 x,y, texture pointer, aligned32B geometry.
// Geometry contains six exact Q16 coefficients, {height,width}, then zero.
// Exact nearest-even pivot rounding and playfield clipping precede raster launch.
`include "include/bitblt_regs.vh"
`timescale 1ps/1ps
module bitblt_model_core #(parameter EXTERNAL_AFFINE=0)(
 input wire user_clk,dma_rst_n,ddr_ready,start,status_clr,cache_invalidate,
 input wire [31:0] src_addr,dst_addr,input wire [15:0] count,
 output wire busy,done,error,output reg [7:0] error_code,
 output wire req_valid,input wire req_ready,output wire req_write,
 output wire [31:0] req_addr,output wire [4:0] req_beats,
 output wire wr_valid,input wire wr_ready,output wire [31:0] wr_data,
 output wire [3:0] wr_strb,output wire wr_last,
 input wire rd_valid,output wire rd_ready,input wire [31:0] rd_data,
 input wire rd_last,input wire [1:0] rd_resp,
 input wire rsp_valid,output wire rsp_ready,input wire rsp_error,input wire [7:0] rsp_code,
 output wire  shared_start,
 output wire  shared_status_clr,
 output wire  shared_cache_invalidate,
 output wire [31:0] shared_src_addr,
 output wire [31:0] shared_dst_addr,
 output wire [31:0] shared_source_version,
 output wire [15:0] shared_w,
 output wire [15:0] shared_h,
 output wire [15:0] shared_dst_stride,
 output wire [15:0] shared_colorkey,
 output wire [31:0] shared_qa,
 output wire [31:0] shared_qb,
 output wire [31:0] shared_qc,
 output wire [31:0] shared_qd,
 output wire [31:0] shared_qe,
 output wire [31:0] shared_qf,
 output wire  shared_req_ready,
 output wire  shared_wr_ready,
 output wire  shared_rd_valid,
 output wire  shared_rsp_valid,
 input wire  shared_busy,
 input wire  shared_done,
 input wire  shared_error,
 input wire [7:0] shared_error_code,
 input wire  shared_req_valid,
 input wire  shared_req_write,
 input wire [31:0] shared_req_addr,
 input wire [4:0] shared_req_beats,
 input wire  shared_wr_valid,
 input wire [31:0] shared_wr_data,
 input wire [3:0] shared_wr_strb,
 input wire  shared_wr_last,
 input wire  shared_rd_ready,
 input wire  shared_rsp_ready
);
localparam [4:0] IDLE=0,I_REQ=1,I_READ=2,I_RSP=3,P_CHECK=4,P_REQ=5,P_READ=6,P_RSP=7,
 ROUND=8,CLIP=9,MULT=10,ADD=11,CHECK=12,LAUNCH=13,RUN=14,NEXT=15;
reg [4:0] state;reg start_d,done_r,error_r,read_bad,a_start,a_clear;
reg [31:0] instance_addr,frame,item_word[0:3],geometry[0:7];
// Reuse these geometry registers only within one immutable command.
reg [31:0] cached_geometry_addr;reg cached_geometry_valid;
reg [15:0] remaining;reg [3:0] beat;
reg signed [31:0] left,top,l,t,r,b;
reg [5:0] crop_x,crop_y;reg [15:0] width,height;
reg signed [63:0] xa,xb,ya,yb,origin_x,origin_y;
reg [31:0] raster_dest;
wire fetch=(state==I_REQ)||(state==I_READ)||(state==I_RSP)||(state==P_REQ)||(state==P_READ)||(state==P_RSP);
wire param_fetch=(state==P_REQ)||(state==P_READ)||(state==P_RSP);
// A prior raster may change parameters residing in the destination.
wire geometry_cacheable=({1'b0,item_word[3]}+33'd32<={1'b0,frame})||
                         ({1'b0,item_word[3]}>={1'b0,frame}+33'd614400);
wire [3:0] fetch_beats=param_fetch?4'd8:4'd4;
wire a_busy,a_done,a_error;wire [7:0] a_error_code;
wire a_req_valid,a_req_write,a_wr_valid,a_wr_last,a_rd_ready,a_rsp_ready;
wire [31:0] a_req_addr,a_wr_data;wire [4:0] a_req_beats;wire [3:0] a_wr_strb;
assign busy=state!=IDLE;
assign done=done_r&&!status_clr;assign error=error_r&&!status_clr;
assign req_valid=fetch?((state==I_REQ)||(state==P_REQ)):a_req_valid;
assign req_write=fetch?1'b0:a_req_write;
assign req_addr=fetch?(param_fetch?item_word[3]:instance_addr):a_req_addr;
assign req_beats=fetch?{1'b0,fetch_beats}:a_req_beats;
assign wr_valid=!fetch&&a_wr_valid;assign wr_data=a_wr_data;assign wr_strb=a_wr_strb;assign wr_last=a_wr_last;
assign rd_ready=fetch?((state==I_READ)||(state==P_READ)):a_rd_ready;
assign rsp_ready=fetch?((state==I_READ)||(state==I_RSP)||(state==P_READ)||(state==P_RSP)):a_rsp_ready;
function readable;
 input [31:0] address;input [32:0] bytes;
 reg [32:0] ending;reg [31:0] slot_end;
 begin
  ending={1'b0,address}+bytes;
  slot_end=address<`BLT_FRAME_B_BASE ? `BLT_FRAME_B_BASE:address<`BLT_ASSET_BASE ? `BLT_ASSET_BASE:`BLT_GRAPHICS_END;
  readable=(address>=32'h1000&&ending<=33'h00400000)||
     (address>=32'h04000000&&ending<=33'h08000000)||
     (address>=`BLT_FRAME_A_BASE&&ending<={1'b0,slot_end});
 end
endfunction
// Domain is finite binary32 in [-64,512]. Integer subtraction is exact; use
// parity after subtracting the pivot, preserving negative half ties and -0.
function signed [31:0] rounded;
 input [31:0] bits;input [15:0] pivot;
 reg [23:0] mantissa;reg [31:0] integral,fraction,half;reg signed [31:0] value;
 reg [4:0] shift;
 begin
  mantissa={1'b1,bits[22:0]};integral=0;fraction=0;half=1;
  if(bits[30:23]>=126)begin
   shift=150-bits[30:23];integral=mantissa>>shift;
   fraction=mantissa&((32'd1<<shift)-1'b1);half=32'd1<<(shift-1);
  end
  value=(bits[31]?-$signed(integral):$signed(integral))-$signed({16'd0,pivot});
  if(fraction>half||(fraction==half&&value[0]))value=value+(bits[31]?-32'sd1:32'sd1);
  rounded=value;
 end
endfunction
wire coordinate_visible=(item_word[0][30:0]<=(item_word[0][31]?31'h42800000:31'h43e00000))&&
 (item_word[1][30:0]<=(item_word[1][31]?31'h42800000:31'h44000000));
wire signed [31:0] clipped_l=left<0?32'sd0:left;
wire signed [31:0] clipped_t=top<0?32'sd0:top;
wire signed [31:0] right_edge=left+$signed({16'd0,geometry[6][15:0]});
wire signed [31:0] bottom_edge=top+$signed({16'd0,geometry[6][31:16]});
wire signed [31:0] clipped_r=right_edge>384?32'sd384:right_edge;
wire signed [31:0] clipped_b=bottom_edge>448?32'sd448:bottom_edge;
task fail;
 input [7:0] code;
 begin state<=IDLE;done_r<=0;error_r<=1;error_code<=code;a_clear<=1;cached_geometry_valid<=0;end
endtask
task read_complete;
 begin
   if(param_fetch)begin
    cached_geometry_addr<=item_word[3];cached_geometry_valid<=geometry_cacheable&&!cache_invalidate;state<=ROUND;
   end else state<=P_CHECK;
  end
endtask
assign shared_start=a_start;
assign shared_status_clr=status_clr||a_clear;
assign shared_cache_invalidate=cache_invalidate;
assign shared_src_addr=item_word[2];
assign shared_dst_addr=raster_dest;
assign shared_source_version=32'd0;
assign shared_w=width;
assign shared_h=height;
assign shared_dst_stride=16'd640;
assign shared_colorkey=16'hf81f;
assign shared_qa=geometry[0];
assign shared_qb=geometry[1];
assign shared_qc=origin_x[31:0];
assign shared_qd=geometry[3];
assign shared_qe=geometry[4];
assign shared_qf=origin_y[31:0];
assign shared_req_ready=!fetch&&req_ready;
assign shared_wr_ready=!fetch&&wr_ready;
assign shared_rd_valid=!fetch&&rd_valid;
assign shared_rsp_valid=!fetch&&rsp_valid;
generate if(EXTERNAL_AFFINE)begin:external_affine
assign a_busy=shared_busy;
assign a_done=shared_done;
assign a_error=shared_error;
assign a_error_code=shared_error_code;
assign a_req_valid=shared_req_valid;
assign a_req_write=shared_req_write;
assign a_req_addr=shared_req_addr;
assign a_req_beats=shared_req_beats;
assign a_wr_valid=shared_wr_valid;
assign a_wr_data=shared_wr_data;
assign a_wr_strb=shared_wr_strb;
assign a_wr_last=shared_wr_last;
assign a_rd_ready=shared_rd_ready;
assign a_rsp_ready=shared_rsp_ready;
end else begin:private_affine
bitblt_affine_core u_affine(
 .user_clk(user_clk),.dma_rst_n(dma_rst_n),.ddr_ready(ddr_ready),.start(a_start),.status_clr(status_clr||a_clear),.cache_invalidate(cache_invalidate),
 .src_addr(item_word[2]),.dst_addr(raster_dest),.source_version(32'd0),.w(width),.h(height),.dst_stride(16'd640),.colorkey(16'hf81f),
 .qa(geometry[0]),.qb(geometry[1]),.qc(origin_x[31:0]),.qd(geometry[3]),.qe(geometry[4]),.qf(origin_y[31:0]),
 .busy(a_busy),.done(a_done),.error(a_error),.error_code(a_error_code),
 .req_valid(a_req_valid),.req_ready(!fetch&&req_ready),.req_write(a_req_write),.req_addr(a_req_addr),.req_beats(a_req_beats),
 .wr_valid(a_wr_valid),.wr_ready(!fetch&&wr_ready),.wr_data(a_wr_data),.wr_strb(a_wr_strb),.wr_last(a_wr_last),
 .rd_valid(!fetch&&rd_valid),.rd_ready(a_rd_ready),.rd_data(rd_data),.rd_last(rd_last),.rd_resp(rd_resp),
 .rsp_valid(!fetch&&rsp_valid),.rsp_ready(a_rsp_ready),.rsp_error(rsp_error),.rsp_code(rsp_code));
end endgenerate
integer i;
always @(posedge user_clk or negedge dma_rst_n)begin
 if(!dma_rst_n)begin
  state<=IDLE;start_d<=0;done_r<=0;error_r<=0;error_code<=0;read_bad<=0;a_start<=0;a_clear<=0;
  instance_addr<=0;frame<=0;remaining<=0;beat<=0;left<=0;top<=0;l<=0;t<=0;r<=0;b<=0;
  crop_x<=0;crop_y<=0;width<=0;height<=0;xa<=0;xb<=0;ya<=0;yb<=0;origin_x<=0;origin_y<=0;raster_dest<=0;
  for(i=0;i<4;i=i+1)item_word[i]<=0;
  for(i=0;i<8;i=i+1)geometry[i]<=0;cached_geometry_addr<=0;cached_geometry_valid<=0;
 end else begin
  start_d<=start;a_start<=0;a_clear<=0;
   if(cache_invalidate)cached_geometry_valid<=0;
  if(status_clr&&!busy)begin done_r<=0;error_r<=0;error_code<=0;end
  if(start&&!start_d&&!busy)begin
    cached_geometry_valid<=0;
   done_r<=0;error_r<=0;error_code<=0;
   if(!count||count>4096)fail(`BLT_HWERR_GEOMETRY);
   else if(src_addr[3:0]!=0)fail(`BLT_HWERR_ALIGNMENT);
   else if((dst_addr!=32'h01100040&&dst_addr!=32'h01900040)||!readable(src_addr,{13'd0,count,4'd0}))fail(`BLT_HWERR_RANGE);
   else if(!ddr_ready)fail(`BLT_HWERR_NOT_READY);
   else begin instance_addr<=src_addr;frame<=dst_addr;remaining<=count;state<=I_REQ;a_clear<=1;end
  end
  case(state)
   I_REQ,P_REQ:if(req_ready)begin beat<=0;read_bad<=0;state<=param_fetch?P_READ:I_READ;end
   I_READ,P_READ:begin
    if(rd_valid)begin
     if(param_fetch)geometry[beat]<=rd_data;else item_word[beat]<=rd_data;
     if(rd_resp!=0||rd_last!=(beat==fetch_beats-1'b1))read_bad<=1;
     if(rd_last||beat==fetch_beats-1'b1)state<=param_fetch?P_RSP:I_RSP;else beat<=beat+1'b1;
    end
    if(rsp_valid)begin
     if(rsp_error||read_bad||!rd_valid||!rd_last||beat!=fetch_beats-1'b1||rd_resp!=0)fail(`BLT_HWERR_BUS);
     else read_complete();
    end
   end
   I_RSP,P_RSP:if(rsp_valid)begin if(rsp_error||read_bad)fail(`BLT_HWERR_BUS);else read_complete();end
   P_CHECK:begin
    if(!coordinate_visible)state<=NEXT;
    else if(item_word[3][4:0]!=0)fail(`BLT_HWERR_ALIGNMENT);
    else if(!readable(item_word[3],33'd32))fail(`BLT_HWERR_RANGE);
    else if(cached_geometry_valid&&cached_geometry_addr==item_word[3]&&geometry_cacheable&&!cache_invalidate)state<=ROUND;
    else state<=P_REQ;
   end
   ROUND:begin
    if(!geometry[6][15:0]||!geometry[6][31:16]||geometry[6][15:0]>48||geometry[6][31:16]>48||geometry[7]!=0)fail(`BLT_HWERR_GEOMETRY);
    else begin left<=rounded(item_word[0],{1'b0,geometry[6][15:1]});top<=rounded(item_word[1],{1'b0,geometry[6][31:17]});state<=CLIP;end
   end
   CLIP:begin
    if(clipped_l>=clipped_r||clipped_t>=clipped_b)state<=NEXT;
    else begin
     l<=clipped_l;t<=clipped_t;r<=clipped_r;b<=clipped_b;
     crop_x<=clipped_l-left;crop_y<=clipped_t-top;
     width<=clipped_r-clipped_l;height<=clipped_b-clipped_t;state<=MULT;
    end
   end
   MULT:begin
    xa<=$signed(geometry[0])*$signed({1'b0,crop_x});xb<=$signed(geometry[1])*$signed({1'b0,crop_y});
    ya<=$signed(geometry[3])*$signed({1'b0,crop_x});yb<=$signed(geometry[4])*$signed({1'b0,crop_y});
    raster_dest<=frame+(((t+16)*640+l+128)<<1);state<=ADD;
   end
   ADD:begin origin_x<=$signed(geometry[2])+xa+xb;origin_y<=$signed(geometry[5])+ya+yb;state<=CHECK;end
   CHECK:begin
    if(origin_x!=$signed(origin_x[31:0])||origin_y!=$signed(origin_y[31:0]))fail(`BLT_HWERR_RANGE);
    else state<=LAUNCH;
   end
   LAUNCH:begin a_start<=1;state<=RUN;end
   RUN:begin
    if(a_error)fail(a_error_code);
    else if(a_done&&!a_start)begin a_clear<=1;state<=NEXT;end
   end
   NEXT:begin
    if(remaining==1)begin state<=IDLE;done_r<=1;error_r<=0;error_code<=0;end
    else begin instance_addr<=instance_addr+16;remaining<=remaining-1'b1;state<=I_REQ;end
   end
   default:begin end
  endcase
 end
end
endmodule

// Exact conservative Q32.32 laser preflight. No framebuffer writes.
// Six-word edges and vertex masks match target_laser_edges.h.16 geometries per
// tile produce row-major spans using full DMA bursts. Ambiguous rows are listed
// for CPU recomputation from immutable captured original double vertices.
`include "include/bitblt_regs.vh"
`timescale 1ps/1ps
module bitblt_laser_prepare_core(
 input wire user_clk,dma_rst_n,ddr_ready,start,status_clr,
 input wire [31:0] src_addr,dst_addr,input wire [15:0] count,
 output wire busy,done,error,output reg [7:0] error_code,
 output wire req_valid,input wire req_ready,output wire req_write,
 output wire [31:0] req_addr,output wire [4:0] req_beats,
 output wire wr_valid,input wire wr_ready,output wire [31:0] wr_data,
 output wire [3:0] wr_strb,output wire wr_last,
 input wire rd_valid,output wire rd_ready,input wire [31:0] rd_data,
 input wire rd_last,input wire [1:0] rd_resp,
 input wire rsp_valid,output wire rsp_ready,input wire rsp_error,input wire [7:0] rsp_code
);
localparam [31:0] SPAN_BASE=32'h02800000,AUX_BASE=32'h02a00000;
localparam [31:0] TOLERANCE=32'd4294967,BOUNDARY=32'd4290672329,EPSILON=32'd429497;
localparam [4:0] IDLE=0,LOAD_REQ=1,LOAD_READ=2,LOAD_RSP=3,VALIDATE_GEOMETRY=4,
 BEAM_INIT=5,EDGE=6,PACK=7,ADVANCE=8,SPAN_REQ=9,SPAN_DATA=10,SPAN_RSP=11,
 AUX_REQ=12,AUX_DATA=13,AUX_RSP=14,COUNT_REQ=15,COUNT_DATA=16,COUNT_RSP=17;
reg [4:0] state,resume_state;
reg start_d,done_r,error_r,read_bad,geometry_bad,arithmetic_bad;
reg [31:0] geometry_base,pair_low,range_hold;
reg [15:0] total_count;
reg [10:0] tile_start;
reg [4:0] tile_size;
reg [3:0] load_beam,beam;
reg [2:0] load_chunk,read_beat,fetch_count;
reg [4:0] write_beat,aux_fill,aux_beats;
reg [8:0] row;
reg [19:0] exception_count,aux_written;
reg [31:0] span_words[0:15],exception_words[0:15];
reg [63:0] current_q[0:63],edge_step[0:63];
reg [31:0] edge_range[0:63],vertex_words[0:223];
reg [2:0] edge_side[0:63];
reg [63:0] q_read,step_read;
reg [31:0] range_read,vertex_read;
reg [2:0] side_read;
reg [5:0] pipe_address;
reg pipe_valid;
reg [3:0] flags;
reg [8:0] left_bound,right_bound;
wire [5:0] word_at={load_chunk,3'b000}+{3'd0,read_beat};
wire [1:0] load_edge=word_at<6?2'd0:word_at<12?2'd1:word_at<18?2'd2:2'd3;
wire [2:0] edge_word=word_at<6?word_at[2:0]:word_at<12?word_at-6:word_at<18?word_at-12:word_at-18;
wire [5:0] load_edge_address={load_beam,load_edge};
wire [8:0] load_vertex_address=load_beam*14+(word_at-24);
wire [8:0] vertex_address=beam*14+row[8:5];
wire [5:0] fetch_address={beam,fetch_count[1:0]};
wire [9:0] global_beam=tile_start[9:0]+{6'd0,beam};
wire pipe_active=side_read!=0&&{7'd0,row}>=range_read[15:0]&&{7'd0,row}<range_read[31:16];
wire pipe_next_needed=pipe_active&&({7'd0,row}+16'd1<range_read[31:16]);
wire signed [64:0] next_q=$signed({q_read[63],q_read})+$signed({step_read[63],step_read});
wire q_overflow=next_q[64]!=next_q[63];
wire [31:0] fraction=q_read[31:0];
wire signed [31:0] whole=$signed(q_read[63:32]);
wire left_side=side_read==2;
wire [31:0] fraction_boundary=left_side?TOLERANCE:BOUNDARY;
wire fraction_ambiguous=(fraction-fraction_boundary+EPSILON)<=32'd858994;
wire clip_ambiguous=left_side ?
 ((whole==384&&fraction<=EPSILON)||(whole==383&&fraction>=32'hfff97246)) :
 ((whole==0&&fraction<=EPSILON)||(whole== -1&&fraction>=32'hfff97246));
wire same_side=(flags&{1'b0,side_read})!=0;
wire [3:0] side_flag={1'b0,side_read};
wire signed [32:0] lower_pixel=$signed({whole[31],whole})-($unsigned(fraction)<TOLERANCE?33'sd1:33'sd0);
wire signed [32:0] upper_pixel=$signed({whole[31],whole})+33'sd1+(fraction>BOUNDARY?33'sd1:33'sd0);
wire [8:0] clipped_left=lower_pixel<0?9'd0:lower_pixel>384?9'd384:lower_pixel[8:0];
wire [8:0] clipped_right=upper_pixel<0?9'd0:upper_pixel>384?9'd384:upper_pixel[8:0];
wire side_offscreen=left_side?(whole>384||(whole==384&&fraction!=0)):(whole<0);
wire [31:0] completed_span=flags[0]?32'h80000000:
 (flags[3:1]==3'b011 ? {14'd0,right_bound,left_bound}:32'd0);
wire [31:0] geometry_bytes=(count-16'd1)*32'd224+32'd160;
wire [32:0] source_end={1'b0,src_addr}+{1'b0,geometry_bytes};
wire source_ok=(src_addr>=32'h00001000&&source_end<=33'h00400000)||
 (src_addr>=32'h04000000&&source_end<=33'h08000000);
assign busy=state!=IDLE;
assign done=done_r&&!status_clr;assign error=error_r&&!status_clr;
assign req_valid=state==LOAD_REQ||state==SPAN_REQ||state==AUX_REQ||state==COUNT_REQ;
assign req_write=state!=LOAD_REQ;
assign req_addr=state==LOAD_REQ?geometry_base+{24'd0,load_chunk,5'd0}:
 state==SPAN_REQ?SPAN_BASE+{11'd0,row,12'd0}+{19'd0,tile_start,2'd0}:
 state==AUX_REQ?AUX_BASE+32'd64+{10'd0,aux_written,2'd0}:AUX_BASE;
assign req_beats=state==LOAD_REQ?5'd8:state==SPAN_REQ?tile_size:state==AUX_REQ?aux_beats:5'd1;
assign wr_valid=state==SPAN_DATA||state==AUX_DATA||state==COUNT_DATA;
assign wr_data=state==SPAN_DATA?span_words[write_beat]:state==AUX_DATA?exception_words[write_beat]:{12'd0,exception_count};
assign wr_strb=4'hf;
assign wr_last=state==COUNT_DATA||write_beat==(state==SPAN_DATA?tile_size:aux_beats)-1'b1;
assign rd_ready=state==LOAD_READ;
assign rsp_ready=state==LOAD_READ||state==LOAD_RSP||state==SPAN_RSP||state==AUX_RSP||state==COUNT_RSP;
wire load_q_write=state==LOAD_READ&&rd_valid&&rd_ready&&word_at<24&&edge_word==1;
wire scan_q_write=state==EDGE&&pipe_valid&&pipe_next_needed&&!q_overflow;
wire [5:0] q_write_address=load_q_write?load_edge_address:pipe_address;
wire [63:0] q_write_data=load_q_write?{rd_data,pair_low}:next_q[63:0];
always @(posedge user_clk)if(load_q_write||scan_q_write)
 current_q[q_write_address]<=q_write_data;
// Each array has one synchronous read and one write port. Load and scan phases
// are disjoint; scan reads edgeN+1 while writing the consumed edgeN.
always @(posedge user_clk)begin
 if(state==BEAM_INIT)vertex_read<=vertex_words[vertex_address];
 if(state==EDGE&&fetch_count<4)begin
  q_read<=current_q[fetch_address];step_read<=edge_step[fetch_address];
  range_read<=edge_range[fetch_address];side_read<=edge_side[fetch_address];
 end
 if(state==LOAD_READ&&rd_valid&&rd_ready)begin
  if(word_at<24)begin
   case(edge_word)
    3:edge_step[load_edge_address]<={rd_data,pair_low};
    4:edge_range[load_edge_address]<=rd_data;
    5:edge_side[load_edge_address]<=rd_data[2:0];
    default:begin end
   endcase
  end else if(word_at<38)vertex_words[load_vertex_address]<=rd_data;
 end
end
task fail;
 input [7:0] code;
 begin state<=IDLE;done_r<=0;error_r<=1;error_code<=code;pipe_valid<=0;end
endtask
task read_complete;
 begin
  if(load_chunk<4)begin load_chunk<=load_chunk+1'b1;state<=LOAD_REQ;end
  else if({1'b0,load_beam}+5'd1<tile_size)begin
   load_beam<=load_beam+1'b1;geometry_base<=geometry_base+32'd224;load_chunk<=0;state<=LOAD_REQ;
  end else state<=VALIDATE_GEOMETRY;
 end
endtask
always @(posedge user_clk or negedge dma_rst_n)begin
 if(!dma_rst_n)begin
  state<=IDLE;resume_state<=IDLE;start_d<=0;done_r<=0;error_r<=0;error_code<=0;read_bad<=0;geometry_bad<=0;arithmetic_bad<=0;
  geometry_base<=0;pair_low<=0;range_hold<=0;total_count<=0;tile_start<=0;tile_size<=0;load_beam<=0;beam<=0;
  load_chunk<=0;read_beat<=0;fetch_count<=0;write_beat<=0;aux_fill<=0;aux_beats<=0;row<=0;exception_count<=0;aux_written<=0;
  pipe_valid<=0;pipe_address<=0;flags<=0;left_bound<=0;right_bound<=0;
 end else begin
  start_d<=start;
  if(state==EDGE&&fetch_count<4)begin pipe_valid<=1;pipe_address<=fetch_address;end
  else pipe_valid<=0;
  if(status_clr&&!busy)begin done_r<=0;error_r<=0;error_code<=0;end
  if(start&&!start_d&&!busy)begin
   done_r<=0;error_r<=0;error_code<=0;
   if(!count||count>1024)fail(`BLT_HWERR_GEOMETRY);
   else if(src_addr[4:0]!=0)fail(`BLT_HWERR_ALIGNMENT);
   else if(!source_ok||dst_addr!=SPAN_BASE)fail(`BLT_HWERR_RANGE);
   else if(!ddr_ready)fail(`BLT_HWERR_NOT_READY);
   else begin
    geometry_base<=src_addr;total_count<=count;tile_start<=0;tile_size<=count>=16?5'd16:count[4:0];
    load_beam<=0;load_chunk<=0;geometry_bad<=0;row<=0;beam<=0;aux_fill<=0;exception_count<=0;aux_written<=0;state<=LOAD_REQ;
   end
  end
  case(state)
   LOAD_REQ:if(req_ready)begin read_beat<=0;read_bad<=0;state<=LOAD_READ;end
   LOAD_READ:begin
    if(rd_valid)begin
     if(rd_resp!=0||rd_last!=(read_beat==7))read_bad<=1;
     if(word_at<24)begin
      case(edge_word)
       0,2:pair_low<=rd_data;
       4:begin range_hold<=rd_data;if(rd_data[15:0]>rd_data[31:16]||rd_data[31:16]>448)geometry_bad<=1;end
       5:if((rd_data!=0&&rd_data!=2&&rd_data!=4)||(rd_data==0&&range_hold!=0))geometry_bad<=1;
       default:begin end
      endcase
     end else if(word_at>=38&&rd_data!=0)geometry_bad<=1;
     if(rd_last||read_beat==7)state<=LOAD_RSP;else read_beat<=read_beat+1'b1;
    end
    if(rsp_valid)begin
     if(rsp_error||read_bad||!rd_valid||!rd_last||read_beat!=7||rd_resp!=0)fail(`BLT_HWERR_BUS);
     else read_complete();
    end
   end
   LOAD_RSP:if(rsp_valid)begin if(rsp_error||read_bad)fail(`BLT_HWERR_BUS);else read_complete();end
   VALIDATE_GEOMETRY:begin if(geometry_bad)fail(`BLT_HWERR_GEOMETRY);else begin row<=0;beam<=0;state<=BEAM_INIT;end end
   BEAM_INIT:begin fetch_count<=0;state<=EDGE;end
   EDGE:begin
    if(fetch_count==0)begin flags<=vertex_read[row[4:0]]?4'b0001:4'b0000;left_bound<=0;right_bound<=0;arithmetic_bad<=0;end
    if(pipe_valid&&pipe_active)begin
     if(pipe_next_needed&&q_overflow)arithmetic_bad<=1;
     if(!flags[0])begin
      if(same_side||fraction_ambiguous||clip_ambiguous)flags<=flags|4'b0001;
      else begin
       flags<=flags|side_flag|(side_offscreen?4'b1000:4'b0000);
       if(left_side)left_bound<=clipped_left;else right_bound<=clipped_right;
      end
     end
    end
    if(fetch_count<4)fetch_count<=fetch_count+1'b1;else state<=PACK;
   end
   PACK:begin
    if(arithmetic_bad)fail(`BLT_HWERR_RANGE);
    else begin
     span_words[beam]<=completed_span;state<=ADVANCE;
     if(flags[0])begin
      if(exception_count>=20'd458752)fail(`BLT_HWERR_RANGE);
      else begin
       exception_words[aux_fill]<={13'd0,global_beam,row};exception_count<=exception_count+1'b1;aux_fill<=aux_fill+1'b1;
       if(aux_fill==15)begin aux_beats<=16;resume_state<=ADVANCE;state<=AUX_REQ;end
      end
     end
    end
   end
   ADVANCE:begin
    if({1'b0,beam}+5'd1<tile_size)begin beam<=beam+1'b1;state<=BEAM_INIT;end
    else state<=SPAN_REQ;
   end
   SPAN_REQ:if(req_ready)begin write_beat<=0;state<=SPAN_DATA;end
   SPAN_DATA:if(wr_ready)begin if(wr_last)state<=SPAN_RSP;else write_beat<=write_beat+1'b1;end
   SPAN_RSP:if(rsp_valid)begin
    if(rsp_error)fail(`BLT_HWERR_BUS);
    else if(row<447)begin row<=row+1'b1;beam<=0;state<=BEAM_INIT;end
    else if({5'd0,tile_start}+{11'd0,tile_size}<total_count)begin
     tile_start<=tile_start+tile_size;tile_size<=total_count-tile_start-tile_size>=16?5'd16:total_count-tile_start-tile_size;
     geometry_base<=geometry_base+32'd224;load_beam<=0;load_chunk<=0;geometry_bad<=0;state<=LOAD_REQ;
    end else if(aux_fill!=0)begin aux_beats<=aux_fill;resume_state<=COUNT_REQ;state<=AUX_REQ;end
    else state<=COUNT_REQ;
   end
   AUX_REQ:if(req_ready)begin write_beat<=0;state<=AUX_DATA;end
   AUX_DATA:if(wr_ready)begin if(wr_last)state<=AUX_RSP;else write_beat<=write_beat+1'b1;end
   AUX_RSP:if(rsp_valid)begin
    if(rsp_error)fail(`BLT_HWERR_BUS);
    else begin aux_written<=aux_written+aux_beats;aux_fill<=0;state<=resume_state;end
   end
   COUNT_REQ:if(req_ready)begin write_beat<=0;state<=COUNT_DATA;end
   COUNT_DATA:if(wr_ready)state<=COUNT_RSP;
   COUNT_RSP:if(rsp_valid)begin if(rsp_error)fail(`BLT_HWERR_BUS);else begin state<=IDLE;done_r<=1;error_r<=0;error_code<=0;end end
   default:begin end
  endcase
 end
end
endmodule

// Ordered opaque same-color span union, one384-bit scanline at a time.
// Source rows have4096-byte stride. Each packed word is {reserved,right9,left9};
// all ambiguous bits must have been repaired by the CPU before raster launch.
`include "include/bitblt_regs.vh"
`timescale 1ps/1ps
module bitblt_laser_span_core(
 input wire user_clk,dma_rst_n,ddr_ready,start,status_clr,
 input wire [31:0] src_addr,dst_addr,input wire [15:0] count,color,
 output wire busy,done,error,output reg [7:0] error_code,
 output wire req_valid,input wire req_ready,output wire req_write,
 output wire [31:0] req_addr,output wire [4:0] req_beats,
 output wire wr_valid,input wire wr_ready,output wire [31:0] wr_data,
 output wire [3:0] wr_strb,output wire wr_last,
 input wire rd_valid,output wire rd_ready,input wire [31:0] rd_data,
 input wire rd_last,input wire [1:0] rd_resp,
 input wire rsp_valid,output wire rsp_ready,input wire rsp_error,input wire [7:0] rsp_code
);
localparam [3:0] IDLE=0,ROW_INIT=1,READ_REQ=2,READ_DATA=3,READ_RSP=4,
 MASK_DRAIN=5,WRITE_PREP=6,WRITE_REQ=7,WRITE_DATA=8,WRITE_RSP=9;
reg [3:0] state;
reg start_d,done_r,error_r,read_bad,geometry_bad;
reg [31:0] source_row,destination_row,row_mask[0:11];
reg [15:0] count_r,color_r;
reg [10:0] read_pos;
reg [4:0] read_beats,read_beat,write_beats,write_beat;
reg [8:0] row;
reg [7:0] first_word,end_word,write_pos;
reg mask_valid;
reg [8:0] mask_left,mask_right;
wire span_bad=(|rd_data[31:18])||rd_data[8:0]>rd_data[17:9]||rd_data[17:9]>384;
wire [10:0] read_remaining={1'b0,count_r[9:0]}+(count_r==1024?11'd1024:11'd0)-read_pos;
wire [4:0] next_read_beats=read_remaining<16?read_remaining[4:0]:5'd16;
wire [31:0] read_address=source_row+{19'd0,read_pos,2'd0};
wire [31:0] write_address=destination_row+{22'd0,write_pos,2'd0};
wire [10:0] page_words=(13'd4096-{1'b0,write_address[11:0]})>>2;
wire [8:0] write_remaining={1'b0,end_word}-{1'b0,write_pos};
wire [4:0] next_write_beats=write_remaining<16 ?
 (write_remaining<page_words?write_remaining[4:0]:page_words[4:0]):
 (page_words<16?page_words[4:0]:5'd16);
wire [8:0] right_last=mask_right-9'd1;
wire [3:0] left_mask_word=mask_left[8:5],right_mask_word=right_last[8:5];
wire [31:0] low_mask=32'hffffffff<<mask_left[4:0];
wire [31:0] high_mask=32'hffffffff>>(5'd31-right_last[4:0]);
wire [7:0] mask_first_dword=mask_left[8:1];
wire [8:0] mask_end_dword=({1'b0,mask_right}+10'd1)>>1;
wire [8:0] selected_dword={1'b0,write_pos}+{4'd0,write_beat};
wire [3:0] selected_mask_word=selected_dword[7:4];
wire [4:0] selected_mask_bit={selected_dword[3:0],1'b0};
wire [1:0] selected_strobe=row_mask[selected_mask_word][selected_mask_bit+:2];
wire source_ok=src_addr>=32'h02800000&&src_addr<32'h02801000&&
 ({6'd0,src_addr[11:2]}+count<=16'd1024);
assign busy=state!=IDLE;
assign done=done_r&&!status_clr;assign error=error_r&&!status_clr;
assign req_valid=state==READ_REQ||state==WRITE_REQ;
assign req_write=state==WRITE_REQ;assign req_addr=state==READ_REQ?read_address:write_address;
assign req_beats=state==READ_REQ?next_read_beats:next_write_beats;
assign wr_valid=state==WRITE_DATA;assign wr_data={color_r,color_r};
assign wr_strb={{2{selected_strobe[1]}},{2{selected_strobe[0]}}};
assign wr_last=write_beat==write_beats-1'b1;
assign rd_ready=state==READ_DATA;
assign rsp_ready=state==READ_DATA||state==READ_RSP||state==WRITE_RSP;
integer k;
always @(posedge user_clk)begin
 if(state==ROW_INIT)for(k=0;k<12;k=k+1)row_mask[k]<=0;
 else if(mask_valid)for(k=0;k<12;k=k+1)
  if(k>=left_mask_word&&k<=right_mask_word)
   row_mask[k]<=row_mask[k]|((k==left_mask_word?low_mask:32'hffffffff)&(k==right_mask_word?high_mask:32'hffffffff));
end
task fail;
 input [7:0] code;
 begin state<=IDLE;done_r<=0;error_r<=1;error_code<=code;mask_valid<=0;end
endtask
task read_complete;
 begin
  if(read_pos+read_beats<count_r)begin read_pos<=read_pos+read_beats;state<=READ_REQ;end
  else state<=MASK_DRAIN;
 end
endtask
task row_complete;
 begin
  if(row==447)begin state<=IDLE;done_r<=1;error_r<=0;error_code<=0;end
  else begin row<=row+1'b1;source_row<=source_row+4096;destination_row<=destination_row+1280;state<=ROW_INIT;end
 end
endtask
always @(posedge user_clk or negedge dma_rst_n)begin
 if(!dma_rst_n)begin
  state<=IDLE;start_d<=0;done_r<=0;error_r<=0;error_code<=0;read_bad<=0;geometry_bad<=0;
  source_row<=0;destination_row<=0;count_r<=0;color_r<=0;read_pos<=0;read_beats<=0;read_beat<=0;write_beats<=0;write_beat<=0;
  row<=0;first_word<=192;end_word<=0;write_pos<=0;mask_valid<=0;mask_left<=0;mask_right<=0;
 end else begin
  start_d<=start;mask_valid<=0;
  if(status_clr&&!busy)begin done_r<=0;error_r<=0;error_code<=0;end
  if(start&&!start_d&&!busy)begin
   done_r<=0;error_r<=0;error_code<=0;
   if(!count||count>1024)fail(`BLT_HWERR_GEOMETRY);
   else if(src_addr[1:0]!=0)fail(`BLT_HWERR_ALIGNMENT);
   else if(!source_ok||(dst_addr!=32'h01100040&&dst_addr!=32'h01900040))fail(`BLT_HWERR_RANGE);
   else if(!ddr_ready)fail(`BLT_HWERR_NOT_READY);
   else begin source_row<=src_addr;destination_row<=dst_addr+32'h5100;count_r<=count;color_r<=color;row<=0;state<=ROW_INIT;end
  end
  if(mask_valid)begin
   if(mask_first_dword<first_word)first_word<=mask_first_dword;
   if(mask_end_dword>end_word)end_word<=mask_end_dword[7:0];
  end
  case(state)
   ROW_INIT:begin read_pos<=0;first_word<=192;end_word<=0;geometry_bad<=0;state<=READ_REQ;end
   READ_REQ:if(req_ready)begin read_beats<=next_read_beats;read_beat<=0;read_bad<=0;state<=READ_DATA;end
   READ_DATA:begin
    if(rd_valid)begin
     if(rd_resp!=0||rd_last!=(read_beat==read_beats-1'b1))read_bad<=1;
     if(span_bad)geometry_bad<=1;
     if(!span_bad&&rd_resp==0&&rd_data[8:0]<rd_data[17:9])begin
      mask_left<=rd_data[8:0];mask_right<=rd_data[17:9];mask_valid<=1;
     end
     if(rd_last||read_beat==read_beats-1'b1)state<=READ_RSP;else read_beat<=read_beat+1'b1;
    end
    if(rsp_valid)begin
     if(rsp_error||read_bad||!rd_valid||!rd_last||read_beat!=read_beats-1'b1||rd_resp!=0)fail(`BLT_HWERR_BUS);
     else if(geometry_bad||span_bad)fail(`BLT_HWERR_GEOMETRY);
     else read_complete();
    end
   end
   READ_RSP:if(rsp_valid)begin
    if(rsp_error||read_bad)fail(`BLT_HWERR_BUS);else if(geometry_bad)fail(`BLT_HWERR_GEOMETRY);else read_complete();
   end
   MASK_DRAIN:state<=WRITE_PREP;
   WRITE_PREP:begin
    if(end_word==0)row_complete();else begin write_pos<=first_word;state<=WRITE_REQ;end
   end
   WRITE_REQ:if(req_ready)begin write_beats<=next_write_beats;write_beat<=0;state<=WRITE_DATA;end
   WRITE_DATA:if(wr_ready)begin if(wr_last)state<=WRITE_RSP;else write_beat<=write_beat+1'b1;end
   WRITE_RSP:if(rsp_valid)begin
    if(rsp_error)fail(`BLT_HWERR_BUS);
    else if(write_pos+write_beats<end_word)begin write_pos<=write_pos+write_beats;state<=WRITE_REQ;end
    else row_complete();
   end
   default:begin end
  endcase
 end
end
endmodule


// Exact bounded binary64 conversion with one-bit shifts. A shared serial
// shifter avoids an eighty-bit barrel mux; vertices are prepared only once.
`timescale 1ns/1ps
module vertex_q48_decode(
 input wire clk,reset_n,start,input wire [63:0] ieee,
 output reg signed [79:0] fixed_q48,output reg invalid,valid,busy
);
reg start_d,negative,left;reg[5:0]remaining;reg[79:0]magnitude;
wire bad={1'b0,ieee[62:0]}>64'h4197d78400000000;
wire[10:0]exponent=ieee[62:52];
wire[52:0]mantissa={(exponent!=0),ieee[51:0]};
always @(posedge clk or negedge reset_n)begin
 if(!reset_n)begin
  fixed_q48<=0;invalid<=0;valid<=0;busy<=0;start_d<=0;negative<=0;left<=0;remaining<=0;magnitude<=0;
 end else begin
  start_d<=start;valid<=0;
  if(start&&!start_d&&!busy)begin
   invalid<=bad;negative<=ieee[63];busy<=1;
   if(bad||exponent<=963)begin magnitude<=0;remaining<=0;end
   else begin
    magnitude<={27'd0,mantissa};left<=exponent>=1027;
    remaining<=exponent>=1027?exponent-11'd1027:11'd1027-exponent;
   end
  end else if(busy)begin
   if(remaining!=0)begin
    magnitude<=left?{magnitude[78:0],1'b0}:{1'b0,magnitude[79:1]};remaining<=remaining-1'b1;
   end else begin fixed_q48<=negative?-$signed(magnitude):$signed(magnitude);busy<=0;valid<=1;end
  end
 end
end
endmodule


// Exact original thresholds, stored in IEEE total-order encoding. One sync ROM
// and one comparison datapath are shared by both X bounds and all Y candidates.
`timescale 1ns/1ps
module vertex_point_range #(
 parameter LEFT_FILE="",RIGHT_FILE="",TOP_FILE="",BOTTOM_FILE=""
)(
 input wire clk,reset_n,start,input wire [63:0]x_ieee,y_ieee,
 input wire signed[31:0]floor_x,floor_y,
 output reg busy,valid,output reg[19:0]point_bounds,output reg[31:0]row_range
);
reg[63:0]threshold_rom[0:2047];integer init_at;
initial begin
 for(init_at=0;init_at<2048;init_at=init_at+1)threshold_rom[init_at]=0;
 threshold_rom[0]=64'h8000000000000000;
 threshold_rom[1]=64'hbff004189374bc6b;
 threshold_rom[2]=64'hc000020c49ba5e35;
 threshold_rom[3]=64'hc008020c49ba5e35;
 threshold_rom[4]=64'hc010010624dd2f1b;
 threshold_rom[5]=64'hc014010624dd2f1b;
 threshold_rom[6]=64'hc018010624dd2f1b;
 threshold_rom[7]=64'hc01c010624dd2f1b;
 threshold_rom[8]=64'hc0200083126e978e;
 threshold_rom[9]=64'hc0220083126e978d;
 threshold_rom[10]=64'hc0240083126e978d;
 threshold_rom[11]=64'hc0260083126e978d;
 threshold_rom[12]=64'hc0280083126e978d;
 threshold_rom[13]=64'hc02a0083126e978d;
 threshold_rom[14]=64'hc02c0083126e978d;
 threshold_rom[15]=64'hc02e0083126e978d;
 threshold_rom[16]=64'hc030004189374bc7;
 threshold_rom[17]=64'hc031004189374bc7;
 threshold_rom[18]=64'hc032004189374bc7;
 threshold_rom[19]=64'hc033004189374bc7;
 threshold_rom[20]=64'hc034004189374bc7;
 threshold_rom[21]=64'hc035004189374bc7;
 threshold_rom[22]=64'hc036004189374bc7;
 threshold_rom[23]=64'hc037004189374bc7;
 threshold_rom[24]=64'hc038004189374bc7;
 threshold_rom[25]=64'hc039004189374bc7;
 threshold_rom[26]=64'hc03a004189374bc7;
 threshold_rom[27]=64'hc03b004189374bc7;
 threshold_rom[28]=64'hc03c004189374bc7;
 threshold_rom[29]=64'hc03d004189374bc7;
 threshold_rom[30]=64'hc03e004189374bc7;
 threshold_rom[31]=64'hc03f004189374bc7;
 threshold_rom[32]=64'hc0400020c49ba5e4;
 threshold_rom[33]=64'hc0408020c49ba5e3;
 threshold_rom[34]=64'hc0410020c49ba5e3;
 threshold_rom[35]=64'hc0418020c49ba5e3;
 threshold_rom[36]=64'hc0420020c49ba5e3;
 threshold_rom[37]=64'hc0428020c49ba5e3;
 threshold_rom[38]=64'hc0430020c49ba5e3;
 threshold_rom[39]=64'hc0438020c49ba5e3;
 threshold_rom[40]=64'hc0440020c49ba5e3;
 threshold_rom[41]=64'hc0448020c49ba5e3;
 threshold_rom[42]=64'hc0450020c49ba5e3;
 threshold_rom[43]=64'hc0458020c49ba5e3;
 threshold_rom[44]=64'hc0460020c49ba5e3;
 threshold_rom[45]=64'hc0468020c49ba5e3;
 threshold_rom[46]=64'hc0470020c49ba5e3;
 threshold_rom[47]=64'hc0478020c49ba5e3;
 threshold_rom[48]=64'hc0480020c49ba5e3;
 threshold_rom[49]=64'hc0488020c49ba5e3;
 threshold_rom[50]=64'hc0490020c49ba5e3;
 threshold_rom[51]=64'hc0498020c49ba5e3;
 threshold_rom[52]=64'hc04a0020c49ba5e3;
 threshold_rom[53]=64'hc04a8020c49ba5e3;
 threshold_rom[54]=64'hc04b0020c49ba5e3;
 threshold_rom[55]=64'hc04b8020c49ba5e3;
 threshold_rom[56]=64'hc04c0020c49ba5e3;
 threshold_rom[57]=64'hc04c8020c49ba5e3;
 threshold_rom[58]=64'hc04d0020c49ba5e3;
 threshold_rom[59]=64'hc04d8020c49ba5e3;
 threshold_rom[60]=64'hc04e0020c49ba5e3;
 threshold_rom[61]=64'hc04e8020c49ba5e3;
 threshold_rom[62]=64'hc04f0020c49ba5e3;
 threshold_rom[63]=64'hc04f8020c49ba5e3;
 threshold_rom[64]=64'hc0500010624dd2f2;
 threshold_rom[65]=64'hc0504010624dd2f2;
 threshold_rom[66]=64'hc0508010624dd2f2;
 threshold_rom[67]=64'hc050c010624dd2f2;
 threshold_rom[68]=64'hc0510010624dd2f2;
 threshold_rom[69]=64'hc0514010624dd2f2;
 threshold_rom[70]=64'hc0518010624dd2f2;
 threshold_rom[71]=64'hc051c010624dd2f2;
 threshold_rom[72]=64'hc0520010624dd2f2;
 threshold_rom[73]=64'hc0524010624dd2f2;
 threshold_rom[74]=64'hc0528010624dd2f2;
 threshold_rom[75]=64'hc052c010624dd2f2;
 threshold_rom[76]=64'hc0530010624dd2f2;
 threshold_rom[77]=64'hc0534010624dd2f2;
 threshold_rom[78]=64'hc0538010624dd2f2;
 threshold_rom[79]=64'hc053c010624dd2f2;
 threshold_rom[80]=64'hc0540010624dd2f2;
 threshold_rom[81]=64'hc0544010624dd2f2;
 threshold_rom[82]=64'hc0548010624dd2f2;
 threshold_rom[83]=64'hc054c010624dd2f2;
 threshold_rom[84]=64'hc0550010624dd2f2;
 threshold_rom[85]=64'hc0554010624dd2f2;
 threshold_rom[86]=64'hc0558010624dd2f2;
 threshold_rom[87]=64'hc055c010624dd2f2;
 threshold_rom[88]=64'hc0560010624dd2f2;
 threshold_rom[89]=64'hc0564010624dd2f2;
 threshold_rom[90]=64'hc0568010624dd2f2;
 threshold_rom[91]=64'hc056c010624dd2f2;
 threshold_rom[92]=64'hc0570010624dd2f2;
 threshold_rom[93]=64'hc0574010624dd2f2;
 threshold_rom[94]=64'hc0578010624dd2f2;
 threshold_rom[95]=64'hc057c010624dd2f2;
 threshold_rom[96]=64'hc0580010624dd2f2;
 threshold_rom[97]=64'hc0584010624dd2f2;
 threshold_rom[98]=64'hc0588010624dd2f2;
 threshold_rom[99]=64'hc058c010624dd2f2;
 threshold_rom[100]=64'hc0590010624dd2f2;
 threshold_rom[101]=64'hc0594010624dd2f2;
 threshold_rom[102]=64'hc0598010624dd2f2;
 threshold_rom[103]=64'hc059c010624dd2f2;
 threshold_rom[104]=64'hc05a0010624dd2f2;
 threshold_rom[105]=64'hc05a4010624dd2f2;
 threshold_rom[106]=64'hc05a8010624dd2f2;
 threshold_rom[107]=64'hc05ac010624dd2f2;
 threshold_rom[108]=64'hc05b0010624dd2f2;
 threshold_rom[109]=64'hc05b4010624dd2f2;
 threshold_rom[110]=64'hc05b8010624dd2f2;
 threshold_rom[111]=64'hc05bc010624dd2f2;
 threshold_rom[112]=64'hc05c0010624dd2f2;
 threshold_rom[113]=64'hc05c4010624dd2f2;
 threshold_rom[114]=64'hc05c8010624dd2f2;
 threshold_rom[115]=64'hc05cc010624dd2f2;
 threshold_rom[116]=64'hc05d0010624dd2f2;
 threshold_rom[117]=64'hc05d4010624dd2f2;
 threshold_rom[118]=64'hc05d8010624dd2f2;
 threshold_rom[119]=64'hc05dc010624dd2f2;
 threshold_rom[120]=64'hc05e0010624dd2f2;
 threshold_rom[121]=64'hc05e4010624dd2f2;
 threshold_rom[122]=64'hc05e8010624dd2f2;
 threshold_rom[123]=64'hc05ec010624dd2f2;
 threshold_rom[124]=64'hc05f0010624dd2f2;
 threshold_rom[125]=64'hc05f4010624dd2f2;
 threshold_rom[126]=64'hc05f8010624dd2f2;
 threshold_rom[127]=64'hc05fc010624dd2f2;
 threshold_rom[128]=64'hc06000083126e979;
 threshold_rom[129]=64'hc06020083126e979;
 threshold_rom[130]=64'hc06040083126e979;
 threshold_rom[131]=64'hc06060083126e979;
 threshold_rom[132]=64'hc06080083126e979;
 threshold_rom[133]=64'hc060a0083126e979;
 threshold_rom[134]=64'hc060c0083126e979;
 threshold_rom[135]=64'hc060e0083126e979;
 threshold_rom[136]=64'hc06100083126e979;
 threshold_rom[137]=64'hc06120083126e979;
 threshold_rom[138]=64'hc06140083126e979;
 threshold_rom[139]=64'hc06160083126e979;
 threshold_rom[140]=64'hc06180083126e979;
 threshold_rom[141]=64'hc061a0083126e979;
 threshold_rom[142]=64'hc061c0083126e979;
 threshold_rom[143]=64'hc061e0083126e979;
 threshold_rom[144]=64'hc06200083126e979;
 threshold_rom[145]=64'hc06220083126e979;
 threshold_rom[146]=64'hc06240083126e979;
 threshold_rom[147]=64'hc06260083126e979;
 threshold_rom[148]=64'hc06280083126e979;
 threshold_rom[149]=64'hc062a0083126e979;
 threshold_rom[150]=64'hc062c0083126e979;
 threshold_rom[151]=64'hc062e0083126e979;
 threshold_rom[152]=64'hc06300083126e979;
 threshold_rom[153]=64'hc06320083126e979;
 threshold_rom[154]=64'hc06340083126e979;
 threshold_rom[155]=64'hc06360083126e979;
 threshold_rom[156]=64'hc06380083126e979;
 threshold_rom[157]=64'hc063a0083126e979;
 threshold_rom[158]=64'hc063c0083126e979;
 threshold_rom[159]=64'hc063e0083126e979;
 threshold_rom[160]=64'hc06400083126e979;
 threshold_rom[161]=64'hc06420083126e979;
 threshold_rom[162]=64'hc06440083126e979;
 threshold_rom[163]=64'hc06460083126e979;
 threshold_rom[164]=64'hc06480083126e979;
 threshold_rom[165]=64'hc064a0083126e979;
 threshold_rom[166]=64'hc064c0083126e979;
 threshold_rom[167]=64'hc064e0083126e979;
 threshold_rom[168]=64'hc06500083126e979;
 threshold_rom[169]=64'hc06520083126e979;
 threshold_rom[170]=64'hc06540083126e979;
 threshold_rom[171]=64'hc06560083126e979;
 threshold_rom[172]=64'hc06580083126e979;
 threshold_rom[173]=64'hc065a0083126e979;
 threshold_rom[174]=64'hc065c0083126e979;
 threshold_rom[175]=64'hc065e0083126e979;
 threshold_rom[176]=64'hc06600083126e979;
 threshold_rom[177]=64'hc06620083126e979;
 threshold_rom[178]=64'hc06640083126e979;
 threshold_rom[179]=64'hc06660083126e979;
 threshold_rom[180]=64'hc06680083126e979;
 threshold_rom[181]=64'hc066a0083126e979;
 threshold_rom[182]=64'hc066c0083126e979;
 threshold_rom[183]=64'hc066e0083126e979;
 threshold_rom[184]=64'hc06700083126e979;
 threshold_rom[185]=64'hc06720083126e979;
 threshold_rom[186]=64'hc06740083126e979;
 threshold_rom[187]=64'hc06760083126e979;
 threshold_rom[188]=64'hc06780083126e979;
 threshold_rom[189]=64'hc067a0083126e979;
 threshold_rom[190]=64'hc067c0083126e979;
 threshold_rom[191]=64'hc067e0083126e979;
 threshold_rom[192]=64'hc06800083126e979;
 threshold_rom[193]=64'hc06820083126e979;
 threshold_rom[194]=64'hc06840083126e979;
 threshold_rom[195]=64'hc06860083126e979;
 threshold_rom[196]=64'hc06880083126e979;
 threshold_rom[197]=64'hc068a0083126e979;
 threshold_rom[198]=64'hc068c0083126e979;
 threshold_rom[199]=64'hc068e0083126e979;
 threshold_rom[200]=64'hc06900083126e979;
 threshold_rom[201]=64'hc06920083126e979;
 threshold_rom[202]=64'hc06940083126e979;
 threshold_rom[203]=64'hc06960083126e979;
 threshold_rom[204]=64'hc06980083126e979;
 threshold_rom[205]=64'hc069a0083126e979;
 threshold_rom[206]=64'hc069c0083126e979;
 threshold_rom[207]=64'hc069e0083126e979;
 threshold_rom[208]=64'hc06a00083126e979;
 threshold_rom[209]=64'hc06a20083126e979;
 threshold_rom[210]=64'hc06a40083126e979;
 threshold_rom[211]=64'hc06a60083126e979;
 threshold_rom[212]=64'hc06a80083126e979;
 threshold_rom[213]=64'hc06aa0083126e979;
 threshold_rom[214]=64'hc06ac0083126e979;
 threshold_rom[215]=64'hc06ae0083126e979;
 threshold_rom[216]=64'hc06b00083126e979;
 threshold_rom[217]=64'hc06b20083126e979;
 threshold_rom[218]=64'hc06b40083126e979;
 threshold_rom[219]=64'hc06b60083126e979;
 threshold_rom[220]=64'hc06b80083126e979;
 threshold_rom[221]=64'hc06ba0083126e979;
 threshold_rom[222]=64'hc06bc0083126e979;
 threshold_rom[223]=64'hc06be0083126e979;
 threshold_rom[224]=64'hc06c00083126e979;
 threshold_rom[225]=64'hc06c20083126e979;
 threshold_rom[226]=64'hc06c40083126e979;
 threshold_rom[227]=64'hc06c60083126e979;
 threshold_rom[228]=64'hc06c80083126e979;
 threshold_rom[229]=64'hc06ca0083126e979;
 threshold_rom[230]=64'hc06cc0083126e979;
 threshold_rom[231]=64'hc06ce0083126e979;
 threshold_rom[232]=64'hc06d00083126e979;
 threshold_rom[233]=64'hc06d20083126e979;
 threshold_rom[234]=64'hc06d40083126e979;
 threshold_rom[235]=64'hc06d60083126e979;
 threshold_rom[236]=64'hc06d80083126e979;
 threshold_rom[237]=64'hc06da0083126e979;
 threshold_rom[238]=64'hc06dc0083126e979;
 threshold_rom[239]=64'hc06de0083126e979;
 threshold_rom[240]=64'hc06e00083126e979;
 threshold_rom[241]=64'hc06e20083126e979;
 threshold_rom[242]=64'hc06e40083126e979;
 threshold_rom[243]=64'hc06e60083126e979;
 threshold_rom[244]=64'hc06e80083126e979;
 threshold_rom[245]=64'hc06ea0083126e979;
 threshold_rom[246]=64'hc06ec0083126e979;
 threshold_rom[247]=64'hc06ee0083126e979;
 threshold_rom[248]=64'hc06f00083126e979;
 threshold_rom[249]=64'hc06f20083126e979;
 threshold_rom[250]=64'hc06f40083126e979;
 threshold_rom[251]=64'hc06f60083126e979;
 threshold_rom[252]=64'hc06f80083126e979;
 threshold_rom[253]=64'hc06fa0083126e979;
 threshold_rom[254]=64'hc06fc0083126e979;
 threshold_rom[255]=64'hc06fe0083126e979;
 threshold_rom[256]=64'hc0700004189374bd;
 threshold_rom[257]=64'hc0701004189374bc;
 threshold_rom[258]=64'hc0702004189374bc;
 threshold_rom[259]=64'hc0703004189374bc;
 threshold_rom[260]=64'hc0704004189374bc;
 threshold_rom[261]=64'hc0705004189374bc;
 threshold_rom[262]=64'hc0706004189374bc;
 threshold_rom[263]=64'hc0707004189374bc;
 threshold_rom[264]=64'hc0708004189374bc;
 threshold_rom[265]=64'hc0709004189374bc;
 threshold_rom[266]=64'hc070a004189374bc;
 threshold_rom[267]=64'hc070b004189374bc;
 threshold_rom[268]=64'hc070c004189374bc;
 threshold_rom[269]=64'hc070d004189374bc;
 threshold_rom[270]=64'hc070e004189374bc;
 threshold_rom[271]=64'hc070f004189374bc;
 threshold_rom[272]=64'hc0710004189374bc;
 threshold_rom[273]=64'hc0711004189374bc;
 threshold_rom[274]=64'hc0712004189374bc;
 threshold_rom[275]=64'hc0713004189374bc;
 threshold_rom[276]=64'hc0714004189374bc;
 threshold_rom[277]=64'hc0715004189374bc;
 threshold_rom[278]=64'hc0716004189374bc;
 threshold_rom[279]=64'hc0717004189374bc;
 threshold_rom[280]=64'hc0718004189374bc;
 threshold_rom[281]=64'hc0719004189374bc;
 threshold_rom[282]=64'hc071a004189374bc;
 threshold_rom[283]=64'hc071b004189374bc;
 threshold_rom[284]=64'hc071c004189374bc;
 threshold_rom[285]=64'hc071d004189374bc;
 threshold_rom[286]=64'hc071e004189374bc;
 threshold_rom[287]=64'hc071f004189374bc;
 threshold_rom[288]=64'hc0720004189374bc;
 threshold_rom[289]=64'hc0721004189374bc;
 threshold_rom[290]=64'hc0722004189374bc;
 threshold_rom[291]=64'hc0723004189374bc;
 threshold_rom[292]=64'hc0724004189374bc;
 threshold_rom[293]=64'hc0725004189374bc;
 threshold_rom[294]=64'hc0726004189374bc;
 threshold_rom[295]=64'hc0727004189374bc;
 threshold_rom[296]=64'hc0728004189374bc;
 threshold_rom[297]=64'hc0729004189374bc;
 threshold_rom[298]=64'hc072a004189374bc;
 threshold_rom[299]=64'hc072b004189374bc;
 threshold_rom[300]=64'hc072c004189374bc;
 threshold_rom[301]=64'hc072d004189374bc;
 threshold_rom[302]=64'hc072e004189374bc;
 threshold_rom[303]=64'hc072f004189374bc;
 threshold_rom[304]=64'hc0730004189374bc;
 threshold_rom[305]=64'hc0731004189374bc;
 threshold_rom[306]=64'hc0732004189374bc;
 threshold_rom[307]=64'hc0733004189374bc;
 threshold_rom[308]=64'hc0734004189374bc;
 threshold_rom[309]=64'hc0735004189374bc;
 threshold_rom[310]=64'hc0736004189374bc;
 threshold_rom[311]=64'hc0737004189374bc;
 threshold_rom[312]=64'hc0738004189374bc;
 threshold_rom[313]=64'hc0739004189374bc;
 threshold_rom[314]=64'hc073a004189374bc;
 threshold_rom[315]=64'hc073b004189374bc;
 threshold_rom[316]=64'hc073c004189374bc;
 threshold_rom[317]=64'hc073d004189374bc;
 threshold_rom[318]=64'hc073e004189374bc;
 threshold_rom[319]=64'hc073f004189374bc;
 threshold_rom[320]=64'hc0740004189374bc;
 threshold_rom[321]=64'hc0741004189374bc;
 threshold_rom[322]=64'hc0742004189374bc;
 threshold_rom[323]=64'hc0743004189374bc;
 threshold_rom[324]=64'hc0744004189374bc;
 threshold_rom[325]=64'hc0745004189374bc;
 threshold_rom[326]=64'hc0746004189374bc;
 threshold_rom[327]=64'hc0747004189374bc;
 threshold_rom[328]=64'hc0748004189374bc;
 threshold_rom[329]=64'hc0749004189374bc;
 threshold_rom[330]=64'hc074a004189374bc;
 threshold_rom[331]=64'hc074b004189374bc;
 threshold_rom[332]=64'hc074c004189374bc;
 threshold_rom[333]=64'hc074d004189374bc;
 threshold_rom[334]=64'hc074e004189374bc;
 threshold_rom[335]=64'hc074f004189374bc;
 threshold_rom[336]=64'hc0750004189374bc;
 threshold_rom[337]=64'hc0751004189374bc;
 threshold_rom[338]=64'hc0752004189374bc;
 threshold_rom[339]=64'hc0753004189374bc;
 threshold_rom[340]=64'hc0754004189374bc;
 threshold_rom[341]=64'hc0755004189374bc;
 threshold_rom[342]=64'hc0756004189374bc;
 threshold_rom[343]=64'hc0757004189374bc;
 threshold_rom[344]=64'hc0758004189374bc;
 threshold_rom[345]=64'hc0759004189374bc;
 threshold_rom[346]=64'hc075a004189374bc;
 threshold_rom[347]=64'hc075b004189374bc;
 threshold_rom[348]=64'hc075c004189374bc;
 threshold_rom[349]=64'hc075d004189374bc;
 threshold_rom[350]=64'hc075e004189374bc;
 threshold_rom[351]=64'hc075f004189374bc;
 threshold_rom[352]=64'hc0760004189374bc;
 threshold_rom[353]=64'hc0761004189374bc;
 threshold_rom[354]=64'hc0762004189374bc;
 threshold_rom[355]=64'hc0763004189374bc;
 threshold_rom[356]=64'hc0764004189374bc;
 threshold_rom[357]=64'hc0765004189374bc;
 threshold_rom[358]=64'hc0766004189374bc;
 threshold_rom[359]=64'hc0767004189374bc;
 threshold_rom[360]=64'hc0768004189374bc;
 threshold_rom[361]=64'hc0769004189374bc;
 threshold_rom[362]=64'hc076a004189374bc;
 threshold_rom[363]=64'hc076b004189374bc;
 threshold_rom[364]=64'hc076c004189374bc;
 threshold_rom[365]=64'hc076d004189374bc;
 threshold_rom[366]=64'hc076e004189374bc;
 threshold_rom[367]=64'hc076f004189374bc;
 threshold_rom[368]=64'hc0770004189374bc;
 threshold_rom[369]=64'hc0771004189374bc;
 threshold_rom[370]=64'hc0772004189374bc;
 threshold_rom[371]=64'hc0773004189374bc;
 threshold_rom[372]=64'hc0774004189374bc;
 threshold_rom[373]=64'hc0775004189374bc;
 threshold_rom[374]=64'hc0776004189374bc;
 threshold_rom[375]=64'hc0777004189374bc;
 threshold_rom[376]=64'hc0778004189374bc;
 threshold_rom[377]=64'hc0779004189374bc;
 threshold_rom[378]=64'hc077a004189374bc;
 threshold_rom[379]=64'hc077b004189374bc;
 threshold_rom[380]=64'hc077c004189374bc;
 threshold_rom[381]=64'hc077d004189374bc;
 threshold_rom[382]=64'hc077e004189374bc;
 threshold_rom[383]=64'hc077f004189374bc;
 threshold_rom[384]=64'hc0780004189374bc;
 threshold_rom[385]=64'hbfeff7ced916872d;
 threshold_rom[386]=64'hbffffbe76c8b4397;
 threshold_rom[387]=64'hc007fdf3b645a1cc;
 threshold_rom[388]=64'hc00ffdf3b645a1cc;
 threshold_rom[389]=64'hc013fef9db22d0e6;
 threshold_rom[390]=64'hc017fef9db22d0e6;
 threshold_rom[391]=64'hc01bfef9db22d0e6;
 threshold_rom[392]=64'hc01ffef9db22d0e7;
 threshold_rom[393]=64'hc021ff7ced916874;
 threshold_rom[394]=64'hc023ff7ced916874;
 threshold_rom[395]=64'hc025ff7ced916874;
 threshold_rom[396]=64'hc027ff7ced916874;
 threshold_rom[397]=64'hc029ff7ced916874;
 threshold_rom[398]=64'hc02bff7ced916874;
 threshold_rom[399]=64'hc02dff7ced916874;
 threshold_rom[400]=64'hc02fff7ced916874;
 threshold_rom[401]=64'hc030ffbe76c8b43a;
 threshold_rom[402]=64'hc031ffbe76c8b43a;
 threshold_rom[403]=64'hc032ffbe76c8b43a;
 threshold_rom[404]=64'hc033ffbe76c8b43a;
 threshold_rom[405]=64'hc034ffbe76c8b43a;
 threshold_rom[406]=64'hc035ffbe76c8b43a;
 threshold_rom[407]=64'hc036ffbe76c8b43a;
 threshold_rom[408]=64'hc037ffbe76c8b43a;
 threshold_rom[409]=64'hc038ffbe76c8b43a;
 threshold_rom[410]=64'hc039ffbe76c8b43a;
 threshold_rom[411]=64'hc03affbe76c8b43a;
 threshold_rom[412]=64'hc03bffbe76c8b43a;
 threshold_rom[413]=64'hc03cffbe76c8b43a;
 threshold_rom[414]=64'hc03dffbe76c8b43a;
 threshold_rom[415]=64'hc03effbe76c8b43a;
 threshold_rom[416]=64'hc03fffbe76c8b43b;
 threshold_rom[417]=64'hc0407fdf3b645a1e;
 threshold_rom[418]=64'hc040ffdf3b645a1e;
 threshold_rom[419]=64'hc0417fdf3b645a1e;
 threshold_rom[420]=64'hc041ffdf3b645a1e;
 threshold_rom[421]=64'hc0427fdf3b645a1e;
 threshold_rom[422]=64'hc042ffdf3b645a1e;
 threshold_rom[423]=64'hc0437fdf3b645a1e;
 threshold_rom[424]=64'hc043ffdf3b645a1e;
 threshold_rom[425]=64'hc0447fdf3b645a1e;
 threshold_rom[426]=64'hc044ffdf3b645a1e;
 threshold_rom[427]=64'hc0457fdf3b645a1e;
 threshold_rom[428]=64'hc045ffdf3b645a1e;
 threshold_rom[429]=64'hc0467fdf3b645a1e;
 threshold_rom[430]=64'hc046ffdf3b645a1e;
 threshold_rom[431]=64'hc0477fdf3b645a1e;
 threshold_rom[432]=64'hc047ffdf3b645a1e;
 threshold_rom[433]=64'hc0487fdf3b645a1e;
 threshold_rom[434]=64'hc048ffdf3b645a1e;
 threshold_rom[435]=64'hc0497fdf3b645a1e;
 threshold_rom[436]=64'hc049ffdf3b645a1e;
 threshold_rom[437]=64'hc04a7fdf3b645a1e;
 threshold_rom[438]=64'hc04affdf3b645a1e;
 threshold_rom[439]=64'hc04b7fdf3b645a1e;
 threshold_rom[440]=64'hc04bffdf3b645a1e;
 threshold_rom[441]=64'hc04c7fdf3b645a1e;
 threshold_rom[442]=64'hc04cffdf3b645a1e;
 threshold_rom[443]=64'hc04d7fdf3b645a1e;
 threshold_rom[444]=64'hc04dffdf3b645a1e;
 threshold_rom[445]=64'hc04e7fdf3b645a1e;
 threshold_rom[446]=64'hc04effdf3b645a1e;
 threshold_rom[447]=64'hc04f7fdf3b645a1e;
 threshold_rom[448]=64'hc04fffdf3b645a1e;
 threshold_rom[449]=64'hc0503fef9db22d0f;
 threshold_rom[450]=64'hc0507fef9db22d0f;
 threshold_rom[451]=64'hc050bfef9db22d0f;
 threshold_rom[452]=64'hc050ffef9db22d0f;
 threshold_rom[453]=64'hc0513fef9db22d0f;
 threshold_rom[454]=64'hc0517fef9db22d0f;
 threshold_rom[455]=64'hc051bfef9db22d0f;
 threshold_rom[456]=64'hc051ffef9db22d0f;
 threshold_rom[457]=64'hc0523fef9db22d0f;
 threshold_rom[458]=64'hc0527fef9db22d0f;
 threshold_rom[459]=64'hc052bfef9db22d0f;
 threshold_rom[460]=64'hc052ffef9db22d0f;
 threshold_rom[461]=64'hc0533fef9db22d0f;
 threshold_rom[462]=64'hc0537fef9db22d0f;
 threshold_rom[463]=64'hc053bfef9db22d0f;
 threshold_rom[464]=64'hc053ffef9db22d0f;
 threshold_rom[465]=64'hc0543fef9db22d0f;
 threshold_rom[466]=64'hc0547fef9db22d0f;
 threshold_rom[467]=64'hc054bfef9db22d0f;
 threshold_rom[468]=64'hc054ffef9db22d0f;
 threshold_rom[469]=64'hc0553fef9db22d0f;
 threshold_rom[470]=64'hc0557fef9db22d0f;
 threshold_rom[471]=64'hc055bfef9db22d0f;
 threshold_rom[472]=64'hc055ffef9db22d0f;
 threshold_rom[473]=64'hc0563fef9db22d0f;
 threshold_rom[474]=64'hc0567fef9db22d0f;
 threshold_rom[475]=64'hc056bfef9db22d0f;
 threshold_rom[476]=64'hc056ffef9db22d0f;
 threshold_rom[477]=64'hc0573fef9db22d0f;
 threshold_rom[478]=64'hc0577fef9db22d0f;
 threshold_rom[479]=64'hc057bfef9db22d0f;
 threshold_rom[480]=64'hc057ffef9db22d0f;
 threshold_rom[481]=64'hc0583fef9db22d0f;
 threshold_rom[482]=64'hc0587fef9db22d0f;
 threshold_rom[483]=64'hc058bfef9db22d0f;
 threshold_rom[484]=64'hc058ffef9db22d0f;
 threshold_rom[485]=64'hc0593fef9db22d0f;
 threshold_rom[486]=64'hc0597fef9db22d0f;
 threshold_rom[487]=64'hc059bfef9db22d0f;
 threshold_rom[488]=64'hc059ffef9db22d0f;
 threshold_rom[489]=64'hc05a3fef9db22d0f;
 threshold_rom[490]=64'hc05a7fef9db22d0f;
 threshold_rom[491]=64'hc05abfef9db22d0f;
 threshold_rom[492]=64'hc05affef9db22d0f;
 threshold_rom[493]=64'hc05b3fef9db22d0f;
 threshold_rom[494]=64'hc05b7fef9db22d0f;
 threshold_rom[495]=64'hc05bbfef9db22d0f;
 threshold_rom[496]=64'hc05bffef9db22d0f;
 threshold_rom[497]=64'hc05c3fef9db22d0f;
 threshold_rom[498]=64'hc05c7fef9db22d0f;
 threshold_rom[499]=64'hc05cbfef9db22d0f;
 threshold_rom[500]=64'hc05cffef9db22d0f;
 threshold_rom[501]=64'hc05d3fef9db22d0f;
 threshold_rom[502]=64'hc05d7fef9db22d0f;
 threshold_rom[503]=64'hc05dbfef9db22d0f;
 threshold_rom[504]=64'hc05dffef9db22d0f;
 threshold_rom[505]=64'hc05e3fef9db22d0f;
 threshold_rom[506]=64'hc05e7fef9db22d0f;
 threshold_rom[507]=64'hc05ebfef9db22d0f;
 threshold_rom[508]=64'hc05effef9db22d0f;
 threshold_rom[509]=64'hc05f3fef9db22d0f;
 threshold_rom[510]=64'hc05f7fef9db22d0f;
 threshold_rom[511]=64'hc05fbfef9db22d0f;
 threshold_rom[512]=64'hc05fffef9db22d10;
 threshold_rom[513]=64'hc0601ff7ced91688;
 threshold_rom[514]=64'hc0603ff7ced91688;
 threshold_rom[515]=64'hc0605ff7ced91688;
 threshold_rom[516]=64'hc0607ff7ced91688;
 threshold_rom[517]=64'hc0609ff7ced91688;
 threshold_rom[518]=64'hc060bff7ced91688;
 threshold_rom[519]=64'hc060dff7ced91688;
 threshold_rom[520]=64'hc060fff7ced91688;
 threshold_rom[521]=64'hc0611ff7ced91688;
 threshold_rom[522]=64'hc0613ff7ced91688;
 threshold_rom[523]=64'hc0615ff7ced91688;
 threshold_rom[524]=64'hc0617ff7ced91688;
 threshold_rom[525]=64'hc0619ff7ced91688;
 threshold_rom[526]=64'hc061bff7ced91688;
 threshold_rom[527]=64'hc061dff7ced91688;
 threshold_rom[528]=64'hc061fff7ced91688;
 threshold_rom[529]=64'hc0621ff7ced91688;
 threshold_rom[530]=64'hc0623ff7ced91688;
 threshold_rom[531]=64'hc0625ff7ced91688;
 threshold_rom[532]=64'hc0627ff7ced91688;
 threshold_rom[533]=64'hc0629ff7ced91688;
 threshold_rom[534]=64'hc062bff7ced91688;
 threshold_rom[535]=64'hc062dff7ced91688;
 threshold_rom[536]=64'hc062fff7ced91688;
 threshold_rom[537]=64'hc0631ff7ced91688;
 threshold_rom[538]=64'hc0633ff7ced91688;
 threshold_rom[539]=64'hc0635ff7ced91688;
 threshold_rom[540]=64'hc0637ff7ced91688;
 threshold_rom[541]=64'hc0639ff7ced91688;
 threshold_rom[542]=64'hc063bff7ced91688;
 threshold_rom[543]=64'hc063dff7ced91688;
 threshold_rom[544]=64'hc063fff7ced91688;
 threshold_rom[545]=64'hc0641ff7ced91688;
 threshold_rom[546]=64'hc0643ff7ced91688;
 threshold_rom[547]=64'hc0645ff7ced91688;
 threshold_rom[548]=64'hc0647ff7ced91688;
 threshold_rom[549]=64'hc0649ff7ced91688;
 threshold_rom[550]=64'hc064bff7ced91688;
 threshold_rom[551]=64'hc064dff7ced91688;
 threshold_rom[552]=64'hc064fff7ced91688;
 threshold_rom[553]=64'hc0651ff7ced91688;
 threshold_rom[554]=64'hc0653ff7ced91688;
 threshold_rom[555]=64'hc0655ff7ced91688;
 threshold_rom[556]=64'hc0657ff7ced91688;
 threshold_rom[557]=64'hc0659ff7ced91688;
 threshold_rom[558]=64'hc065bff7ced91688;
 threshold_rom[559]=64'hc065dff7ced91688;
 threshold_rom[560]=64'hc065fff7ced91688;
 threshold_rom[561]=64'hc0661ff7ced91688;
 threshold_rom[562]=64'hc0663ff7ced91688;
 threshold_rom[563]=64'hc0665ff7ced91688;
 threshold_rom[564]=64'hc0667ff7ced91688;
 threshold_rom[565]=64'hc0669ff7ced91688;
 threshold_rom[566]=64'hc066bff7ced91688;
 threshold_rom[567]=64'hc066dff7ced91688;
 threshold_rom[568]=64'hc066fff7ced91688;
 threshold_rom[569]=64'hc0671ff7ced91688;
 threshold_rom[570]=64'hc0673ff7ced91688;
 threshold_rom[571]=64'hc0675ff7ced91688;
 threshold_rom[572]=64'hc0677ff7ced91688;
 threshold_rom[573]=64'hc0679ff7ced91688;
 threshold_rom[574]=64'hc067bff7ced91688;
 threshold_rom[575]=64'hc067dff7ced91688;
 threshold_rom[576]=64'hc067fff7ced91688;
 threshold_rom[577]=64'hc0681ff7ced91688;
 threshold_rom[578]=64'hc0683ff7ced91688;
 threshold_rom[579]=64'hc0685ff7ced91688;
 threshold_rom[580]=64'hc0687ff7ced91688;
 threshold_rom[581]=64'hc0689ff7ced91688;
 threshold_rom[582]=64'hc068bff7ced91688;
 threshold_rom[583]=64'hc068dff7ced91688;
 threshold_rom[584]=64'hc068fff7ced91688;
 threshold_rom[585]=64'hc0691ff7ced91688;
 threshold_rom[586]=64'hc0693ff7ced91688;
 threshold_rom[587]=64'hc0695ff7ced91688;
 threshold_rom[588]=64'hc0697ff7ced91688;
 threshold_rom[589]=64'hc0699ff7ced91688;
 threshold_rom[590]=64'hc069bff7ced91688;
 threshold_rom[591]=64'hc069dff7ced91688;
 threshold_rom[592]=64'hc069fff7ced91688;
 threshold_rom[593]=64'hc06a1ff7ced91688;
 threshold_rom[594]=64'hc06a3ff7ced91688;
 threshold_rom[595]=64'hc06a5ff7ced91688;
 threshold_rom[596]=64'hc06a7ff7ced91688;
 threshold_rom[597]=64'hc06a9ff7ced91688;
 threshold_rom[598]=64'hc06abff7ced91688;
 threshold_rom[599]=64'hc06adff7ced91688;
 threshold_rom[600]=64'hc06afff7ced91688;
 threshold_rom[601]=64'hc06b1ff7ced91688;
 threshold_rom[602]=64'hc06b3ff7ced91688;
 threshold_rom[603]=64'hc06b5ff7ced91688;
 threshold_rom[604]=64'hc06b7ff7ced91688;
 threshold_rom[605]=64'hc06b9ff7ced91688;
 threshold_rom[606]=64'hc06bbff7ced91688;
 threshold_rom[607]=64'hc06bdff7ced91688;
 threshold_rom[608]=64'hc06bfff7ced91688;
 threshold_rom[609]=64'hc06c1ff7ced91688;
 threshold_rom[610]=64'hc06c3ff7ced91688;
 threshold_rom[611]=64'hc06c5ff7ced91688;
 threshold_rom[612]=64'hc06c7ff7ced91688;
 threshold_rom[613]=64'hc06c9ff7ced91688;
 threshold_rom[614]=64'hc06cbff7ced91688;
 threshold_rom[615]=64'hc06cdff7ced91688;
 threshold_rom[616]=64'hc06cfff7ced91688;
 threshold_rom[617]=64'hc06d1ff7ced91688;
 threshold_rom[618]=64'hc06d3ff7ced91688;
 threshold_rom[619]=64'hc06d5ff7ced91688;
 threshold_rom[620]=64'hc06d7ff7ced91688;
 threshold_rom[621]=64'hc06d9ff7ced91688;
 threshold_rom[622]=64'hc06dbff7ced91688;
 threshold_rom[623]=64'hc06ddff7ced91688;
 threshold_rom[624]=64'hc06dfff7ced91688;
 threshold_rom[625]=64'hc06e1ff7ced91688;
 threshold_rom[626]=64'hc06e3ff7ced91688;
 threshold_rom[627]=64'hc06e5ff7ced91688;
 threshold_rom[628]=64'hc06e7ff7ced91688;
 threshold_rom[629]=64'hc06e9ff7ced91688;
 threshold_rom[630]=64'hc06ebff7ced91688;
 threshold_rom[631]=64'hc06edff7ced91688;
 threshold_rom[632]=64'hc06efff7ced91688;
 threshold_rom[633]=64'hc06f1ff7ced91688;
 threshold_rom[634]=64'hc06f3ff7ced91688;
 threshold_rom[635]=64'hc06f5ff7ced91688;
 threshold_rom[636]=64'hc06f7ff7ced91688;
 threshold_rom[637]=64'hc06f9ff7ced91688;
 threshold_rom[638]=64'hc06fbff7ced91688;
 threshold_rom[639]=64'hc06fdff7ced91688;
 threshold_rom[640]=64'hc06ffff7ced91689;
 threshold_rom[641]=64'hc0700ffbe76c8b45;
 threshold_rom[642]=64'hc0701ffbe76c8b45;
 threshold_rom[643]=64'hc0702ffbe76c8b45;
 threshold_rom[644]=64'hc0703ffbe76c8b45;
 threshold_rom[645]=64'hc0704ffbe76c8b45;
 threshold_rom[646]=64'hc0705ffbe76c8b45;
 threshold_rom[647]=64'hc0706ffbe76c8b45;
 threshold_rom[648]=64'hc0707ffbe76c8b45;
 threshold_rom[649]=64'hc0708ffbe76c8b45;
 threshold_rom[650]=64'hc0709ffbe76c8b45;
 threshold_rom[651]=64'hc070affbe76c8b45;
 threshold_rom[652]=64'hc070bffbe76c8b45;
 threshold_rom[653]=64'hc070cffbe76c8b45;
 threshold_rom[654]=64'hc070dffbe76c8b45;
 threshold_rom[655]=64'hc070effbe76c8b45;
 threshold_rom[656]=64'hc070fffbe76c8b45;
 threshold_rom[657]=64'hc0710ffbe76c8b45;
 threshold_rom[658]=64'hc0711ffbe76c8b45;
 threshold_rom[659]=64'hc0712ffbe76c8b45;
 threshold_rom[660]=64'hc0713ffbe76c8b45;
 threshold_rom[661]=64'hc0714ffbe76c8b45;
 threshold_rom[662]=64'hc0715ffbe76c8b45;
 threshold_rom[663]=64'hc0716ffbe76c8b45;
 threshold_rom[664]=64'hc0717ffbe76c8b45;
 threshold_rom[665]=64'hc0718ffbe76c8b45;
 threshold_rom[666]=64'hc0719ffbe76c8b45;
 threshold_rom[667]=64'hc071affbe76c8b45;
 threshold_rom[668]=64'hc071bffbe76c8b45;
 threshold_rom[669]=64'hc071cffbe76c8b45;
 threshold_rom[670]=64'hc071dffbe76c8b45;
 threshold_rom[671]=64'hc071effbe76c8b45;
 threshold_rom[672]=64'hc071fffbe76c8b45;
 threshold_rom[673]=64'hc0720ffbe76c8b45;
 threshold_rom[674]=64'hc0721ffbe76c8b45;
 threshold_rom[675]=64'hc0722ffbe76c8b45;
 threshold_rom[676]=64'hc0723ffbe76c8b45;
 threshold_rom[677]=64'hc0724ffbe76c8b45;
 threshold_rom[678]=64'hc0725ffbe76c8b45;
 threshold_rom[679]=64'hc0726ffbe76c8b45;
 threshold_rom[680]=64'hc0727ffbe76c8b45;
 threshold_rom[681]=64'hc0728ffbe76c8b45;
 threshold_rom[682]=64'hc0729ffbe76c8b45;
 threshold_rom[683]=64'hc072affbe76c8b45;
 threshold_rom[684]=64'hc072bffbe76c8b45;
 threshold_rom[685]=64'hc072cffbe76c8b45;
 threshold_rom[686]=64'hc072dffbe76c8b45;
 threshold_rom[687]=64'hc072effbe76c8b45;
 threshold_rom[688]=64'hc072fffbe76c8b45;
 threshold_rom[689]=64'hc0730ffbe76c8b45;
 threshold_rom[690]=64'hc0731ffbe76c8b45;
 threshold_rom[691]=64'hc0732ffbe76c8b45;
 threshold_rom[692]=64'hc0733ffbe76c8b45;
 threshold_rom[693]=64'hc0734ffbe76c8b45;
 threshold_rom[694]=64'hc0735ffbe76c8b45;
 threshold_rom[695]=64'hc0736ffbe76c8b45;
 threshold_rom[696]=64'hc0737ffbe76c8b45;
 threshold_rom[697]=64'hc0738ffbe76c8b45;
 threshold_rom[698]=64'hc0739ffbe76c8b45;
 threshold_rom[699]=64'hc073affbe76c8b45;
 threshold_rom[700]=64'hc073bffbe76c8b45;
 threshold_rom[701]=64'hc073cffbe76c8b45;
 threshold_rom[702]=64'hc073dffbe76c8b45;
 threshold_rom[703]=64'hc073effbe76c8b45;
 threshold_rom[704]=64'hc073fffbe76c8b45;
 threshold_rom[705]=64'hc0740ffbe76c8b45;
 threshold_rom[706]=64'hc0741ffbe76c8b45;
 threshold_rom[707]=64'hc0742ffbe76c8b45;
 threshold_rom[708]=64'hc0743ffbe76c8b45;
 threshold_rom[709]=64'hc0744ffbe76c8b45;
 threshold_rom[710]=64'hc0745ffbe76c8b45;
 threshold_rom[711]=64'hc0746ffbe76c8b45;
 threshold_rom[712]=64'hc0747ffbe76c8b45;
 threshold_rom[713]=64'hc0748ffbe76c8b45;
 threshold_rom[714]=64'hc0749ffbe76c8b45;
 threshold_rom[715]=64'hc074affbe76c8b45;
 threshold_rom[716]=64'hc074bffbe76c8b45;
 threshold_rom[717]=64'hc074cffbe76c8b45;
 threshold_rom[718]=64'hc074dffbe76c8b45;
 threshold_rom[719]=64'hc074effbe76c8b45;
 threshold_rom[720]=64'hc074fffbe76c8b45;
 threshold_rom[721]=64'hc0750ffbe76c8b45;
 threshold_rom[722]=64'hc0751ffbe76c8b45;
 threshold_rom[723]=64'hc0752ffbe76c8b45;
 threshold_rom[724]=64'hc0753ffbe76c8b45;
 threshold_rom[725]=64'hc0754ffbe76c8b45;
 threshold_rom[726]=64'hc0755ffbe76c8b45;
 threshold_rom[727]=64'hc0756ffbe76c8b45;
 threshold_rom[728]=64'hc0757ffbe76c8b45;
 threshold_rom[729]=64'hc0758ffbe76c8b45;
 threshold_rom[730]=64'hc0759ffbe76c8b45;
 threshold_rom[731]=64'hc075affbe76c8b45;
 threshold_rom[732]=64'hc075bffbe76c8b45;
 threshold_rom[733]=64'hc075cffbe76c8b45;
 threshold_rom[734]=64'hc075dffbe76c8b45;
 threshold_rom[735]=64'hc075effbe76c8b45;
 threshold_rom[736]=64'hc075fffbe76c8b45;
 threshold_rom[737]=64'hc0760ffbe76c8b45;
 threshold_rom[738]=64'hc0761ffbe76c8b45;
 threshold_rom[739]=64'hc0762ffbe76c8b45;
 threshold_rom[740]=64'hc0763ffbe76c8b45;
 threshold_rom[741]=64'hc0764ffbe76c8b45;
 threshold_rom[742]=64'hc0765ffbe76c8b45;
 threshold_rom[743]=64'hc0766ffbe76c8b45;
 threshold_rom[744]=64'hc0767ffbe76c8b45;
 threshold_rom[745]=64'hc0768ffbe76c8b45;
 threshold_rom[746]=64'hc0769ffbe76c8b45;
 threshold_rom[747]=64'hc076affbe76c8b45;
 threshold_rom[748]=64'hc076bffbe76c8b45;
 threshold_rom[749]=64'hc076cffbe76c8b45;
 threshold_rom[750]=64'hc076dffbe76c8b45;
 threshold_rom[751]=64'hc076effbe76c8b45;
 threshold_rom[752]=64'hc076fffbe76c8b45;
 threshold_rom[753]=64'hc0770ffbe76c8b45;
 threshold_rom[754]=64'hc0771ffbe76c8b45;
 threshold_rom[755]=64'hc0772ffbe76c8b45;
 threshold_rom[756]=64'hc0773ffbe76c8b45;
 threshold_rom[757]=64'hc0774ffbe76c8b45;
 threshold_rom[758]=64'hc0775ffbe76c8b45;
 threshold_rom[759]=64'hc0776ffbe76c8b45;
 threshold_rom[760]=64'hc0777ffbe76c8b45;
 threshold_rom[761]=64'hc0778ffbe76c8b45;
 threshold_rom[762]=64'hc0779ffbe76c8b45;
 threshold_rom[763]=64'hc077affbe76c8b45;
 threshold_rom[764]=64'hc077bffbe76c8b45;
 threshold_rom[765]=64'hc077cffbe76c8b45;
 threshold_rom[766]=64'hc077dffbe76c8b45;
 threshold_rom[767]=64'hc077effbe76c8b45;
 threshold_rom[768]=64'h40af9db22d0e5603;
 threshold_rom[769]=64'hbfeff7ced916872b;
 threshold_rom[770]=64'hbffffbe76c8b4396;
 threshold_rom[771]=64'hc007fdf3b645a1cb;
 threshold_rom[772]=64'hc00ffdf3b645a1cb;
 threshold_rom[773]=64'hc013fef9db22d0e5;
 threshold_rom[774]=64'hc017fef9db22d0e5;
 threshold_rom[775]=64'hc01bfef9db22d0e5;
 threshold_rom[776]=64'hc01ffef9db22d0e5;
 threshold_rom[777]=64'hc021ff7ced916873;
 threshold_rom[778]=64'hc023ff7ced916873;
 threshold_rom[779]=64'hc025ff7ced916873;
 threshold_rom[780]=64'hc027ff7ced916873;
 threshold_rom[781]=64'hc029ff7ced916873;
 threshold_rom[782]=64'hc02bff7ced916873;
 threshold_rom[783]=64'hc02dff7ced916873;
 threshold_rom[784]=64'hc02fff7ced916873;
 threshold_rom[785]=64'hc030ffbe76c8b439;
 threshold_rom[786]=64'hc031ffbe76c8b439;
 threshold_rom[787]=64'hc032ffbe76c8b439;
 threshold_rom[788]=64'hc033ffbe76c8b439;
 threshold_rom[789]=64'hc034ffbe76c8b439;
 threshold_rom[790]=64'hc035ffbe76c8b439;
 threshold_rom[791]=64'hc036ffbe76c8b439;
 threshold_rom[792]=64'hc037ffbe76c8b439;
 threshold_rom[793]=64'hc038ffbe76c8b439;
 threshold_rom[794]=64'hc039ffbe76c8b439;
 threshold_rom[795]=64'hc03affbe76c8b439;
 threshold_rom[796]=64'hc03bffbe76c8b439;
 threshold_rom[797]=64'hc03cffbe76c8b439;
 threshold_rom[798]=64'hc03dffbe76c8b439;
 threshold_rom[799]=64'hc03effbe76c8b439;
 threshold_rom[800]=64'hc03fffbe76c8b439;
 threshold_rom[801]=64'hc0407fdf3b645a1d;
 threshold_rom[802]=64'hc040ffdf3b645a1d;
 threshold_rom[803]=64'hc0417fdf3b645a1d;
 threshold_rom[804]=64'hc041ffdf3b645a1d;
 threshold_rom[805]=64'hc0427fdf3b645a1d;
 threshold_rom[806]=64'hc042ffdf3b645a1d;
 threshold_rom[807]=64'hc0437fdf3b645a1d;
 threshold_rom[808]=64'hc043ffdf3b645a1d;
 threshold_rom[809]=64'hc0447fdf3b645a1d;
 threshold_rom[810]=64'hc044ffdf3b645a1d;
 threshold_rom[811]=64'hc0457fdf3b645a1d;
 threshold_rom[812]=64'hc045ffdf3b645a1d;
 threshold_rom[813]=64'hc0467fdf3b645a1d;
 threshold_rom[814]=64'hc046ffdf3b645a1d;
 threshold_rom[815]=64'hc0477fdf3b645a1d;
 threshold_rom[816]=64'hc047ffdf3b645a1d;
 threshold_rom[817]=64'hc0487fdf3b645a1d;
 threshold_rom[818]=64'hc048ffdf3b645a1d;
 threshold_rom[819]=64'hc0497fdf3b645a1d;
 threshold_rom[820]=64'hc049ffdf3b645a1d;
 threshold_rom[821]=64'hc04a7fdf3b645a1d;
 threshold_rom[822]=64'hc04affdf3b645a1d;
 threshold_rom[823]=64'hc04b7fdf3b645a1d;
 threshold_rom[824]=64'hc04bffdf3b645a1d;
 threshold_rom[825]=64'hc04c7fdf3b645a1d;
 threshold_rom[826]=64'hc04cffdf3b645a1d;
 threshold_rom[827]=64'hc04d7fdf3b645a1d;
 threshold_rom[828]=64'hc04dffdf3b645a1d;
 threshold_rom[829]=64'hc04e7fdf3b645a1d;
 threshold_rom[830]=64'hc04effdf3b645a1d;
 threshold_rom[831]=64'hc04f7fdf3b645a1d;
 threshold_rom[832]=64'hc04fffdf3b645a1d;
 threshold_rom[833]=64'hc0503fef9db22d0e;
 threshold_rom[834]=64'hc0507fef9db22d0e;
 threshold_rom[835]=64'hc050bfef9db22d0e;
 threshold_rom[836]=64'hc050ffef9db22d0e;
 threshold_rom[837]=64'hc0513fef9db22d0e;
 threshold_rom[838]=64'hc0517fef9db22d0e;
 threshold_rom[839]=64'hc051bfef9db22d0e;
 threshold_rom[840]=64'hc051ffef9db22d0e;
 threshold_rom[841]=64'hc0523fef9db22d0e;
 threshold_rom[842]=64'hc0527fef9db22d0e;
 threshold_rom[843]=64'hc052bfef9db22d0e;
 threshold_rom[844]=64'hc052ffef9db22d0e;
 threshold_rom[845]=64'hc0533fef9db22d0e;
 threshold_rom[846]=64'hc0537fef9db22d0e;
 threshold_rom[847]=64'hc053bfef9db22d0e;
 threshold_rom[848]=64'hc053ffef9db22d0e;
 threshold_rom[849]=64'hc0543fef9db22d0e;
 threshold_rom[850]=64'hc0547fef9db22d0e;
 threshold_rom[851]=64'hc054bfef9db22d0e;
 threshold_rom[852]=64'hc054ffef9db22d0e;
 threshold_rom[853]=64'hc0553fef9db22d0e;
 threshold_rom[854]=64'hc0557fef9db22d0e;
 threshold_rom[855]=64'hc055bfef9db22d0e;
 threshold_rom[856]=64'hc055ffef9db22d0e;
 threshold_rom[857]=64'hc0563fef9db22d0e;
 threshold_rom[858]=64'hc0567fef9db22d0e;
 threshold_rom[859]=64'hc056bfef9db22d0e;
 threshold_rom[860]=64'hc056ffef9db22d0e;
 threshold_rom[861]=64'hc0573fef9db22d0e;
 threshold_rom[862]=64'hc0577fef9db22d0e;
 threshold_rom[863]=64'hc057bfef9db22d0e;
 threshold_rom[864]=64'hc057ffef9db22d0e;
 threshold_rom[865]=64'hc0583fef9db22d0e;
 threshold_rom[866]=64'hc0587fef9db22d0e;
 threshold_rom[867]=64'hc058bfef9db22d0e;
 threshold_rom[868]=64'hc058ffef9db22d0e;
 threshold_rom[869]=64'hc0593fef9db22d0e;
 threshold_rom[870]=64'hc0597fef9db22d0e;
 threshold_rom[871]=64'hc059bfef9db22d0e;
 threshold_rom[872]=64'hc059ffef9db22d0e;
 threshold_rom[873]=64'hc05a3fef9db22d0e;
 threshold_rom[874]=64'hc05a7fef9db22d0e;
 threshold_rom[875]=64'hc05abfef9db22d0e;
 threshold_rom[876]=64'hc05affef9db22d0e;
 threshold_rom[877]=64'hc05b3fef9db22d0e;
 threshold_rom[878]=64'hc05b7fef9db22d0e;
 threshold_rom[879]=64'hc05bbfef9db22d0e;
 threshold_rom[880]=64'hc05bffef9db22d0e;
 threshold_rom[881]=64'hc05c3fef9db22d0e;
 threshold_rom[882]=64'hc05c7fef9db22d0e;
 threshold_rom[883]=64'hc05cbfef9db22d0e;
 threshold_rom[884]=64'hc05cffef9db22d0e;
 threshold_rom[885]=64'hc05d3fef9db22d0e;
 threshold_rom[886]=64'hc05d7fef9db22d0e;
 threshold_rom[887]=64'hc05dbfef9db22d0e;
 threshold_rom[888]=64'hc05dffef9db22d0e;
 threshold_rom[889]=64'hc05e3fef9db22d0e;
 threshold_rom[890]=64'hc05e7fef9db22d0e;
 threshold_rom[891]=64'hc05ebfef9db22d0e;
 threshold_rom[892]=64'hc05effef9db22d0e;
 threshold_rom[893]=64'hc05f3fef9db22d0e;
 threshold_rom[894]=64'hc05f7fef9db22d0e;
 threshold_rom[895]=64'hc05fbfef9db22d0e;
 threshold_rom[896]=64'hc05fffef9db22d0e;
 threshold_rom[897]=64'hc0601ff7ced91687;
 threshold_rom[898]=64'hc0603ff7ced91687;
 threshold_rom[899]=64'hc0605ff7ced91687;
 threshold_rom[900]=64'hc0607ff7ced91687;
 threshold_rom[901]=64'hc0609ff7ced91687;
 threshold_rom[902]=64'hc060bff7ced91687;
 threshold_rom[903]=64'hc060dff7ced91687;
 threshold_rom[904]=64'hc060fff7ced91687;
 threshold_rom[905]=64'hc0611ff7ced91687;
 threshold_rom[906]=64'hc0613ff7ced91687;
 threshold_rom[907]=64'hc0615ff7ced91687;
 threshold_rom[908]=64'hc0617ff7ced91687;
 threshold_rom[909]=64'hc0619ff7ced91687;
 threshold_rom[910]=64'hc061bff7ced91687;
 threshold_rom[911]=64'hc061dff7ced91687;
 threshold_rom[912]=64'hc061fff7ced91687;
 threshold_rom[913]=64'hc0621ff7ced91687;
 threshold_rom[914]=64'hc0623ff7ced91687;
 threshold_rom[915]=64'hc0625ff7ced91687;
 threshold_rom[916]=64'hc0627ff7ced91687;
 threshold_rom[917]=64'hc0629ff7ced91687;
 threshold_rom[918]=64'hc062bff7ced91687;
 threshold_rom[919]=64'hc062dff7ced91687;
 threshold_rom[920]=64'hc062fff7ced91687;
 threshold_rom[921]=64'hc0631ff7ced91687;
 threshold_rom[922]=64'hc0633ff7ced91687;
 threshold_rom[923]=64'hc0635ff7ced91687;
 threshold_rom[924]=64'hc0637ff7ced91687;
 threshold_rom[925]=64'hc0639ff7ced91687;
 threshold_rom[926]=64'hc063bff7ced91687;
 threshold_rom[927]=64'hc063dff7ced91687;
 threshold_rom[928]=64'hc063fff7ced91687;
 threshold_rom[929]=64'hc0641ff7ced91687;
 threshold_rom[930]=64'hc0643ff7ced91687;
 threshold_rom[931]=64'hc0645ff7ced91687;
 threshold_rom[932]=64'hc0647ff7ced91687;
 threshold_rom[933]=64'hc0649ff7ced91687;
 threshold_rom[934]=64'hc064bff7ced91687;
 threshold_rom[935]=64'hc064dff7ced91687;
 threshold_rom[936]=64'hc064fff7ced91687;
 threshold_rom[937]=64'hc0651ff7ced91687;
 threshold_rom[938]=64'hc0653ff7ced91687;
 threshold_rom[939]=64'hc0655ff7ced91687;
 threshold_rom[940]=64'hc0657ff7ced91687;
 threshold_rom[941]=64'hc0659ff7ced91687;
 threshold_rom[942]=64'hc065bff7ced91687;
 threshold_rom[943]=64'hc065dff7ced91687;
 threshold_rom[944]=64'hc065fff7ced91687;
 threshold_rom[945]=64'hc0661ff7ced91687;
 threshold_rom[946]=64'hc0663ff7ced91687;
 threshold_rom[947]=64'hc0665ff7ced91687;
 threshold_rom[948]=64'hc0667ff7ced91687;
 threshold_rom[949]=64'hc0669ff7ced91687;
 threshold_rom[950]=64'hc066bff7ced91687;
 threshold_rom[951]=64'hc066dff7ced91687;
 threshold_rom[952]=64'hc066fff7ced91687;
 threshold_rom[953]=64'hc0671ff7ced91687;
 threshold_rom[954]=64'hc0673ff7ced91687;
 threshold_rom[955]=64'hc0675ff7ced91687;
 threshold_rom[956]=64'hc0677ff7ced91687;
 threshold_rom[957]=64'hc0679ff7ced91687;
 threshold_rom[958]=64'hc067bff7ced91687;
 threshold_rom[959]=64'hc067dff7ced91687;
 threshold_rom[960]=64'hc067fff7ced91687;
 threshold_rom[961]=64'hc0681ff7ced91687;
 threshold_rom[962]=64'hc0683ff7ced91687;
 threshold_rom[963]=64'hc0685ff7ced91687;
 threshold_rom[964]=64'hc0687ff7ced91687;
 threshold_rom[965]=64'hc0689ff7ced91687;
 threshold_rom[966]=64'hc068bff7ced91687;
 threshold_rom[967]=64'hc068dff7ced91687;
 threshold_rom[968]=64'hc068fff7ced91687;
 threshold_rom[969]=64'hc0691ff7ced91687;
 threshold_rom[970]=64'hc0693ff7ced91687;
 threshold_rom[971]=64'hc0695ff7ced91687;
 threshold_rom[972]=64'hc0697ff7ced91687;
 threshold_rom[973]=64'hc0699ff7ced91687;
 threshold_rom[974]=64'hc069bff7ced91687;
 threshold_rom[975]=64'hc069dff7ced91687;
 threshold_rom[976]=64'hc069fff7ced91687;
 threshold_rom[977]=64'hc06a1ff7ced91687;
 threshold_rom[978]=64'hc06a3ff7ced91687;
 threshold_rom[979]=64'hc06a5ff7ced91687;
 threshold_rom[980]=64'hc06a7ff7ced91687;
 threshold_rom[981]=64'hc06a9ff7ced91687;
 threshold_rom[982]=64'hc06abff7ced91687;
 threshold_rom[983]=64'hc06adff7ced91687;
 threshold_rom[984]=64'hc06afff7ced91687;
 threshold_rom[985]=64'hc06b1ff7ced91687;
 threshold_rom[986]=64'hc06b3ff7ced91687;
 threshold_rom[987]=64'hc06b5ff7ced91687;
 threshold_rom[988]=64'hc06b7ff7ced91687;
 threshold_rom[989]=64'hc06b9ff7ced91687;
 threshold_rom[990]=64'hc06bbff7ced91687;
 threshold_rom[991]=64'hc06bdff7ced91687;
 threshold_rom[992]=64'hc06bfff7ced91687;
 threshold_rom[993]=64'hc06c1ff7ced91687;
 threshold_rom[994]=64'hc06c3ff7ced91687;
 threshold_rom[995]=64'hc06c5ff7ced91687;
 threshold_rom[996]=64'hc06c7ff7ced91687;
 threshold_rom[997]=64'hc06c9ff7ced91687;
 threshold_rom[998]=64'hc06cbff7ced91687;
 threshold_rom[999]=64'hc06cdff7ced91687;
 threshold_rom[1000]=64'hc06cfff7ced91687;
 threshold_rom[1001]=64'hc06d1ff7ced91687;
 threshold_rom[1002]=64'hc06d3ff7ced91687;
 threshold_rom[1003]=64'hc06d5ff7ced91687;
 threshold_rom[1004]=64'hc06d7ff7ced91687;
 threshold_rom[1005]=64'hc06d9ff7ced91687;
 threshold_rom[1006]=64'hc06dbff7ced91687;
 threshold_rom[1007]=64'hc06ddff7ced91687;
 threshold_rom[1008]=64'hc06dfff7ced91687;
 threshold_rom[1009]=64'hc06e1ff7ced91687;
 threshold_rom[1010]=64'hc06e3ff7ced91687;
 threshold_rom[1011]=64'hc06e5ff7ced91687;
 threshold_rom[1012]=64'hc06e7ff7ced91687;
 threshold_rom[1013]=64'hc06e9ff7ced91687;
 threshold_rom[1014]=64'hc06ebff7ced91687;
 threshold_rom[1015]=64'hc06edff7ced91687;
 threshold_rom[1016]=64'hc06efff7ced91687;
 threshold_rom[1017]=64'hc06f1ff7ced91687;
 threshold_rom[1018]=64'hc06f3ff7ced91687;
 threshold_rom[1019]=64'hc06f5ff7ced91687;
 threshold_rom[1020]=64'hc06f7ff7ced91687;
 threshold_rom[1021]=64'hc06f9ff7ced91687;
 threshold_rom[1022]=64'hc06fbff7ced91687;
 threshold_rom[1023]=64'hc06fdff7ced91687;
 threshold_rom[1024]=64'hc06ffff7ced91687;
 threshold_rom[1025]=64'hc0700ffbe76c8b44;
 threshold_rom[1026]=64'hc0701ffbe76c8b44;
 threshold_rom[1027]=64'hc0702ffbe76c8b44;
 threshold_rom[1028]=64'hc0703ffbe76c8b44;
 threshold_rom[1029]=64'hc0704ffbe76c8b44;
 threshold_rom[1030]=64'hc0705ffbe76c8b44;
 threshold_rom[1031]=64'hc0706ffbe76c8b44;
 threshold_rom[1032]=64'hc0707ffbe76c8b44;
 threshold_rom[1033]=64'hc0708ffbe76c8b44;
 threshold_rom[1034]=64'hc0709ffbe76c8b44;
 threshold_rom[1035]=64'hc070affbe76c8b44;
 threshold_rom[1036]=64'hc070bffbe76c8b44;
 threshold_rom[1037]=64'hc070cffbe76c8b44;
 threshold_rom[1038]=64'hc070dffbe76c8b44;
 threshold_rom[1039]=64'hc070effbe76c8b44;
 threshold_rom[1040]=64'hc070fffbe76c8b44;
 threshold_rom[1041]=64'hc0710ffbe76c8b44;
 threshold_rom[1042]=64'hc0711ffbe76c8b44;
 threshold_rom[1043]=64'hc0712ffbe76c8b44;
 threshold_rom[1044]=64'hc0713ffbe76c8b44;
 threshold_rom[1045]=64'hc0714ffbe76c8b44;
 threshold_rom[1046]=64'hc0715ffbe76c8b44;
 threshold_rom[1047]=64'hc0716ffbe76c8b44;
 threshold_rom[1048]=64'hc0717ffbe76c8b44;
 threshold_rom[1049]=64'hc0718ffbe76c8b44;
 threshold_rom[1050]=64'hc0719ffbe76c8b44;
 threshold_rom[1051]=64'hc071affbe76c8b44;
 threshold_rom[1052]=64'hc071bffbe76c8b44;
 threshold_rom[1053]=64'hc071cffbe76c8b44;
 threshold_rom[1054]=64'hc071dffbe76c8b44;
 threshold_rom[1055]=64'hc071effbe76c8b44;
 threshold_rom[1056]=64'hc071fffbe76c8b44;
 threshold_rom[1057]=64'hc0720ffbe76c8b44;
 threshold_rom[1058]=64'hc0721ffbe76c8b44;
 threshold_rom[1059]=64'hc0722ffbe76c8b44;
 threshold_rom[1060]=64'hc0723ffbe76c8b44;
 threshold_rom[1061]=64'hc0724ffbe76c8b44;
 threshold_rom[1062]=64'hc0725ffbe76c8b44;
 threshold_rom[1063]=64'hc0726ffbe76c8b44;
 threshold_rom[1064]=64'hc0727ffbe76c8b44;
 threshold_rom[1065]=64'hc0728ffbe76c8b44;
 threshold_rom[1066]=64'hc0729ffbe76c8b44;
 threshold_rom[1067]=64'hc072affbe76c8b44;
 threshold_rom[1068]=64'hc072bffbe76c8b44;
 threshold_rom[1069]=64'hc072cffbe76c8b44;
 threshold_rom[1070]=64'hc072dffbe76c8b44;
 threshold_rom[1071]=64'hc072effbe76c8b44;
 threshold_rom[1072]=64'hc072fffbe76c8b44;
 threshold_rom[1073]=64'hc0730ffbe76c8b44;
 threshold_rom[1074]=64'hc0731ffbe76c8b44;
 threshold_rom[1075]=64'hc0732ffbe76c8b44;
 threshold_rom[1076]=64'hc0733ffbe76c8b44;
 threshold_rom[1077]=64'hc0734ffbe76c8b44;
 threshold_rom[1078]=64'hc0735ffbe76c8b44;
 threshold_rom[1079]=64'hc0736ffbe76c8b44;
 threshold_rom[1080]=64'hc0737ffbe76c8b44;
 threshold_rom[1081]=64'hc0738ffbe76c8b44;
 threshold_rom[1082]=64'hc0739ffbe76c8b44;
 threshold_rom[1083]=64'hc073affbe76c8b44;
 threshold_rom[1084]=64'hc073bffbe76c8b44;
 threshold_rom[1085]=64'hc073cffbe76c8b44;
 threshold_rom[1086]=64'hc073dffbe76c8b44;
 threshold_rom[1087]=64'hc073effbe76c8b44;
 threshold_rom[1088]=64'hc073fffbe76c8b44;
 threshold_rom[1089]=64'hc0740ffbe76c8b44;
 threshold_rom[1090]=64'hc0741ffbe76c8b44;
 threshold_rom[1091]=64'hc0742ffbe76c8b44;
 threshold_rom[1092]=64'hc0743ffbe76c8b44;
 threshold_rom[1093]=64'hc0744ffbe76c8b44;
 threshold_rom[1094]=64'hc0745ffbe76c8b44;
 threshold_rom[1095]=64'hc0746ffbe76c8b44;
 threshold_rom[1096]=64'hc0747ffbe76c8b44;
 threshold_rom[1097]=64'hc0748ffbe76c8b44;
 threshold_rom[1098]=64'hc0749ffbe76c8b44;
 threshold_rom[1099]=64'hc074affbe76c8b44;
 threshold_rom[1100]=64'hc074bffbe76c8b44;
 threshold_rom[1101]=64'hc074cffbe76c8b44;
 threshold_rom[1102]=64'hc074dffbe76c8b44;
 threshold_rom[1103]=64'hc074effbe76c8b44;
 threshold_rom[1104]=64'hc074fffbe76c8b44;
 threshold_rom[1105]=64'hc0750ffbe76c8b44;
 threshold_rom[1106]=64'hc0751ffbe76c8b44;
 threshold_rom[1107]=64'hc0752ffbe76c8b44;
 threshold_rom[1108]=64'hc0753ffbe76c8b44;
 threshold_rom[1109]=64'hc0754ffbe76c8b44;
 threshold_rom[1110]=64'hc0755ffbe76c8b44;
 threshold_rom[1111]=64'hc0756ffbe76c8b44;
 threshold_rom[1112]=64'hc0757ffbe76c8b44;
 threshold_rom[1113]=64'hc0758ffbe76c8b44;
 threshold_rom[1114]=64'hc0759ffbe76c8b44;
 threshold_rom[1115]=64'hc075affbe76c8b44;
 threshold_rom[1116]=64'hc075bffbe76c8b44;
 threshold_rom[1117]=64'hc075cffbe76c8b44;
 threshold_rom[1118]=64'hc075dffbe76c8b44;
 threshold_rom[1119]=64'hc075effbe76c8b44;
 threshold_rom[1120]=64'hc075fffbe76c8b44;
 threshold_rom[1121]=64'hc0760ffbe76c8b44;
 threshold_rom[1122]=64'hc0761ffbe76c8b44;
 threshold_rom[1123]=64'hc0762ffbe76c8b44;
 threshold_rom[1124]=64'hc0763ffbe76c8b44;
 threshold_rom[1125]=64'hc0764ffbe76c8b44;
 threshold_rom[1126]=64'hc0765ffbe76c8b44;
 threshold_rom[1127]=64'hc0766ffbe76c8b44;
 threshold_rom[1128]=64'hc0767ffbe76c8b44;
 threshold_rom[1129]=64'hc0768ffbe76c8b44;
 threshold_rom[1130]=64'hc0769ffbe76c8b44;
 threshold_rom[1131]=64'hc076affbe76c8b44;
 threshold_rom[1132]=64'hc076bffbe76c8b44;
 threshold_rom[1133]=64'hc076cffbe76c8b44;
 threshold_rom[1134]=64'hc076dffbe76c8b44;
 threshold_rom[1135]=64'hc076effbe76c8b44;
 threshold_rom[1136]=64'hc076fffbe76c8b44;
 threshold_rom[1137]=64'hc0770ffbe76c8b44;
 threshold_rom[1138]=64'hc0771ffbe76c8b44;
 threshold_rom[1139]=64'hc0772ffbe76c8b44;
 threshold_rom[1140]=64'hc0773ffbe76c8b44;
 threshold_rom[1141]=64'hc0774ffbe76c8b44;
 threshold_rom[1142]=64'hc0775ffbe76c8b44;
 threshold_rom[1143]=64'hc0776ffbe76c8b44;
 threshold_rom[1144]=64'hc0777ffbe76c8b44;
 threshold_rom[1145]=64'hc0778ffbe76c8b44;
 threshold_rom[1146]=64'hc0779ffbe76c8b44;
 threshold_rom[1147]=64'hc077affbe76c8b44;
 threshold_rom[1148]=64'hc077bffbe76c8b44;
 threshold_rom[1149]=64'hc077cffbe76c8b44;
 threshold_rom[1150]=64'hc077dffbe76c8b44;
 threshold_rom[1151]=64'hc077effbe76c8b44;
 threshold_rom[1152]=64'hc077fffbe76c8b44;
 threshold_rom[1153]=64'hc0780ffbe76c8b44;
 threshold_rom[1154]=64'hc0781ffbe76c8b44;
 threshold_rom[1155]=64'hc0782ffbe76c8b44;
 threshold_rom[1156]=64'hc0783ffbe76c8b44;
 threshold_rom[1157]=64'hc0784ffbe76c8b44;
 threshold_rom[1158]=64'hc0785ffbe76c8b44;
 threshold_rom[1159]=64'hc0786ffbe76c8b44;
 threshold_rom[1160]=64'hc0787ffbe76c8b44;
 threshold_rom[1161]=64'hc0788ffbe76c8b44;
 threshold_rom[1162]=64'hc0789ffbe76c8b44;
 threshold_rom[1163]=64'hc078affbe76c8b44;
 threshold_rom[1164]=64'hc078bffbe76c8b44;
 threshold_rom[1165]=64'hc078cffbe76c8b44;
 threshold_rom[1166]=64'hc078dffbe76c8b44;
 threshold_rom[1167]=64'hc078effbe76c8b44;
 threshold_rom[1168]=64'hc078fffbe76c8b44;
 threshold_rom[1169]=64'hc0790ffbe76c8b44;
 threshold_rom[1170]=64'hc0791ffbe76c8b44;
 threshold_rom[1171]=64'hc0792ffbe76c8b44;
 threshold_rom[1172]=64'hc0793ffbe76c8b44;
 threshold_rom[1173]=64'hc0794ffbe76c8b44;
 threshold_rom[1174]=64'hc0795ffbe76c8b44;
 threshold_rom[1175]=64'hc0796ffbe76c8b44;
 threshold_rom[1176]=64'hc0797ffbe76c8b44;
 threshold_rom[1177]=64'hc0798ffbe76c8b44;
 threshold_rom[1178]=64'hc0799ffbe76c8b44;
 threshold_rom[1179]=64'hc079affbe76c8b44;
 threshold_rom[1180]=64'hc079bffbe76c8b44;
 threshold_rom[1181]=64'hc079cffbe76c8b44;
 threshold_rom[1182]=64'hc079dffbe76c8b44;
 threshold_rom[1183]=64'hc079effbe76c8b44;
 threshold_rom[1184]=64'hc079fffbe76c8b44;
 threshold_rom[1185]=64'hc07a0ffbe76c8b44;
 threshold_rom[1186]=64'hc07a1ffbe76c8b44;
 threshold_rom[1187]=64'hc07a2ffbe76c8b44;
 threshold_rom[1188]=64'hc07a3ffbe76c8b44;
 threshold_rom[1189]=64'hc07a4ffbe76c8b44;
 threshold_rom[1190]=64'hc07a5ffbe76c8b44;
 threshold_rom[1191]=64'hc07a6ffbe76c8b44;
 threshold_rom[1192]=64'hc07a7ffbe76c8b44;
 threshold_rom[1193]=64'hc07a8ffbe76c8b44;
 threshold_rom[1194]=64'hc07a9ffbe76c8b44;
 threshold_rom[1195]=64'hc07aaffbe76c8b44;
 threshold_rom[1196]=64'hc07abffbe76c8b44;
 threshold_rom[1197]=64'hc07acffbe76c8b44;
 threshold_rom[1198]=64'hc07adffbe76c8b44;
 threshold_rom[1199]=64'hc07aeffbe76c8b44;
 threshold_rom[1200]=64'hc07afffbe76c8b44;
 threshold_rom[1201]=64'hc07b0ffbe76c8b44;
 threshold_rom[1202]=64'hc07b1ffbe76c8b44;
 threshold_rom[1203]=64'hc07b2ffbe76c8b44;
 threshold_rom[1204]=64'hc07b3ffbe76c8b44;
 threshold_rom[1205]=64'hc07b4ffbe76c8b44;
 threshold_rom[1206]=64'hc07b5ffbe76c8b44;
 threshold_rom[1207]=64'hc07b6ffbe76c8b44;
 threshold_rom[1208]=64'hc07b7ffbe76c8b44;
 threshold_rom[1209]=64'hc07b8ffbe76c8b44;
 threshold_rom[1210]=64'hc07b9ffbe76c8b44;
 threshold_rom[1211]=64'hc07baffbe76c8b44;
 threshold_rom[1212]=64'hc07bbffbe76c8b44;
 threshold_rom[1213]=64'hc07bcffbe76c8b44;
 threshold_rom[1214]=64'hc07bdffbe76c8b44;
 threshold_rom[1215]=64'hc07beffbe76c8b44;
 threshold_rom[1216]=64'hbff004189374bc6a;
 threshold_rom[1217]=64'hc000020c49ba5e35;
 threshold_rom[1218]=64'hc008020c49ba5e35;
 threshold_rom[1219]=64'hc010010624dd2f1a;
 threshold_rom[1220]=64'hc014010624dd2f1a;
 threshold_rom[1221]=64'hc018010624dd2f1a;
 threshold_rom[1222]=64'hc01c010624dd2f1a;
 threshold_rom[1223]=64'hc0200083126e978d;
 threshold_rom[1224]=64'hc0220083126e978d;
 threshold_rom[1225]=64'hc0240083126e978d;
 threshold_rom[1226]=64'hc0260083126e978d;
 threshold_rom[1227]=64'hc0280083126e978d;
 threshold_rom[1228]=64'hc02a0083126e978d;
 threshold_rom[1229]=64'hc02c0083126e978d;
 threshold_rom[1230]=64'hc02e0083126e978d;
 threshold_rom[1231]=64'hc030004189374bc7;
 threshold_rom[1232]=64'hc031004189374bc7;
 threshold_rom[1233]=64'hc032004189374bc7;
 threshold_rom[1234]=64'hc033004189374bc7;
 threshold_rom[1235]=64'hc034004189374bc7;
 threshold_rom[1236]=64'hc035004189374bc7;
 threshold_rom[1237]=64'hc036004189374bc7;
 threshold_rom[1238]=64'hc037004189374bc7;
 threshold_rom[1239]=64'hc038004189374bc7;
 threshold_rom[1240]=64'hc039004189374bc7;
 threshold_rom[1241]=64'hc03a004189374bc7;
 threshold_rom[1242]=64'hc03b004189374bc7;
 threshold_rom[1243]=64'hc03c004189374bc7;
 threshold_rom[1244]=64'hc03d004189374bc7;
 threshold_rom[1245]=64'hc03e004189374bc7;
 threshold_rom[1246]=64'hc03f004189374bc7;
 threshold_rom[1247]=64'hc0400020c49ba5e3;
 threshold_rom[1248]=64'hc0408020c49ba5e3;
 threshold_rom[1249]=64'hc0410020c49ba5e3;
 threshold_rom[1250]=64'hc0418020c49ba5e3;
 threshold_rom[1251]=64'hc0420020c49ba5e3;
 threshold_rom[1252]=64'hc0428020c49ba5e3;
 threshold_rom[1253]=64'hc0430020c49ba5e3;
 threshold_rom[1254]=64'hc0438020c49ba5e3;
 threshold_rom[1255]=64'hc0440020c49ba5e3;
 threshold_rom[1256]=64'hc0448020c49ba5e3;
 threshold_rom[1257]=64'hc0450020c49ba5e3;
 threshold_rom[1258]=64'hc0458020c49ba5e3;
 threshold_rom[1259]=64'hc0460020c49ba5e3;
 threshold_rom[1260]=64'hc0468020c49ba5e3;
 threshold_rom[1261]=64'hc0470020c49ba5e3;
 threshold_rom[1262]=64'hc0478020c49ba5e3;
 threshold_rom[1263]=64'hc0480020c49ba5e3;
 threshold_rom[1264]=64'hc0488020c49ba5e3;
 threshold_rom[1265]=64'hc0490020c49ba5e3;
 threshold_rom[1266]=64'hc0498020c49ba5e3;
 threshold_rom[1267]=64'hc04a0020c49ba5e3;
 threshold_rom[1268]=64'hc04a8020c49ba5e3;
 threshold_rom[1269]=64'hc04b0020c49ba5e3;
 threshold_rom[1270]=64'hc04b8020c49ba5e3;
 threshold_rom[1271]=64'hc04c0020c49ba5e3;
 threshold_rom[1272]=64'hc04c8020c49ba5e3;
 threshold_rom[1273]=64'hc04d0020c49ba5e3;
 threshold_rom[1274]=64'hc04d8020c49ba5e3;
 threshold_rom[1275]=64'hc04e0020c49ba5e3;
 threshold_rom[1276]=64'hc04e8020c49ba5e3;
 threshold_rom[1277]=64'hc04f0020c49ba5e3;
 threshold_rom[1278]=64'hc04f8020c49ba5e3;
 threshold_rom[1279]=64'hc0500010624dd2f2;
 threshold_rom[1280]=64'hc0504010624dd2f2;
 threshold_rom[1281]=64'hc0508010624dd2f2;
 threshold_rom[1282]=64'hc050c010624dd2f2;
 threshold_rom[1283]=64'hc0510010624dd2f2;
 threshold_rom[1284]=64'hc0514010624dd2f2;
 threshold_rom[1285]=64'hc0518010624dd2f2;
 threshold_rom[1286]=64'hc051c010624dd2f2;
 threshold_rom[1287]=64'hc0520010624dd2f2;
 threshold_rom[1288]=64'hc0524010624dd2f2;
 threshold_rom[1289]=64'hc0528010624dd2f2;
 threshold_rom[1290]=64'hc052c010624dd2f2;
 threshold_rom[1291]=64'hc0530010624dd2f2;
 threshold_rom[1292]=64'hc0534010624dd2f2;
 threshold_rom[1293]=64'hc0538010624dd2f2;
 threshold_rom[1294]=64'hc053c010624dd2f2;
 threshold_rom[1295]=64'hc0540010624dd2f2;
 threshold_rom[1296]=64'hc0544010624dd2f2;
 threshold_rom[1297]=64'hc0548010624dd2f2;
 threshold_rom[1298]=64'hc054c010624dd2f2;
 threshold_rom[1299]=64'hc0550010624dd2f2;
 threshold_rom[1300]=64'hc0554010624dd2f2;
 threshold_rom[1301]=64'hc0558010624dd2f2;
 threshold_rom[1302]=64'hc055c010624dd2f2;
 threshold_rom[1303]=64'hc0560010624dd2f2;
 threshold_rom[1304]=64'hc0564010624dd2f2;
 threshold_rom[1305]=64'hc0568010624dd2f2;
 threshold_rom[1306]=64'hc056c010624dd2f2;
 threshold_rom[1307]=64'hc0570010624dd2f2;
 threshold_rom[1308]=64'hc0574010624dd2f2;
 threshold_rom[1309]=64'hc0578010624dd2f2;
 threshold_rom[1310]=64'hc057c010624dd2f2;
 threshold_rom[1311]=64'hc0580010624dd2f2;
 threshold_rom[1312]=64'hc0584010624dd2f2;
 threshold_rom[1313]=64'hc0588010624dd2f2;
 threshold_rom[1314]=64'hc058c010624dd2f2;
 threshold_rom[1315]=64'hc0590010624dd2f2;
 threshold_rom[1316]=64'hc0594010624dd2f2;
 threshold_rom[1317]=64'hc0598010624dd2f2;
 threshold_rom[1318]=64'hc059c010624dd2f2;
 threshold_rom[1319]=64'hc05a0010624dd2f2;
 threshold_rom[1320]=64'hc05a4010624dd2f2;
 threshold_rom[1321]=64'hc05a8010624dd2f2;
 threshold_rom[1322]=64'hc05ac010624dd2f2;
 threshold_rom[1323]=64'hc05b0010624dd2f2;
 threshold_rom[1324]=64'hc05b4010624dd2f2;
 threshold_rom[1325]=64'hc05b8010624dd2f2;
 threshold_rom[1326]=64'hc05bc010624dd2f2;
 threshold_rom[1327]=64'hc05c0010624dd2f2;
 threshold_rom[1328]=64'hc05c4010624dd2f2;
 threshold_rom[1329]=64'hc05c8010624dd2f2;
 threshold_rom[1330]=64'hc05cc010624dd2f2;
 threshold_rom[1331]=64'hc05d0010624dd2f2;
 threshold_rom[1332]=64'hc05d4010624dd2f2;
 threshold_rom[1333]=64'hc05d8010624dd2f2;
 threshold_rom[1334]=64'hc05dc010624dd2f2;
 threshold_rom[1335]=64'hc05e0010624dd2f2;
 threshold_rom[1336]=64'hc05e4010624dd2f2;
 threshold_rom[1337]=64'hc05e8010624dd2f2;
 threshold_rom[1338]=64'hc05ec010624dd2f2;
 threshold_rom[1339]=64'hc05f0010624dd2f2;
 threshold_rom[1340]=64'hc05f4010624dd2f2;
 threshold_rom[1341]=64'hc05f8010624dd2f2;
 threshold_rom[1342]=64'hc05fc010624dd2f2;
 threshold_rom[1343]=64'hc06000083126e979;
 threshold_rom[1344]=64'hc06020083126e979;
 threshold_rom[1345]=64'hc06040083126e979;
 threshold_rom[1346]=64'hc06060083126e979;
 threshold_rom[1347]=64'hc06080083126e979;
 threshold_rom[1348]=64'hc060a0083126e979;
 threshold_rom[1349]=64'hc060c0083126e979;
 threshold_rom[1350]=64'hc060e0083126e979;
 threshold_rom[1351]=64'hc06100083126e979;
 threshold_rom[1352]=64'hc06120083126e979;
 threshold_rom[1353]=64'hc06140083126e979;
 threshold_rom[1354]=64'hc06160083126e979;
 threshold_rom[1355]=64'hc06180083126e979;
 threshold_rom[1356]=64'hc061a0083126e979;
 threshold_rom[1357]=64'hc061c0083126e979;
 threshold_rom[1358]=64'hc061e0083126e979;
 threshold_rom[1359]=64'hc06200083126e979;
 threshold_rom[1360]=64'hc06220083126e979;
 threshold_rom[1361]=64'hc06240083126e979;
 threshold_rom[1362]=64'hc06260083126e979;
 threshold_rom[1363]=64'hc06280083126e979;
 threshold_rom[1364]=64'hc062a0083126e979;
 threshold_rom[1365]=64'hc062c0083126e979;
 threshold_rom[1366]=64'hc062e0083126e979;
 threshold_rom[1367]=64'hc06300083126e979;
 threshold_rom[1368]=64'hc06320083126e979;
 threshold_rom[1369]=64'hc06340083126e979;
 threshold_rom[1370]=64'hc06360083126e979;
 threshold_rom[1371]=64'hc06380083126e979;
 threshold_rom[1372]=64'hc063a0083126e979;
 threshold_rom[1373]=64'hc063c0083126e979;
 threshold_rom[1374]=64'hc063e0083126e979;
 threshold_rom[1375]=64'hc06400083126e979;
 threshold_rom[1376]=64'hc06420083126e979;
 threshold_rom[1377]=64'hc06440083126e979;
 threshold_rom[1378]=64'hc06460083126e979;
 threshold_rom[1379]=64'hc06480083126e979;
 threshold_rom[1380]=64'hc064a0083126e979;
 threshold_rom[1381]=64'hc064c0083126e979;
 threshold_rom[1382]=64'hc064e0083126e979;
 threshold_rom[1383]=64'hc06500083126e979;
 threshold_rom[1384]=64'hc06520083126e979;
 threshold_rom[1385]=64'hc06540083126e979;
 threshold_rom[1386]=64'hc06560083126e979;
 threshold_rom[1387]=64'hc06580083126e979;
 threshold_rom[1388]=64'hc065a0083126e979;
 threshold_rom[1389]=64'hc065c0083126e979;
 threshold_rom[1390]=64'hc065e0083126e979;
 threshold_rom[1391]=64'hc06600083126e979;
 threshold_rom[1392]=64'hc06620083126e979;
 threshold_rom[1393]=64'hc06640083126e979;
 threshold_rom[1394]=64'hc06660083126e979;
 threshold_rom[1395]=64'hc06680083126e979;
 threshold_rom[1396]=64'hc066a0083126e979;
 threshold_rom[1397]=64'hc066c0083126e979;
 threshold_rom[1398]=64'hc066e0083126e979;
 threshold_rom[1399]=64'hc06700083126e979;
 threshold_rom[1400]=64'hc06720083126e979;
 threshold_rom[1401]=64'hc06740083126e979;
 threshold_rom[1402]=64'hc06760083126e979;
 threshold_rom[1403]=64'hc06780083126e979;
 threshold_rom[1404]=64'hc067a0083126e979;
 threshold_rom[1405]=64'hc067c0083126e979;
 threshold_rom[1406]=64'hc067e0083126e979;
 threshold_rom[1407]=64'hc06800083126e979;
 threshold_rom[1408]=64'hc06820083126e979;
 threshold_rom[1409]=64'hc06840083126e979;
 threshold_rom[1410]=64'hc06860083126e979;
 threshold_rom[1411]=64'hc06880083126e979;
 threshold_rom[1412]=64'hc068a0083126e979;
 threshold_rom[1413]=64'hc068c0083126e979;
 threshold_rom[1414]=64'hc068e0083126e979;
 threshold_rom[1415]=64'hc06900083126e979;
 threshold_rom[1416]=64'hc06920083126e979;
 threshold_rom[1417]=64'hc06940083126e979;
 threshold_rom[1418]=64'hc06960083126e979;
 threshold_rom[1419]=64'hc06980083126e979;
 threshold_rom[1420]=64'hc069a0083126e979;
 threshold_rom[1421]=64'hc069c0083126e979;
 threshold_rom[1422]=64'hc069e0083126e979;
 threshold_rom[1423]=64'hc06a00083126e979;
 threshold_rom[1424]=64'hc06a20083126e979;
 threshold_rom[1425]=64'hc06a40083126e979;
 threshold_rom[1426]=64'hc06a60083126e979;
 threshold_rom[1427]=64'hc06a80083126e979;
 threshold_rom[1428]=64'hc06aa0083126e979;
 threshold_rom[1429]=64'hc06ac0083126e979;
 threshold_rom[1430]=64'hc06ae0083126e979;
 threshold_rom[1431]=64'hc06b00083126e979;
 threshold_rom[1432]=64'hc06b20083126e979;
 threshold_rom[1433]=64'hc06b40083126e979;
 threshold_rom[1434]=64'hc06b60083126e979;
 threshold_rom[1435]=64'hc06b80083126e979;
 threshold_rom[1436]=64'hc06ba0083126e979;
 threshold_rom[1437]=64'hc06bc0083126e979;
 threshold_rom[1438]=64'hc06be0083126e979;
 threshold_rom[1439]=64'hc06c00083126e979;
 threshold_rom[1440]=64'hc06c20083126e979;
 threshold_rom[1441]=64'hc06c40083126e979;
 threshold_rom[1442]=64'hc06c60083126e979;
 threshold_rom[1443]=64'hc06c80083126e979;
 threshold_rom[1444]=64'hc06ca0083126e979;
 threshold_rom[1445]=64'hc06cc0083126e979;
 threshold_rom[1446]=64'hc06ce0083126e979;
 threshold_rom[1447]=64'hc06d00083126e979;
 threshold_rom[1448]=64'hc06d20083126e979;
 threshold_rom[1449]=64'hc06d40083126e979;
 threshold_rom[1450]=64'hc06d60083126e979;
 threshold_rom[1451]=64'hc06d80083126e979;
 threshold_rom[1452]=64'hc06da0083126e979;
 threshold_rom[1453]=64'hc06dc0083126e979;
 threshold_rom[1454]=64'hc06de0083126e979;
 threshold_rom[1455]=64'hc06e00083126e979;
 threshold_rom[1456]=64'hc06e20083126e979;
 threshold_rom[1457]=64'hc06e40083126e979;
 threshold_rom[1458]=64'hc06e60083126e979;
 threshold_rom[1459]=64'hc06e80083126e979;
 threshold_rom[1460]=64'hc06ea0083126e979;
 threshold_rom[1461]=64'hc06ec0083126e979;
 threshold_rom[1462]=64'hc06ee0083126e979;
 threshold_rom[1463]=64'hc06f00083126e979;
 threshold_rom[1464]=64'hc06f20083126e979;
 threshold_rom[1465]=64'hc06f40083126e979;
 threshold_rom[1466]=64'hc06f60083126e979;
 threshold_rom[1467]=64'hc06f80083126e979;
 threshold_rom[1468]=64'hc06fa0083126e979;
 threshold_rom[1469]=64'hc06fc0083126e979;
 threshold_rom[1470]=64'hc06fe0083126e979;
 threshold_rom[1471]=64'hc0700004189374bc;
 threshold_rom[1472]=64'hc0701004189374bc;
 threshold_rom[1473]=64'hc0702004189374bc;
 threshold_rom[1474]=64'hc0703004189374bc;
 threshold_rom[1475]=64'hc0704004189374bc;
 threshold_rom[1476]=64'hc0705004189374bc;
 threshold_rom[1477]=64'hc0706004189374bc;
 threshold_rom[1478]=64'hc0707004189374bc;
 threshold_rom[1479]=64'hc0708004189374bc;
 threshold_rom[1480]=64'hc0709004189374bc;
 threshold_rom[1481]=64'hc070a004189374bc;
 threshold_rom[1482]=64'hc070b004189374bc;
 threshold_rom[1483]=64'hc070c004189374bc;
 threshold_rom[1484]=64'hc070d004189374bc;
 threshold_rom[1485]=64'hc070e004189374bc;
 threshold_rom[1486]=64'hc070f004189374bc;
 threshold_rom[1487]=64'hc0710004189374bc;
 threshold_rom[1488]=64'hc0711004189374bc;
 threshold_rom[1489]=64'hc0712004189374bc;
 threshold_rom[1490]=64'hc0713004189374bc;
 threshold_rom[1491]=64'hc0714004189374bc;
 threshold_rom[1492]=64'hc0715004189374bc;
 threshold_rom[1493]=64'hc0716004189374bc;
 threshold_rom[1494]=64'hc0717004189374bc;
 threshold_rom[1495]=64'hc0718004189374bc;
 threshold_rom[1496]=64'hc0719004189374bc;
 threshold_rom[1497]=64'hc071a004189374bc;
 threshold_rom[1498]=64'hc071b004189374bc;
 threshold_rom[1499]=64'hc071c004189374bc;
 threshold_rom[1500]=64'hc071d004189374bc;
 threshold_rom[1501]=64'hc071e004189374bc;
 threshold_rom[1502]=64'hc071f004189374bc;
 threshold_rom[1503]=64'hc0720004189374bc;
 threshold_rom[1504]=64'hc0721004189374bc;
 threshold_rom[1505]=64'hc0722004189374bc;
 threshold_rom[1506]=64'hc0723004189374bc;
 threshold_rom[1507]=64'hc0724004189374bc;
 threshold_rom[1508]=64'hc0725004189374bc;
 threshold_rom[1509]=64'hc0726004189374bc;
 threshold_rom[1510]=64'hc0727004189374bc;
 threshold_rom[1511]=64'hc0728004189374bc;
 threshold_rom[1512]=64'hc0729004189374bc;
 threshold_rom[1513]=64'hc072a004189374bc;
 threshold_rom[1514]=64'hc072b004189374bc;
 threshold_rom[1515]=64'hc072c004189374bc;
 threshold_rom[1516]=64'hc072d004189374bc;
 threshold_rom[1517]=64'hc072e004189374bc;
 threshold_rom[1518]=64'hc072f004189374bc;
 threshold_rom[1519]=64'hc0730004189374bc;
 threshold_rom[1520]=64'hc0731004189374bc;
 threshold_rom[1521]=64'hc0732004189374bc;
 threshold_rom[1522]=64'hc0733004189374bc;
 threshold_rom[1523]=64'hc0734004189374bc;
 threshold_rom[1524]=64'hc0735004189374bc;
 threshold_rom[1525]=64'hc0736004189374bc;
 threshold_rom[1526]=64'hc0737004189374bc;
 threshold_rom[1527]=64'hc0738004189374bc;
 threshold_rom[1528]=64'hc0739004189374bc;
 threshold_rom[1529]=64'hc073a004189374bc;
 threshold_rom[1530]=64'hc073b004189374bc;
 threshold_rom[1531]=64'hc073c004189374bc;
 threshold_rom[1532]=64'hc073d004189374bc;
 threshold_rom[1533]=64'hc073e004189374bc;
 threshold_rom[1534]=64'hc073f004189374bc;
 threshold_rom[1535]=64'hc0740004189374bc;
 threshold_rom[1536]=64'hc0741004189374bc;
 threshold_rom[1537]=64'hc0742004189374bc;
 threshold_rom[1538]=64'hc0743004189374bc;
 threshold_rom[1539]=64'hc0744004189374bc;
 threshold_rom[1540]=64'hc0745004189374bc;
 threshold_rom[1541]=64'hc0746004189374bc;
 threshold_rom[1542]=64'hc0747004189374bc;
 threshold_rom[1543]=64'hc0748004189374bc;
 threshold_rom[1544]=64'hc0749004189374bc;
 threshold_rom[1545]=64'hc074a004189374bc;
 threshold_rom[1546]=64'hc074b004189374bc;
 threshold_rom[1547]=64'hc074c004189374bc;
 threshold_rom[1548]=64'hc074d004189374bc;
 threshold_rom[1549]=64'hc074e004189374bc;
 threshold_rom[1550]=64'hc074f004189374bc;
 threshold_rom[1551]=64'hc0750004189374bc;
 threshold_rom[1552]=64'hc0751004189374bc;
 threshold_rom[1553]=64'hc0752004189374bc;
 threshold_rom[1554]=64'hc0753004189374bc;
 threshold_rom[1555]=64'hc0754004189374bc;
 threshold_rom[1556]=64'hc0755004189374bc;
 threshold_rom[1557]=64'hc0756004189374bc;
 threshold_rom[1558]=64'hc0757004189374bc;
 threshold_rom[1559]=64'hc0758004189374bc;
 threshold_rom[1560]=64'hc0759004189374bc;
 threshold_rom[1561]=64'hc075a004189374bc;
 threshold_rom[1562]=64'hc075b004189374bc;
 threshold_rom[1563]=64'hc075c004189374bc;
 threshold_rom[1564]=64'hc075d004189374bc;
 threshold_rom[1565]=64'hc075e004189374bc;
 threshold_rom[1566]=64'hc075f004189374bc;
 threshold_rom[1567]=64'hc0760004189374bc;
 threshold_rom[1568]=64'hc0761004189374bc;
 threshold_rom[1569]=64'hc0762004189374bc;
 threshold_rom[1570]=64'hc0763004189374bc;
 threshold_rom[1571]=64'hc0764004189374bc;
 threshold_rom[1572]=64'hc0765004189374bc;
 threshold_rom[1573]=64'hc0766004189374bc;
 threshold_rom[1574]=64'hc0767004189374bc;
 threshold_rom[1575]=64'hc0768004189374bc;
 threshold_rom[1576]=64'hc0769004189374bc;
 threshold_rom[1577]=64'hc076a004189374bc;
 threshold_rom[1578]=64'hc076b004189374bc;
 threshold_rom[1579]=64'hc076c004189374bc;
 threshold_rom[1580]=64'hc076d004189374bc;
 threshold_rom[1581]=64'hc076e004189374bc;
 threshold_rom[1582]=64'hc076f004189374bc;
 threshold_rom[1583]=64'hc0770004189374bc;
 threshold_rom[1584]=64'hc0771004189374bc;
 threshold_rom[1585]=64'hc0772004189374bc;
 threshold_rom[1586]=64'hc0773004189374bc;
 threshold_rom[1587]=64'hc0774004189374bc;
 threshold_rom[1588]=64'hc0775004189374bc;
 threshold_rom[1589]=64'hc0776004189374bc;
 threshold_rom[1590]=64'hc0777004189374bc;
 threshold_rom[1591]=64'hc0778004189374bc;
 threshold_rom[1592]=64'hc0779004189374bc;
 threshold_rom[1593]=64'hc077a004189374bc;
 threshold_rom[1594]=64'hc077b004189374bc;
 threshold_rom[1595]=64'hc077c004189374bc;
 threshold_rom[1596]=64'hc077d004189374bc;
 threshold_rom[1597]=64'hc077e004189374bc;
 threshold_rom[1598]=64'hc077f004189374bc;
 threshold_rom[1599]=64'hc0780004189374bc;
 threshold_rom[1600]=64'hc0781004189374bc;
 threshold_rom[1601]=64'hc0782004189374bc;
 threshold_rom[1602]=64'hc0783004189374bc;
 threshold_rom[1603]=64'hc0784004189374bc;
 threshold_rom[1604]=64'hc0785004189374bc;
 threshold_rom[1605]=64'hc0786004189374bc;
 threshold_rom[1606]=64'hc0787004189374bc;
 threshold_rom[1607]=64'hc0788004189374bc;
 threshold_rom[1608]=64'hc0789004189374bc;
 threshold_rom[1609]=64'hc078a004189374bc;
 threshold_rom[1610]=64'hc078b004189374bc;
 threshold_rom[1611]=64'hc078c004189374bc;
 threshold_rom[1612]=64'hc078d004189374bc;
 threshold_rom[1613]=64'hc078e004189374bc;
 threshold_rom[1614]=64'hc078f004189374bc;
 threshold_rom[1615]=64'hc0790004189374bc;
 threshold_rom[1616]=64'hc0791004189374bc;
 threshold_rom[1617]=64'hc0792004189374bc;
 threshold_rom[1618]=64'hc0793004189374bc;
 threshold_rom[1619]=64'hc0794004189374bc;
 threshold_rom[1620]=64'hc0795004189374bc;
 threshold_rom[1621]=64'hc0796004189374bc;
 threshold_rom[1622]=64'hc0797004189374bc;
 threshold_rom[1623]=64'hc0798004189374bc;
 threshold_rom[1624]=64'hc0799004189374bc;
 threshold_rom[1625]=64'hc079a004189374bc;
 threshold_rom[1626]=64'hc079b004189374bc;
 threshold_rom[1627]=64'hc079c004189374bc;
 threshold_rom[1628]=64'hc079d004189374bc;
 threshold_rom[1629]=64'hc079e004189374bc;
 threshold_rom[1630]=64'hc079f004189374bc;
 threshold_rom[1631]=64'hc07a0004189374bc;
 threshold_rom[1632]=64'hc07a1004189374bc;
 threshold_rom[1633]=64'hc07a2004189374bc;
 threshold_rom[1634]=64'hc07a3004189374bc;
 threshold_rom[1635]=64'hc07a4004189374bc;
 threshold_rom[1636]=64'hc07a5004189374bc;
 threshold_rom[1637]=64'hc07a6004189374bc;
 threshold_rom[1638]=64'hc07a7004189374bc;
 threshold_rom[1639]=64'hc07a8004189374bc;
 threshold_rom[1640]=64'hc07a9004189374bc;
 threshold_rom[1641]=64'hc07aa004189374bc;
 threshold_rom[1642]=64'hc07ab004189374bc;
 threshold_rom[1643]=64'hc07ac004189374bc;
 threshold_rom[1644]=64'hc07ad004189374bc;
 threshold_rom[1645]=64'hc07ae004189374bc;
 threshold_rom[1646]=64'hc07af004189374bc;
 threshold_rom[1647]=64'hc07b0004189374bc;
 threshold_rom[1648]=64'hc07b1004189374bc;
 threshold_rom[1649]=64'hc07b2004189374bc;
 threshold_rom[1650]=64'hc07b3004189374bc;
 threshold_rom[1651]=64'hc07b4004189374bc;
 threshold_rom[1652]=64'hc07b5004189374bc;
 threshold_rom[1653]=64'hc07b6004189374bc;
 threshold_rom[1654]=64'hc07b7004189374bc;
 threshold_rom[1655]=64'hc07b8004189374bc;
 threshold_rom[1656]=64'hc07b9004189374bc;
 threshold_rom[1657]=64'hc07ba004189374bc;
 threshold_rom[1658]=64'hc07bb004189374bc;
 threshold_rom[1659]=64'hc07bc004189374bc;
 threshold_rom[1660]=64'hc07bd004189374bc;
 threshold_rom[1661]=64'hc07be004189374bc;
 threshold_rom[1662]=64'hc07bf004189374bc;
 threshold_rom[1663]=64'hc07c0004189374bc;

end
function[63:0]ordered;
 input[63:0]value;
 begin if(value[62:0]==0)ordered=64'h8000000000000000;
 else ordered=value[63]?~value:(value^64'h8000000000000000);end
endfunction
localparam[4:0]IDLE=0,X_CLASSIFY=1,X_LEFT_WAIT=2,X_LEFT_EVAL=3,X_RIGHT_SETUP=4,
 X_RIGHT_WAIT=5,X_RIGHT_EVAL=6,X_FINISH=7,Y_INIT=8,Y_TOP_SETUP=9,Y_TOP_WAIT=10,
 Y_TOP_EVAL=11,Y_BOTTOM_SETUP=12,Y_BOTTOM_WAIT=13,Y_BOTTOM_EVAL=14,FINISH=15;
reg[4:0]state;reg start_d;
reg[63:0]x_key,y_key,threshold;reg[10:0]rom_address;
reg[8:0]base_x,left_bound,right_bound,first_row,end_row;
reg signed[10:0]base_y,candidate_row;reg[2:0]candidate_count;reg lower_ok;
wire candidate_valid=candidate_row>=0&&candidate_row<448;
wire[8:0]row_address=candidate_valid?candidate_row[8:0]:9'd0;
wire[63:0]sample_key=(state==X_LEFT_EVAL||state==X_RIGHT_EVAL)?x_key:y_key;
wire sample_less=sample_key<threshold,sample_equal=sample_key==threshold;
wire raw_low=x_key<=ordered(64'h4078000000000000),raw_high=x_key>=64'h8000000000000000;
always @(posedge clk)threshold<=threshold_rom[rom_address];
always @(posedge clk or negedge reset_n)begin
 if(!reset_n)begin
  state<=IDLE;start_d<=0;busy<=0;valid<=0;point_bounds<=0;row_range<=0;
  x_key<=0;y_key<=0;rom_address<=0;base_x<=0;base_y<=0;left_bound<=0;right_bound<=0;
  first_row<=448;end_row<=0;candidate_row<=0;candidate_count<=0;lower_ok<=0;
 end else begin
  start_d<=start;valid<=0;
  if(start&&!start_d&&!busy)begin
   x_key<=ordered(x_ieee);y_key<=ordered(y_ieee);base_x<=floor_x[8:0];base_y<=floor_y[10:0];
   busy<=1;point_bounds<=0;row_range<=0;state<=X_CLASSIFY;
  end else case(state)
   X_CLASSIFY:begin
    if(x_key<=64'h8000000000000000)begin
     point_bounds<={raw_high,raw_low,(x_key>ordered(64'hbf50624dd2f1a9fc)?9'd1:9'd0),9'd0};state<=Y_INIT;
    end else if(x_key>=ordered(64'h40780004189374bc))begin point_bounds<={1'b1,1'b0,9'd384,9'd384};state<=Y_INIT;end
    else if(base_x==0)begin left_bound<=0;state<=X_RIGHT_SETUP;end
    else begin rom_address<={2'd0,base_x};state<=X_LEFT_WAIT;end
   end
   X_LEFT_WAIT:state<=X_LEFT_EVAL;
   X_LEFT_EVAL:begin left_bound<=base_x-(sample_less?9'd1:9'd0);state<=X_RIGHT_SETUP;end
   X_RIGHT_SETUP:begin
    if(base_x>=383)begin right_bound<=384;state<=X_FINISH;end
    else begin rom_address<=11'd385+{2'd0,base_x};state<=X_RIGHT_WAIT;end
   end
   X_RIGHT_WAIT:state<=X_RIGHT_EVAL;
   X_RIGHT_EVAL:begin right_bound<=base_x+9'd1+(sample_less?9'd0:9'd1);state<=X_FINISH;end
   X_FINISH:begin point_bounds<={raw_high,raw_low,right_bound,left_bound};state<=Y_INIT;end
   Y_INIT:begin
    first_row<=448;end_row<=0;candidate_row<=base_y-11'sd2;candidate_count<=0;
    if(y_key<ordered(64'hc000000000000000)||y_key>ordered(64'h407c200000000000))state<=FINISH;
    else state<=Y_TOP_SETUP;
   end
   Y_TOP_SETUP:begin rom_address<=11'd768+{2'd0,row_address};state<=Y_TOP_WAIT;end
   Y_TOP_WAIT:state<=Y_TOP_EVAL;
   Y_TOP_EVAL:begin lower_ok<=candidate_valid&&!sample_less;state<=Y_BOTTOM_SETUP;end
   Y_BOTTOM_SETUP:begin rom_address<=11'd1216+{2'd0,row_address};state<=Y_BOTTOM_WAIT;end
   Y_BOTTOM_WAIT:state<=Y_BOTTOM_EVAL;
   Y_BOTTOM_EVAL:begin
    if(lower_ok&&(sample_less||sample_equal))begin
     if(candidate_row[8:0]<first_row)first_row<=candidate_row[8:0];end_row<=candidate_row[8:0]+9'd1;
    end
    if(candidate_count==4)state<=FINISH;
    else begin candidate_count<=candidate_count+1'b1;candidate_row<=candidate_row+11'sd1;state<=Y_TOP_SETUP;end
   end
   FINISH:begin row_range<=first_row<end_row?{7'd0,end_row,7'd0,first_row}:32'd0;busy<=0;valid<=1;state<=IDLE;end
   default:begin end
  endcase
 end
end
endmodule

// Unsigned radix2 helper for a proposed vertex preparer. Not connected to the
// currently programmed FPGA. Terminals are one-cycle valid pulses; flags are
// meaningful with valid. A quotient wider than80 bits is rejected before work.
`timescale 1ns/1ps
module vertex_div128_80(
 input wire clk,reset_n,start,
 input wire [127:0] numerator,input wire [79:0] denominator,
 output reg busy,valid,overflow,divide_by_zero,output reg [79:0] quotient
);
reg start_d;
reg [79:0] divisor,remainder;
reg [6:0] iteration;
wire [80:0] shifted={remainder,quotient[79]};
wire subtract=shifted>={1'b0,divisor};
wire [80:0] reduced=shifted-{1'b0,divisor};
always @(posedge clk or negedge reset_n)begin
 if(!reset_n)begin
  busy<=0;valid<=0;overflow<=0;divide_by_zero<=0;quotient<=0;
  start_d<=0;divisor<=0;remainder<=0;iteration<=0;
 end else begin
  start_d<=start;valid<=0;
  if(start&&!start_d&&!busy)begin
   quotient<=0;overflow<=0;divide_by_zero<=0;
   if(denominator==0)begin divide_by_zero<=1;valid<=1;end
   else if({32'd0,numerator[127:80]}>=denominator)begin overflow<=1;valid<=1;end
   else begin
    divisor<=denominator;remainder<={32'd0,numerator[127:80]};quotient<=numerator[79:0];iteration<=0;busy<=1;
   end
  end else if(busy)begin
   remainder<=subtract?reduced[79:0]:shifted[79:0];
   quotient<={quotient[78:0],subtract};
   if(iteration==79)begin busy<=0;valid<=1;end else iteration<=iteration+1'b1;
  end
 end
end
endmodule


// Exact signed80 product with one16x16 DSP. Diagonal words shift into the result;
// no variable-position 160-bit writes. Two's complement uses a16-bit carry path.
`timescale 1ns/1ps
module vertex_mul80(
 input wire clk,reset_n,valid_in,input wire signed[79:0]a,b,
 output reg valid_out,output reg signed[159:0]product
);
localparam[2:0]IDLE=0,LAUNCH=1,ACCUMULATE=2,FLUSH=3,SIGN=4;
reg[2:0]state;reg input_d,negative,carry;
reg[79:0]a_mag,b_mag;reg[159:0]magnitude;
reg[3:0]column,sign_at;reg[2:0]index_a;
wire[2:0]index_b=column-index_a;
wire[15:0]part_a=a_mag[{index_a,4'b0000}+:16],part_b=b_mag[{index_b,4'b0000}+:16];
reg[31:0]partial;reg[47:0]accumulator;reg[15:0]top_word;
wire[47:0]sum=accumulator+{16'd0,partial};
wire[2:0]last_a=column<4?column[2:0]:3'd4;
wire[3:0]next_column=column+4'd1;
wire[16:0]signed_word={1'b0,(negative?~magnitude[15:0]:magnitude[15:0])}+{16'd0,carry};
always @(posedge clk)if(state==LAUNCH)partial<=part_a*part_b;
always @(posedge clk or negedge reset_n)begin
 if(!reset_n)begin
  state<=IDLE;input_d<=0;negative<=0;carry<=0;a_mag<=0;b_mag<=0;magnitude<=0;
  column<=0;index_a<=0;accumulator<=0;top_word<=0;sign_at<=0;valid_out<=0;product<=0;
 end else begin
  input_d<=valid_in;valid_out<=0;
  case(state)
   IDLE:if(valid_in&&!input_d)begin
    a_mag<=a[79]?-$unsigned(a):$unsigned(a);b_mag<=b[79]?-$unsigned(b):$unsigned(b);
    negative<=a[79]^b[79];magnitude<=0;column<=0;index_a<=0;accumulator<=0;state<=LAUNCH;
   end
   LAUNCH:state<=ACCUMULATE;
   ACCUMULATE:begin
    if(index_a==last_a)begin
     magnitude<={sum[15:0],magnitude[159:16]};accumulator<={16'd0,sum[47:16]};
     if(column==8)begin top_word<=sum[31:16];state<=FLUSH;end
     else begin column<=next_column;index_a<=next_column>4?next_column-4:0;state<=LAUNCH;end
    end else begin accumulator<=sum;index_a<=index_a+1'b1;state<=LAUNCH;end
   end
   FLUSH:begin magnitude<={top_word,magnitude[159:16]};carry<=negative;sign_at<=0;state<=SIGN;end
   SIGN:begin
    product<={signed_word[15:0],product[159:16]};magnitude<={16'd0,magnitude[159:16]};carry<=signed_word[16];
    if(sign_at==9)begin valid_out<=1;state<=IDLE;end else sign_at<=sign_at+1'b1;
   end
   default:state<=IDLE;
  endcase
 end
end
endmodule

// Candidate command13 metadata producer. It never changes original vertices.
// All sixteen source words and all eight finite/range checks precede output.
// Output flags32/64/128 are INTERNAL only; old command12 must reject them.
`timescale 1ns/1ps
module vertex_geometry_prepare(
 input wire clk,reset_n,load_clear,load_valid,
 input wire [3:0] load_index,input wire [31:0] load_data,
 input wire start,output wire busy,output reg done,error,
 output wire word_valid,input wire word_ready,
 output wire [4:0] word_index,output reg [31:0] word_data
);
localparam [5:0] IDLE=0,DECODE=1,POINT_START=2,POINT_WAIT=3,
 POINT_EMIT=4,EDGE_SETUP=5,RANGE_CALC=6,RANGE_APPLY=7,EDGE_CHOOSE=8,
 DIV_START=9,DIV_WAIT=10,MUL_START=11,MUL_WAIT=12,INITIAL_CHECK=13,
 EDGE_EMIT=14,FINISH=15,REJECT=16,POINT_X=17,POINT_Y=18,
 EDGE_AX=19,EDGE_AY=20,EDGE_BX=21,EDGE_BY=22,DECODE_WAIT=23,
 FETCH_SETUP=24,FETCH_WAIT=25,FETCH_CAPTURE=26,STORE_0=27,STORE_1=28,STORE_2=29,DECODE_FETCH=30,MATH_DX=31,MATH_DY=32,MATH_LO=33,MATH_HI=34,MATH_N=35;
localparam signed [79:0] ONE_OFFSET=80'sd281756451687366,
 NEG_OFFSET=-80'sd281474976710,
 LIMIT_Q48=80'sd28147497671065600000000;
reg [5:0] state;
reg start_d;
reg [31:0] coordinate_memory[0:63];reg [15:0] loaded;
reg [31:0] memory_data;reg [5:0] read_address;
reg [63:0] read_bits;reg signed [79:0] read_q;
reg [2:0] fetch_word;reg fetch_q;reg [5:0] fetch_return;
reg [19:0] points[0:3];
reg [2:0] decode_at,emit_at;
wire [5:0] store_base=6'd16+{2'd0,decode_at,1'b0}+{3'd0,decode_at};
wire memory_write=(!busy&&load_valid)||state==STORE_0||state==STORE_1||state==STORE_2;
wire [5:0] memory_write_address=!busy?{2'd0,load_index}:
 state==STORE_0?store_base:state==STORE_1?store_base+6'd1:store_base+6'd2;
wire [31:0] memory_write_data;
reg [1:0] vertex_at,edge_at;
wire [1:0] next_edge=edge_at+2'd1;
reg [2:0] read_coordinate;
wire signed [79:0] decoded;wire decode_bad,decode_valid,decode_busy;
vertex_q48_decode u_decode(.clk(clk),.reset_n(reset_n),.start(state==DECODE),
 .ieee(read_bits),.fixed_q48(decoded),.invalid(decode_bad),.valid(decode_valid),.busy(decode_busy));
assign memory_write_data=!busy?load_data:state==STORE_0?decoded[31:0]:
 state==STORE_1?decoded[63:32]:{16'd0,decoded[79:64]};
function [63:0] ordered;
 input [63:0] value;
 begin
  if(value[62:0]==0)ordered=64'h8000000000000000;
  else ordered=value[63]?~value:(value^64'h8000000000000000);
 end
endfunction
reg [63:0] point_x,point_y;
reg signed [31:0] floor_x,floor_y;
wire point_valid,point_busy;wire [19:0] point_bounds;wire [31:0] point_range;
vertex_point_range u_point(.clk(clk),.reset_n(reset_n),.start(state==POINT_START),
 .x_ieee(point_x),.y_ieee(point_y),.floor_x(floor_x),.floor_y(floor_y),
 .busy(point_busy),.valid(point_valid),.point_bounds(point_bounds),.row_range(point_range));
reg [31:0] vertex_range_hold;
reg [19:0] vertex_bounds_hold;
reg [63:0] ax_key,bx_key,ay_key,by_key;
wire same_y=ay_key==by_key,same_x=ax_key==bx_key;
wire far_left=ax_key<ordered(64'hbff0000000000000)&&bx_key<ordered(64'hbff0000000000000);
wire far_right=ax_key>ordered(64'h4078100000000000)&&bx_key>ordered(64'h4078100000000000);
reg signed [79:0] ax,ay,bx,by,dx,dy,offset,lo,hi,slope,n_value;
reg [63:0] initial_q,step_q;
reg [31:0] edge_range_hold;
reg [7:0] edge_flags;
reg constant_edge,zero_edge,x_ascending,y_ascending,slope_negative;
reg [19:0] constant_point;
wire signed [10:0] limited_lo=$signed(lo[79:48])< -4?-11'sd4:$signed(lo[79:48])>452?11'sd452:lo[58:48];
wire signed [10:0] limited_hi=$signed(hi[79:48])< -4?-11'sd4:$signed(hi[79:48])>452?11'sd452:hi[58:48];
wire signed [10:0] raw_first=limited_lo+((|lo[47:0])?11'sd1:11'sd0);
wire signed [10:0] raw_end=limited_hi+11'sd1;
wire near_lo=lo[47:0]<=48'd281474976||lo[47:0]>=48'd281474695235680;
wire near_hi=hi[47:0]<=48'd281474976||hi[47:0]>=48'd281474695235680;
wire expand_lo=raw_first>=0&&raw_first<=449&&near_lo;
wire expand_hi=raw_end>=-1&&raw_end<=449&&near_hi;
wire signed [10:0] expanded_first=raw_first-(expand_lo?11'sd1:11'sd0),
 expanded_end=raw_end+(expand_hi?11'sd1:11'sd0);
wire [8:0] clipped_first=expanded_first<0?9'd0:expanded_first>448?9'd448:expanded_first[8:0],
 clipped_end=expanded_end<0?9'd0:expanded_end>448?9'd448:expanded_end[8:0];
wire [79:0] abs_dx=dx,abs_dy=dy;
reg [79:0] math_lhs,math_rhs;
wire [79:0] math_result=math_lhs-math_rhs;
always @* begin
 math_lhs=n_value;math_rhs=ay;
 case(state)
  MATH_DX:begin math_lhs=x_ascending?bx:ax;math_rhs=x_ascending?ax:bx;end
  MATH_DY:begin math_lhs=y_ascending?by:ay;math_rhs=y_ascending?ay:by;end
  MATH_LO:begin math_lhs=y_ascending?ay:by;math_rhs=offset;end
  MATH_HI:begin math_lhs=y_ascending?by:ay;math_rhs=offset;end
  default:begin end
 endcase
end
wire div_valid,div_busy,div_overflow,div_zero;wire [79:0] quotient;
vertex_div128_80 u_div(.clk(clk),.reset_n(reset_n),.start(state==DIV_START),
 .numerator({abs_dx,48'd0}),.denominator(abs_dy),.busy(div_busy),.valid(div_valid),
 .overflow(div_overflow),.divide_by_zero(div_zero),.quotient(quotient));
wire mul_valid;wire signed [159:0] product;
vertex_mul80 u_mul(.clk(clk),.reset_n(reset_n),.valid_in(state==MUL_START),
 .a(n_value),.b(slope),.valid_out(mul_valid),.product(product));
wire product_overflow=product[159:127]!={33{product[127]}}||
 (product[159]&&product[127]&&product[126:0]==0);
reg signed [80:0] initial_wide;
wire initial_bad=initial_wide>$signed({1'b0,LIMIT_Q48})||initial_wide<-$signed({1'b0,LIMIT_Q48});
assign busy=state!=IDLE;
assign word_valid=state==POINT_EMIT||state==EDGE_EMIT;
assign word_index=state==POINT_EMIT?5'd24+{2'd0,vertex_at,1'b0}+{2'd0,emit_at}:
 ({3'd0,edge_at}<<2)+({3'd0,edge_at}<<1)+{2'd0,emit_at};
always @* begin
 word_data=0;
 if(state==POINT_EMIT)word_data=emit_at==0?{12'd0,vertex_bounds_hold}:vertex_range_hold;
 else case(emit_at)
  0:word_data=initial_q[31:0];1:word_data=initial_q[63:32];
  2:word_data=step_q[31:0];3:word_data=step_q[63:32];
  4:word_data=edge_range_hold;5:word_data={24'd0,edge_flags};
  default:word_data=0;
 endcase
end
always @(posedge clk)begin
 memory_data<=coordinate_memory[read_address];
 if(memory_write)coordinate_memory[memory_write_address]<=memory_write_data;
 if(state==POINT_WAIT&&point_valid)points[vertex_at]<=point_bounds;
end
always @(posedge clk or negedge reset_n)begin
 if(!reset_n)begin
  state<=IDLE;loaded<=0;start_d<=0;done<=0;error<=0;decode_at<=0;emit_at<=0;vertex_at<=0;edge_at<=0;
  vertex_range_hold<=0;vertex_bounds_hold<=0;point_x<=0;point_y<=0;floor_x<=0;floor_y<=0;
  ax_key<=0;ay_key<=0;bx_key<=0;by_key<=0;read_address<=0;read_coordinate<=0;read_bits<=0;read_q<=0;fetch_word<=0;fetch_q<=0;fetch_return<=0;
  ax<=0;ay<=0;bx<=0;by<=0;dx<=0;dy<=0;offset<=0;lo<=0;hi<=0;slope<=0;n_value<=0;
  initial_q<=0;step_q<=0;edge_range_hold<=0;edge_flags<=0;constant_edge<=0;constant_point<=0;zero_edge<=0;x_ascending<=0;y_ascending<=0;slope_negative<=0;initial_wide<=0;
 end else begin
  start_d<=start;done<=0;
  if(!busy)begin
   if(load_clear)loaded<=0;
   else if(load_valid)loaded[load_index]<=1;
   if(start&&!start_d)begin
    error<=0;decode_at<=0;vertex_at<=0;edge_at<=0;
    if(loaded!=16'hffff)state<=REJECT;else state<=DECODE_FETCH;
   end
  end
  case(state)
   DECODE_FETCH:begin read_coordinate<=decode_at;fetch_q<=0;fetch_return<=DECODE;state<=FETCH_SETUP;end
   DECODE:state<=DECODE_WAIT;
   DECODE_WAIT:if(decode_valid)begin if(decode_bad)state<=REJECT;else state<=STORE_0;end
   STORE_0:state<=STORE_1;
   STORE_1:state<=STORE_2;
   STORE_2:begin
    if(decode_at==7)state<=POINT_X;
    else begin decode_at<=decode_at+1'b1;state<=DECODE_FETCH;end
   end
   POINT_X,POINT_Y,EDGE_AX,EDGE_AY,EDGE_BX,EDGE_BY:begin
    fetch_q<=1;fetch_return<=state;state<=FETCH_SETUP;
    case(state)
     POINT_X:read_coordinate<={vertex_at,1'b0};POINT_Y:read_coordinate<={vertex_at,1'b1};
     EDGE_AX:read_coordinate<={edge_at,1'b0};EDGE_AY:read_coordinate<={edge_at,1'b1};
     EDGE_BX:read_coordinate<={next_edge,1'b0};EDGE_BY:read_coordinate<={next_edge,1'b1};
     default:begin end
    endcase
   end
   FETCH_SETUP:begin read_address<={2'd0,read_coordinate,1'b0};fetch_word<=0;state<=FETCH_WAIT;end
   FETCH_WAIT:state<=FETCH_CAPTURE;
   FETCH_CAPTURE:begin
    fetch_word<=fetch_word+1'b1;state<=FETCH_WAIT;read_address<=read_address+1'b1;
    case(fetch_word)
     0:read_bits[31:0]<=memory_data;
     1:begin
      read_bits[63:32]<=memory_data;
      if(!fetch_q)state<=fetch_return;
      else read_address<=6'd16+{2'd0,read_coordinate,1'b0}+{3'd0,read_coordinate};
     end
     2:read_q[31:0]<=memory_data;
     3:read_q[63:32]<=memory_data;
     4:begin
      read_q[79:64]<=memory_data[15:0];
      case(fetch_return)
       POINT_X:begin point_x<=read_bits;floor_x<={memory_data[15:0],read_q[63:48]};state<=POINT_Y;end
       POINT_Y:begin point_y<=read_bits;floor_y<={memory_data[15:0],read_q[63:48]};state<=POINT_START;end
       EDGE_AX:begin ax<={memory_data[15:0],read_q[63:0]};ax_key<=ordered(read_bits);state<=EDGE_AY;end
       EDGE_AY:begin ay<={memory_data[15:0],read_q[63:0]};ay_key<=ordered(read_bits);state<=EDGE_BX;end
       EDGE_BX:begin bx<={memory_data[15:0],read_q[63:0]};bx_key<=ordered(read_bits);state<=EDGE_BY;end
       EDGE_BY:begin by<={memory_data[15:0],read_q[63:0]};by_key<=ordered(read_bits);state<=EDGE_SETUP;end
       default:state<=REJECT;
      endcase
     end
     default:state<=REJECT;
    endcase
   end
   POINT_START:state<=POINT_WAIT;
   POINT_WAIT:if(point_valid)begin
    vertex_range_hold<=point_range;vertex_bounds_hold<=point_range!=0?point_bounds:20'd0;
    emit_at<=0;state<=POINT_EMIT;
   end
   POINT_EMIT:if(word_ready)begin
    if(emit_at==1)begin
     if(vertex_at==3)state<=EDGE_AX;
     else begin vertex_at<=vertex_at+1'b1;state<=POINT_X;end
    end else emit_at<=emit_at+1'b1;
   end
   EDGE_SETUP:begin
    initial_q<=0;step_q<=0;edge_range_hold<=0;edge_flags<=0;emit_at<=0;
    // For both directed sides the C offset expression reduces to this X test.
    offset<=bx_key>=ax_key?ONE_OFFSET:NEG_OFFSET;
    constant_edge<=same_x||far_left||far_right;
    constant_point<=same_x?points[edge_at]:far_left?20'h40000:20'hb0180;
    zero_edge<=same_y;
    edge_flags<=same_y?8'd0:by_key<ay_key?8'd2:8'd4;
    x_ascending<=bx_key>=ax_key;y_ascending<=by_key>ay_key;
    slope_negative<=(bx_key<ax_key)^(by_key<ay_key);state<=MATH_DX;
   end
   MATH_DX:begin dx<=math_result;state<=MATH_DY;end
   MATH_DY:begin dy<=math_result;state<=MATH_LO;end
   MATH_LO:begin lo<=math_result;state<=MATH_HI;end
   MATH_HI:begin hi<=math_result;state<=RANGE_APPLY;end
   MATH_N:begin n_value<=math_result;state<=MUL_START;end
   RANGE_APPLY:begin
    if(zero_edge||clipped_first>=clipped_end)begin edge_flags<=0;state<=EDGE_EMIT;end
    else begin
     edge_range_hold<={7'd0,clipped_end,7'd0,clipped_first};
     edge_flags<=edge_flags|(expand_lo?8'd32:8'd0)|(expand_hi?8'd64:8'd0);
     state<=EDGE_CHOOSE;
    end
   end
   EDGE_CHOOSE:begin
    if(constant_edge)begin initial_q<={44'd0,constant_point};edge_flags<=edge_flags|8'd16;state<=EDGE_EMIT;end
    else if(abs_dy<80'd17592186044416)begin edge_flags<=edge_flags|8'd128;state<=EDGE_EMIT;end
    else state<=DIV_START;
   end
   DIV_START:state<=DIV_WAIT;
   DIV_WAIT:if(div_valid)begin
    if(div_overflow||div_zero||quotient>$unsigned(LIMIT_Q48))begin edge_flags<=edge_flags|8'd128;state<=EDGE_EMIT;end
    else begin
     slope<=slope_negative?-$signed(quotient):$signed(quotient);
     n_value<=$signed({23'd0,edge_range_hold[8:0],48'd0})+offset;
     state<=MATH_N;
    end
   end
   MUL_START:state<=MUL_WAIT;
   MUL_WAIT:if(mul_valid)begin
    if(product_overflow)begin edge_flags<=edge_flags|8'd128;state<=EDGE_EMIT;end
    else begin initial_wide<=$signed(product[128:48])+$signed({ax[79],ax});state<=INITIAL_CHECK;end
   end
   INITIAL_CHECK:begin
    if(initial_bad)edge_flags<=edge_flags|8'd128;
    else begin initial_q<=initial_wide[79:16];step_q<=slope[79:16];end
    state<=EDGE_EMIT;
   end
   EDGE_EMIT:if(word_ready)begin
    if(emit_at==5)begin
     if(edge_at==3)state<=FINISH;
     else begin edge_at<=edge_at+1'b1;state<=EDGE_AX;end
    end else emit_at<=emit_at+1'b1;
   end
   FINISH:begin done<=1;error<=0;state<=IDLE;end
   REJECT:begin done<=1;error<=1;state<=IDLE;end
   default:begin end
  endcase
 end
end
endmodule

// Four edge/vertex samples form a convex row. Three registered arithmetic stages
// separate signed64x10 multiply, wide add and clipping/uncertainty classification.
`timescale 1ps/1ps
module laser_mask_bounds_pipe(
 input wire clk,reset_n,valid,input wire [8:0] row,
 input wire [63:0] q_base,q_step,input wire [31:0] edge_range,
 input wire [7:0] edge_side,input wire [19:0] vertex_bounds,input wire [31:0] vertex_range,
 input wire check_last,
 output reg out_valid,output reg [8:0] out_left,out_right,
 output reg [1:0] out_seen,out_raw,output reg out_uncertain,out_error,out_check_last
);
reg valid1,valid2;
reg signed [73:0] product1,sum2;
reg signed [63:0] base1;
reg active1,active2,vertex_active1,vertex_active2,last1,last2;
reg [7:0] side1,side2;
reg force1,force2;
reg [19:0] constant1,constant2,vertex1,vertex2;
wire signed [9:0] delta=$signed({1'b0,row})-$signed({1'b0,edge_range[8:0]});
wire active=edge_side!=0&&{7'd0,row}>=edge_range[15:0]&&{7'd0,row}<edge_range[31:16];
wire force_uncertain=active&&(edge_side[7]||
 (edge_side[5]&&{7'd0,row}<edge_range[15:0]+16'd2)||
 (edge_side[6]&&{7'd0,row}+16'd2>=edge_range[31:16]));
wire vertex_active={7'd0,row}>=vertex_range[15:0]&&{7'd0,row}<vertex_range[31:16];
wire overflow=sum2[73:63]!={11{sum2[63]}};
wire [31:0] fraction=sum2[31:0];
wire signed [31:0] whole=$signed(sum2[63:32]);
wire left_side=side2[2:1]==1;
wire [31:0] boundary=left_side?32'd4294967:32'd4290672329;
wire fraction_ambiguous=(fraction-boundary+32'd429497)<=32'd858994;
wire clip_ambiguous=left_side?
 ((whole==384&&fraction<=32'd429497)||(whole==383&&fraction>=32'hfff97246)):
 ((whole==0&&fraction<=32'd429497)||(whole== -1&&fraction>=32'hfff97246));
wire signed [32:0] lower_pixel=$signed({whole[31],whole})-($unsigned(fraction)<32'd4294967 ? 33'sd1:33'sd0);
wire signed [32:0] upper_pixel=$signed({whole[31],whole})+33'sd1+(fraction>32'd4290672329 ? 33'sd1:33'sd0);
wire [8:0] clipped_left=lower_pixel<0?9'd0:lower_pixel>384?9'd384:lower_pixel[8:0];
wire [8:0] clipped_right=upper_pixel<0?9'd0:upper_pixel>384?9'd384:upper_pixel[8:0];
wire raw_low=whole<384||(whole==384&&fraction==0);
wire raw_high=whole>=0;
wire [8:0] edge_left=side2[4]?constant2[8:0]:clipped_left;
wire [8:0] edge_right=side2[4]?constant2[17:9]:clipped_right;
wire edge_low=side2[4]?constant2[18]:raw_low;
wire edge_high=side2[4]?constant2[19]:raw_high;
reg [8:0] combined_left,combined_right;
reg [1:0] combined_seen,combined_raw;
always @* begin
 combined_left=384;combined_right=0;combined_seen=0;combined_raw=0;
 if(vertex_active2)begin
  combined_left=vertex2[8:0];combined_right=vertex2[17:9];combined_seen=3;combined_raw=vertex2[19:18];
 end
 if(active2)begin
  if(left_side)begin
   if(edge_left<combined_left)combined_left=edge_left;
   combined_seen=combined_seen|2'b01;combined_raw=combined_raw|{1'b0,edge_low};
  end else begin
   if(edge_right>combined_right)combined_right=edge_right;
   combined_seen=combined_seen|2'b10;combined_raw=combined_raw|{edge_high,1'b0};
  end
 end
end
always @(posedge clk or negedge reset_n)begin
 if(!reset_n)begin
  valid1<=0;valid2<=0;out_valid<=0;product1<=0;base1<=0;sum2<=0;
  active1<=0;active2<=0;vertex_active1<=0;vertex_active2<=0;last1<=0;last2<=0;
  side1<=0;side2<=0;force1<=0;force2<=0;constant1<=0;constant2<=0;vertex1<=0;vertex2<=0;
  out_left<=384;out_right<=0;out_seen<=0;out_raw<=0;out_uncertain<=0;out_error<=0;out_check_last<=0;
 end else begin
  valid1<=valid;valid2<=valid1;out_valid<=valid2;
  if(valid)begin
   product1<=$signed(q_step)*delta;base1<=$signed(q_base);
   active1<=active;force1<=force_uncertain;vertex_active1<=vertex_active;side1<=edge_side;constant1<=q_base[19:0];vertex1<=vertex_bounds;last1<=check_last;
  end
  if(valid1)begin
   sum2<=product1+$signed({{10{base1[63]}},base1});
   active2<=active1;force2<=force1;vertex_active2<=vertex_active1;side2<=side1;constant2<=constant1;vertex2<=vertex1;last2<=last1;
  end
  if(valid2)begin
   out_left<=combined_left;out_right<=combined_right;out_seen<=combined_seen;out_raw<=combined_raw;
   out_uncertain<=active2&&(force2||(!side2[4]&&(fraction_ambiguous||clip_ambiguous)));
   out_error<=active2&&!side2[4]&&overflow;out_check_last<=last2;
  end
 end
end
endmodule

// Private color-group masks. Metadata is the vertex-aware224B CPU capture ABI.
// Sixteen geometries per tile retain efficient source reads; a full-row tag can
// skip later homogeneous tiles. Q is evaluated independently for each row.
`include "include/bitblt_regs.vh"
`timescale 1ps/1ps
module bitblt_laser_mask_prepare_core #(parameter ENABLE_VERTEX=0)(
 input wire user_clk,dma_rst_n,ddr_ready,start,status_clr,
 input wire raw_mode,
 input wire [31:0] src_addr,dst_addr,input wire [15:0] count,
 output wire busy,done,error,output reg [7:0] error_code,
 output wire req_valid,input wire req_ready,output wire req_write,
 output wire [31:0] req_addr,output wire [4:0] req_beats,
 output wire wr_valid,input wire wr_ready,output wire [31:0] wr_data,
 output wire [3:0] wr_strb,output wire wr_last,
 input wire rd_valid,output wire rd_ready,input wire [31:0] rd_data,
 input wire rd_last,input wire [1:0] rd_resp,
 input wire rsp_valid,output wire rsp_ready,input wire rsp_error,input wire [7:0] rsp_code
);
localparam [31:0] MASK_BASE=32'h02800000,AUX_BASE=32'h02a00000;
localparam [4:0] IDLE=0,LOAD_REQ=1,LOAD_READ=2,LOAD_RSP=3,VALIDATE=4,
 CHECK_FETCH=5,CHECK_DRAIN=6,ROW_START=7,ROW_SETUP=8,GROUP_START=9,
 MASK_READ_REQ=10,MASK_READ_DATA=11,MASK_READ_RSP=12,BEAM_INIT=13,
 BEAM_FETCH=14,PACK=15,BEAM_END=16,MASK_WRITE_REQ=17,MASK_WRITE_DATA=18,
 MASK_WRITE_RSP=19,NEXT_ROW=20,AUX_REQ=21,AUX_DATA=22,AUX_RSP=23,
 COUNT_REQ=24,COUNT_DATA=25,COUNT_RSP=26,INPUT_LENGTH=27,INPUT_RANGE=28,VERTEX_START=29,VERTEX_WAIT=30;
reg [4:0] state,after_write,after_aux;
reg vertex_mode;
reg start_d,done_r,error_r,read_bad,geometry_bad,homogeneous,tile_empty;
reg previous_valid;reg [5:0] previous_group;
reg [31:0] geometry_base,pair_low,q_low_hold,q_high_hold,step_low_hold,step_high_hold,range_hold,vertex_hold;
reg [15:0] total_count;
reg [10:0] tile_start;
reg [4:0] tile_size;
reg [3:0] load_beam,beam;
reg [2:0] load_chunk;
reg [3:0] load_beat,fetch_count;
reg [5:0] check_address;
reg [4:0] write_beat,aux_fill,aux_beats,mask_beats;
reg [3:0] mask_pos,mask_read_beat;
reg [8:0] row;
// Conservative union of every validated edge and vertex range. Geometry and
// Q-overflow checks still finish before this empty-row shortcut can run.
reg [8:0] beam_first[0:15],beam_end[0:15],tile_first,tile_end;
reg [19:0] exception_count,aux_written;
reg [31:0] exception_words[0:15],row_mask[0:11];
reg [63:0] q_base_table[0:63],step_table[0:63];
reg [31:0] range_table[0:63],vertex_range_table[0:63];
reg [19:0] vertex_bounds_table[0:63];
reg [7:0] side_table[0:63];
reg [6:0] group_table[0:15],full_rows[0:447],full_read;
reg [5:0] active_group;
reg active_full,mask_dirty;
reg [8:0] left_bound,right_bound;
reg [1:0] seen,raw;
reg uncertain;
wire [5:0] word_at={load_chunk,3'b000}+{2'd0,load_beat};
wire [1:0] load_edge=word_at<6?2'd0:word_at<12?2'd1:word_at<18?2'd2:2'd3;
wire [2:0] edge_word=word_at<6?word_at[2:0]:word_at<12?word_at-6:word_at<18?word_at-12:word_at-18;
wire load_range=(word_at<24&&edge_word==4)||(word_at>=24&&word_at<32&&word_at[0]);
wire [5:0] load_edge_address={load_beam,load_edge};
wire [5:0] load_vertex_address={load_beam,word_at[2:1]};
wire vertex_word_valid,vertex_done,vertex_error,vertex_busy;
wire [4:0] vertex_word_index;wire [31:0] vertex_word_data;
wire vertex_loading=vertex_mode&&state==LOAD_READ&&rd_valid&&rd_ready&&word_at>=40&&word_at<56;
wire [3:0] vertex_load_index=word_at[3:0]-4'd8;
generate if(ENABLE_VERTEX)begin:vertex_enabled
 vertex_geometry_prepare u_vertex(.clk(user_clk),.reset_n(dma_rst_n),
  .load_clear(vertex_mode&&state==LOAD_REQ&&req_ready&&load_chunk==4),
  .load_valid(vertex_loading),.load_index(vertex_load_index),.load_data(rd_data),
  .start(state==VERTEX_START&&!geometry_bad),.busy(vertex_busy),.done(vertex_done),.error(vertex_error),
  .word_valid(vertex_word_valid),.word_ready(state==VERTEX_WAIT),
  .word_index(vertex_word_index),.word_data(vertex_word_data));
end else begin:vertex_disabled
 assign vertex_word_valid=0;assign vertex_done=0;assign vertex_error=0;assign vertex_busy=0;
 assign vertex_word_index=0;assign vertex_word_data=0;
end endgenerate
wire converted_write=vertex_mode&&state==VERTEX_WAIT&&vertex_word_valid;
wire metadata_write=converted_write||(!vertex_mode&&state==LOAD_READ&&rd_valid&&rd_ready&&word_at<32);
wire [5:0] write_word=converted_write?{1'b0,vertex_word_index}:word_at;
wire [31:0] write_value=converted_write?vertex_word_data:rd_data;
wire [1:0] write_edge=write_word<6?2'd0:write_word<12?2'd1:write_word<18?2'd2:2'd3;
wire [2:0] write_edge_word=write_word<6?write_word[2:0]:write_word<12?write_word-6:write_word<18?write_word-12:write_word-18;
wire write_range=(write_word<24&&write_edge_word==4)||(write_word>=24&&write_word<32&&write_word[0]);
wire [5:0] write_edge_address={load_beam,write_edge},write_vertex_address={load_beam,write_word[2:1]};

wire [9:0] global_load=tile_start[9:0]+{6'd0,load_beam};
wire [9:0] global_beam=tile_start[9:0]+{6'd0,beam};
// Capture the command before length/add/range validation. The previous path
// crossed the APB command mux, a multiplier, a 33-bit sum and range comparators.
// count is already checked in1..1024; its source span is count*224-64.
wire [18:0] geometry_bytes=({8'd0,total_count[10:0]}<<8)-
 ({8'd0,total_count[10:0]}<<5)-(vertex_mode?19'd0:19'd64);
reg [32:0] source_end;
reg ready_at_start;
wire source_ok=(geometry_base>=32'h00001000&&source_end<=33'h00400000)||
 (geometry_base>=32'h04000000&&source_end<=33'h08000000);
wire [31:0] group_offset=({26'd0,active_group}<<14)+({26'd0,active_group}<<12)+({26'd0,active_group}<<10);
wire [31:0] mask_address=MASK_BASE+group_offset+({23'd0,row}<<5)+({23'd0,row}<<4)+{26'd0,mask_pos,2'd0};
wire [10:0] mask_page_words=(13'd4096-{1'b0,mask_address[11:0]})>>2;
wire [4:0] mask_remaining=5'd12-{1'b0,mask_pos};
wire [4:0] next_mask_beats=mask_remaining<mask_page_words?mask_remaining:mask_page_words[4:0];
wire row_all_full=&{row_mask[0],row_mask[1],row_mask[2],row_mask[3],row_mask[4],row_mask[5],row_mask[6],row_mask[7],row_mask[8],row_mask[9],row_mask[10],row_mask[11]};
wire full_hit=full_read[6]&&full_read[5:0]==group_table[0][5:0]&&!group_table[0][6];
wire [8:0] right_last=right_bound-9'd1;
wire [3:0] left_word=left_bound[8:5],right_word=right_last[8:5];
wire [31:0] low_mask=32'hffffffff<<left_bound[4:0];
wire [31:0] high_mask=32'hffffffff>>(5'd31-right_last[4:0]);
wire span_valid=!uncertain&&seen==3&&raw==3&&right_bound>left_bound;
reg span_changes;integer n,j;
always @* begin
 span_changes=0;
 for(j=0;j<12;j=j+1)if(j>=left_word&&j<=right_word)
  if((row_mask[j]&((j==left_word?low_mask:32'hffffffff)&(j==right_word?high_mask:32'hffffffff)))!=
     ((j==left_word?low_mask:32'hffffffff)&(j==right_word?high_mask:32'hffffffff)))span_changes=1;
end
assign busy=state!=IDLE;
assign done=done_r&&!status_clr;assign error=error_r&&!status_clr;
assign req_valid=state==LOAD_REQ||state==MASK_READ_REQ||state==MASK_WRITE_REQ||state==AUX_REQ||state==COUNT_REQ;
assign req_write=state!=LOAD_REQ&&state!=MASK_READ_REQ;
assign req_addr=state==LOAD_REQ?geometry_base+{24'd0,load_chunk,5'd0}:
 state==AUX_REQ?AUX_BASE+32'd64+{10'd0,aux_written,2'd0}:
 state==COUNT_REQ?AUX_BASE:mask_address;
assign req_beats=state==LOAD_REQ?5'd8:state==AUX_REQ?aux_beats:state==COUNT_REQ?5'd1:next_mask_beats;
assign wr_valid=state==MASK_WRITE_DATA||state==AUX_DATA||state==COUNT_DATA;
assign wr_data=state==AUX_DATA?exception_words[write_beat]:state==COUNT_DATA?{12'd0,exception_count}:row_mask[mask_pos+write_beat];
assign wr_strb=4'hf;
assign wr_last=state==COUNT_DATA||write_beat==(state==AUX_DATA?aux_beats:mask_beats)-1'b1;
assign rd_ready=state==LOAD_READ||state==MASK_READ_DATA;
assign rsp_ready=state==LOAD_READ||state==LOAD_RSP||state==MASK_READ_DATA||state==MASK_READ_RSP||state==MASK_WRITE_RSP||state==AUX_RSP||state==COUNT_RSP;
// Sync metadata RAM ports. One shared arithmetic pipeline consumes both an edge
// and a vertex at each address. CHECK samples the final active row, proving all
// intermediate signedQ values fit before any covered-row skipping is allowed.
reg [63:0] q_read,step_read;
reg [31:0] range_read,vertex_range_read;
reg [19:0] vertex_bounds_read;
reg [7:0] side_read;
reg meta_valid,meta_check,meta_last;
wire metadata_fetch=state==CHECK_FETCH||(state==BEAM_FETCH&&fetch_count<4);
wire [5:0] metadata_address=state==CHECK_FETCH?check_address:{beam,fetch_count[1:0]};
wire [8:0] sample_row=meta_check?range_read[31:16]-16'd1:row;
wire bounds_valid,bounds_error,bounds_uncertain,bounds_last;
wire [8:0] bounds_left,bounds_right;wire [1:0] bounds_seen,bounds_raw;
laser_mask_bounds_pipe u_bounds(
 .clk(user_clk),.reset_n(dma_rst_n),.valid(meta_valid),.row(sample_row),
 .q_base(q_read),.q_step(step_read),.edge_range(range_read),.edge_side(side_read),
 .vertex_bounds(vertex_bounds_read),.vertex_range(vertex_range_read),.check_last(meta_last),
 .out_valid(bounds_valid),.out_left(bounds_left),.out_right(bounds_right),.out_seen(bounds_seen),.out_raw(bounds_raw),
 .out_uncertain(bounds_uncertain),.out_error(bounds_error),.out_check_last(bounds_last));
always @(posedge user_clk)begin
 if(metadata_fetch)begin
  q_read<=q_base_table[metadata_address];step_read<=step_table[metadata_address];
  range_read<=range_table[metadata_address];side_read<=side_table[metadata_address];
  vertex_range_read<=vertex_range_table[metadata_address];vertex_bounds_read<=vertex_bounds_table[metadata_address];
 end
 if(state==ROW_START)full_read<=full_rows[row];
 if(state==NEXT_ROW)full_rows[row]<={active_full,active_group};
 if(state==LOAD_REQ&&req_ready&&load_chunk==(vertex_mode?3'd4:3'd0))begin
  beam_first[load_beam]<=448;beam_end[load_beam]<=0;
  if(load_beam==0)begin tile_first<=448;tile_end<=0;end
 end
 if(state==LOAD_READ&&rd_valid&&rd_ready&&word_at==32)
  group_table[load_beam]<={rd_data[8],rd_data[5:0]};
 if(metadata_write)begin
  if(write_range&&write_value[15:0]<write_value[31:16])begin
   if(write_value[15:0]<beam_first[load_beam])beam_first[load_beam]<=write_value[8:0];
   if(write_value[31:16]>beam_end[load_beam])beam_end[load_beam]<=write_value[24:16];
   if(write_value[15:0]<tile_first)tile_first<=write_value[8:0];
   if(write_value[31:16]>tile_end)tile_end<=write_value[24:16];
  end
  if(write_word<24)case(write_edge_word)
   1:q_base_table[write_edge_address]<={write_value,pair_low};
   3:step_table[write_edge_address]<={write_value,pair_low};
   4:range_table[write_edge_address]<=write_value;
   5:side_table[write_edge_address]<=write_value[7:0];
   default:begin end
  endcase
  else if(write_word<32)begin
   if(!write_word[0])vertex_bounds_table[write_vertex_address]<=write_value[19:0];
   else vertex_range_table[write_vertex_address]<=write_value;
  end
 end
 if(state==GROUP_START)for(n=0;n<12;n=n+1)row_mask[n]<=0;
 else if(state==ROW_SETUP&&full_hit)for(n=0;n<12;n=n+1)row_mask[n]<=32'hffffffff;
 else if(state==MASK_READ_DATA&&rd_valid&&rd_ready&&rd_resp==0)row_mask[mask_pos+mask_read_beat]<=rd_data;
 else if(state==PACK&&span_valid)for(n=0;n<12;n=n+1)
  if(n>=left_word&&n<=right_word)
   row_mask[n]<=row_mask[n]|((n==left_word?low_mask:32'hffffffff)&(n==right_word?high_mask:32'hffffffff));
end
function bounds_bad;
 input [31:0] value;
 begin bounds_bad=(|value[31:20])||value[8:0]>value[17:9]||value[17:9]>384||value[19:18]==0;end
endfunction
task fail;
 input [7:0] code;
 begin state<=IDLE;done_r<=0;error_r<=1;error_code<=code;end
endtask
task next_geometry;
 begin
  if({1'b0,load_beam}+5'd1<tile_size)begin
   load_beam<=load_beam+1'b1;geometry_base<=geometry_base+32'd224;load_chunk<=vertex_mode?3'd4:3'd0;state<=LOAD_REQ;
  end else state<=VALIDATE;
 end
endtask
task load_complete;
 begin
  if(vertex_mode)begin
   if(load_chunk<6)begin load_chunk<=load_chunk+1'b1;state<=LOAD_REQ;end
   else state<=VERTEX_START;
  end else if(load_chunk<4)begin load_chunk<=load_chunk+1'b1;state<=LOAD_REQ;end
  else next_geometry();
 end
endtask

task mask_read_complete;
 begin
  if({1'b0,mask_pos}+mask_beats<12)begin mask_pos<=mask_pos+mask_beats;state<=MASK_READ_REQ;end
  else state<=BEAM_INIT;
 end
endtask
task finish_group;
 input [4:0] resume;
 begin
  if(mask_dirty)begin mask_pos<=0;after_write<=resume;state<=MASK_WRITE_REQ;end
  else state<=resume;
 end
endtask
task finish_tile;
 begin
  if({5'd0,tile_start}+{11'd0,tile_size}<total_count)begin
   tile_start<=tile_start+tile_size;tile_size<=total_count-tile_start-tile_size>=16?5'd16:total_count-tile_start-tile_size;
   geometry_base<=geometry_base+32'd224;load_beam<=0;load_chunk<=vertex_mode?3'd4:3'd0;geometry_bad<=0;homogeneous<=1;tile_empty<=1;state<=LOAD_REQ;
  end else if(aux_fill!=0)begin aux_beats<=aux_fill;after_aux<=COUNT_REQ;state<=AUX_REQ;end
  else state<=COUNT_REQ;
 end
endtask
always @(posedge user_clk or negedge dma_rst_n)begin
 if(!dma_rst_n)begin
  vertex_mode<=0;state<=IDLE;after_write<=IDLE;after_aux<=IDLE;start_d<=0;done_r<=0;error_r<=0;error_code<=0;
  read_bad<=0;geometry_bad<=0;homogeneous<=1;tile_empty<=1;previous_valid<=0;previous_group<=0;
  geometry_base<=0;pair_low<=0;q_low_hold<=0;q_high_hold<=0;step_low_hold<=0;step_high_hold<=0;range_hold<=0;vertex_hold<=0;
  total_count<=0;tile_start<=0;tile_size<=0;load_beam<=0;beam<=0;load_chunk<=0;load_beat<=0;fetch_count<=0;check_address<=0;
  write_beat<=0;aux_fill<=0;aux_beats<=0;mask_beats<=0;mask_pos<=0;mask_read_beat<=0;row<=0;exception_count<=0;aux_written<=0;
  active_group<=0;active_full<=0;mask_dirty<=0;left_bound<=384;right_bound<=0;seen<=0;raw<=0;uncertain<=0;
  meta_valid<=0;meta_check<=0;meta_last<=0;source_end<=0;ready_at_start<=0;
 end else begin
  start_d<=start;meta_valid<=metadata_fetch;
  if(metadata_fetch)begin meta_check<=state==CHECK_FETCH;meta_last<=state==CHECK_FETCH&&{1'b0,check_address}+7'd1=={tile_size,2'd0};end
  if(status_clr&&!busy)begin done_r<=0;error_r<=0;error_code<=0;end
  if(start&&!start_d&&!busy)begin
   done_r<=0;error_r<=0;error_code<=0;vertex_mode<=ENABLE_VERTEX&&raw_mode;
   if(!count||count>1024)fail(`BLT_HWERR_GEOMETRY);
   else if(src_addr[4:0]!=0)fail(`BLT_HWERR_ALIGNMENT);
   else if(dst_addr!=MASK_BASE)fail(`BLT_HWERR_RANGE);
   else begin
    geometry_base<=src_addr;total_count<=count;tile_start<=0;tile_size<=count>=16?5'd16:count[4:0];
    load_beam<=0;load_chunk<=ENABLE_VERTEX&&raw_mode?3'd4:3'd0;geometry_bad<=0;homogeneous<=1;tile_empty<=1;row<=0;beam<=0;aux_fill<=0;exception_count<=0;aux_written<=0;
    previous_valid<=0;previous_group<=0;ready_at_start<=ddr_ready;state<=INPUT_LENGTH;
   end
  end
  case(state)
    INPUT_LENGTH:begin source_end<={1'b0,geometry_base}+{14'd0,geometry_bytes};state<=INPUT_RANGE;end
    INPUT_RANGE:begin
     if(!source_ok)fail(`BLT_HWERR_RANGE);
     else if(!ready_at_start)fail(`BLT_HWERR_NOT_READY);
     else state<=LOAD_REQ;
    end
   LOAD_REQ:if(req_ready)begin load_beat<=0;read_bad<=0;state<=LOAD_READ;end
   LOAD_READ:begin
    if(rd_valid)begin
     if(rd_resp!=0||rd_last!=(load_beat==7))read_bad<=1;
     if(!vertex_mode&&word_at<24)begin
      case(edge_word)
       0:begin pair_low<=rd_data;q_low_hold<=rd_data;end
       1:q_high_hold<=rd_data;
       2:begin pair_low<=rd_data;step_low_hold<=rd_data;end
       3:step_high_hold<=rd_data;
       4:begin range_hold<=rd_data;if(rd_data[15:0]>rd_data[31:16]||rd_data[31:16]>448)geometry_bad<=1;if(rd_data[15:0]<rd_data[31:16])tile_empty<=0;end
       5:begin
        if((rd_data!=0&&rd_data!=2&&rd_data!=4&&rd_data!=18&&rd_data!=20)||(rd_data==0&&range_hold!=0))geometry_bad<=1;
        if(rd_data[4]&&((|(q_high_hold|step_low_hold|step_high_hold))||bounds_bad(q_low_hold)))geometry_bad<=1;
       end
       default:begin end
      endcase
     end else if(!vertex_mode&&word_at<32)begin
      if(!word_at[0])begin vertex_hold<=rd_data;if(rd_data!=0&&bounds_bad(rd_data))geometry_bad<=1;end
      else begin
       if(rd_data[15:0]>rd_data[31:16]||rd_data[31:16]>448||
          (rd_data[15:0]!=rd_data[31:16]&&vertex_hold==0)||(rd_data==0&&vertex_hold!=0))geometry_bad<=1;
       if(rd_data[15:0]<rd_data[31:16])tile_empty<=0;
      end
     end else if(word_at==32)begin
      if((rd_data&32'hfffffec0)!=0)geometry_bad<=1;
      if(!previous_valid)begin if(global_load!=0||rd_data[5:0]!=0||!rd_data[8])geometry_bad<=1;end
      else if(rd_data[5:0]==previous_group)begin if(rd_data[8])geometry_bad<=1;end
      else if({1'b0,rd_data[5:0]}!={1'b0,previous_group}+7'd1||!rd_data[8])geometry_bad<=1;
      if(load_beam!=0&&rd_data[5:0]!=group_table[0][5:0])homogeneous<=0;
      previous_valid<=1;previous_group<=rd_data[5:0];
     end else if(word_at<40&&rd_data!=0)geometry_bad<=1;
     if(rd_last||load_beat==7)state<=LOAD_RSP;else load_beat<=load_beat+1'b1;
    end
    if(rsp_valid)begin
     if(rsp_error||read_bad||!rd_valid||!rd_last||load_beat!=7||rd_resp!=0)fail(`BLT_HWERR_BUS);else load_complete();
    end
   end
   LOAD_RSP:if(rsp_valid)begin if(rsp_error||read_bad)fail(`BLT_HWERR_BUS);else load_complete();end
   VERTEX_START:begin if(geometry_bad)fail(`BLT_HWERR_GEOMETRY);else state<=VERTEX_WAIT;end
   VERTEX_WAIT:begin
    if(vertex_word_valid)begin
     if(vertex_word_index<24&&(write_edge_word==0||write_edge_word==2))pair_low<=vertex_word_data;
     if(write_range&&vertex_word_data[15:0]<vertex_word_data[31:16])tile_empty<=0;
    end
    if(vertex_done)begin if(vertex_error)fail(`BLT_HWERR_GEOMETRY);else next_geometry();end
   end
   VALIDATE:begin
    if(geometry_bad)fail(`BLT_HWERR_GEOMETRY);
    else if(tile_empty&&homogeneous&&!group_table[0][6])finish_tile();
    else begin check_address<=0;state<=CHECK_FETCH;end
   end
   CHECK_FETCH:begin
    if({1'b0,check_address}+7'd1=={tile_size,2'd0})state<=CHECK_DRAIN;else check_address<=check_address+1'b1;
   end
   ROW_START:begin beam<=0;state<=ROW_SETUP;end
   ROW_SETUP:begin
    active_group<=group_table[0][5:0];active_full<=full_hit;mask_dirty<=0;
    if(group_table[0][6])state<=GROUP_START;
     // A continuation tile contributes no bits on these rows. Its first tile
     // already initialized the entire group mask, so no DDR read is needed.
     else if(homogeneous&&(row<tile_first||row>=tile_end))state<=NEXT_ROW;
    else if(full_hit)begin if(homogeneous)state<=NEXT_ROW;else state<=BEAM_INIT;end
    else begin mask_pos<=0;state<=MASK_READ_REQ;end
   end
   GROUP_START:begin active_group<=group_table[beam][5:0];active_full<=0;mask_dirty<=1;state<=BEAM_INIT;end
   MASK_READ_REQ:if(req_ready)begin mask_beats<=next_mask_beats;mask_read_beat<=0;read_bad<=0;state<=MASK_READ_DATA;end
   MASK_READ_DATA:begin
    if(rd_valid)begin
     if(rd_resp!=0||rd_last!=(mask_read_beat==mask_beats-1'b1))read_bad<=1;
     if(rd_last||mask_read_beat==mask_beats-1'b1)state<=MASK_READ_RSP;else mask_read_beat<=mask_read_beat+1'b1;
    end
    if(rsp_valid)begin
     if(rsp_error||read_bad||!rd_valid||!rd_last||mask_read_beat!=mask_beats-1'b1||rd_resp!=0)fail(`BLT_HWERR_BUS);else mask_read_complete();
    end
   end
   MASK_READ_RSP:if(rsp_valid)begin if(rsp_error||read_bad)fail(`BLT_HWERR_BUS);else mask_read_complete();end
   BEAM_INIT:begin
    if(active_full||row<beam_first[beam]||row>=beam_end[beam])state<=BEAM_END;
    else begin left_bound<=384;right_bound<=0;seen<=0;raw<=0;uncertain<=0;fetch_count<=0;state<=BEAM_FETCH;end
   end
   BEAM_FETCH:begin if(fetch_count==7)state<=PACK;else fetch_count<=fetch_count+1'b1;end
   PACK:begin
    state<=BEAM_END;
    if(uncertain)begin
     if(exception_count>=20'd458752)fail(`BLT_HWERR_RANGE);
     else begin
      exception_words[aux_fill]<={13'd0,global_beam,row};exception_count<=exception_count+1'b1;aux_fill<=aux_fill+1'b1;
      if(aux_fill==15)begin aux_beats<=16;after_aux<=BEAM_END;state<=AUX_REQ;end
     end
    end else if(span_valid&&span_changes)mask_dirty<=1;
   end
   BEAM_END:begin
    active_full<=row_all_full;
    if(row_all_full&&homogeneous)finish_group(NEXT_ROW);
    else if({1'b0,beam}+5'd1<tile_size)begin
     beam<=beam+1'b1;
     if(group_table[beam+1'b1][5:0]!=active_group)finish_group(GROUP_START);else state<=BEAM_INIT;
    end else finish_group(NEXT_ROW);
   end
   MASK_WRITE_REQ:if(req_ready)begin mask_beats<=next_mask_beats;write_beat<=0;state<=MASK_WRITE_DATA;end
   MASK_WRITE_DATA:if(wr_ready)begin if(wr_last)state<=MASK_WRITE_RSP;else write_beat<=write_beat+1'b1;end
   MASK_WRITE_RSP:if(rsp_valid)begin
    if(rsp_error)fail(`BLT_HWERR_BUS);
    else if({1'b0,mask_pos}+mask_beats<12)begin mask_pos<=mask_pos+mask_beats;state<=MASK_WRITE_REQ;end
    else begin mask_dirty<=0;state<=after_write;end
   end
   NEXT_ROW:begin
    if(row<447)begin row<=row+1'b1;state<=ROW_START;end
    else finish_tile();
   end
   AUX_REQ:if(req_ready)begin write_beat<=0;state<=AUX_DATA;end
   AUX_DATA:if(wr_ready)begin if(wr_last)state<=AUX_RSP;else write_beat<=write_beat+1'b1;end
   AUX_RSP:if(rsp_valid)begin
    if(rsp_error)fail(`BLT_HWERR_BUS);
    else begin aux_written<=aux_written+aux_beats;aux_fill<=0;state<=after_aux;end
   end
   COUNT_REQ:if(req_ready)begin write_beat<=0;state<=COUNT_DATA;end
   COUNT_DATA:if(wr_ready)state<=COUNT_RSP;
   COUNT_RSP:if(rsp_valid)begin if(rsp_error)fail(`BLT_HWERR_BUS);else begin state<=IDLE;done_r<=1;error_r<=0;error_code<=0;end end
   default:begin end
  endcase
  /* Pipeline errors take priority over ordinary state transitions, including
   * the last fetched edge and a concurrent transition to PACK/CHECK_DRAIN. */
  if(bounds_valid&&state==BEAM_FETCH)begin
   if(bounds_error)fail(`BLT_HWERR_RANGE);
   else begin
    if(bounds_left<left_bound)left_bound<=bounds_left;
    if(bounds_right>right_bound)right_bound<=bounds_right;
    seen<=seen|bounds_seen;raw<=raw|bounds_raw;uncertain<=uncertain|bounds_uncertain;
   end
  end
  if(bounds_valid&&(state==CHECK_FETCH||state==CHECK_DRAIN))begin
   if(bounds_error)fail(`BLT_HWERR_RANGE);
   else if(bounds_last)begin row<=0;state<=ROW_START;end
  end
 end
end
endmodule

// Ordered opaque color layer. Twelve coverage dwords describe one384-pixel row.
// Each group is448*48 bytes in private graphics storage; no destination reads.
`include "include/bitblt_regs.vh"
`timescale 1ps/1ps
module bitblt_laser_mask_core(
 input wire user_clk,dma_rst_n,ddr_ready,start,status_clr,
 input wire [31:0] src_addr,dst_addr,input wire [15:0] count,color,input wire [5:0] group_id,
 output wire busy,done,error,output reg [7:0] error_code,
 output wire req_valid,input wire req_ready,output wire req_write,
 output wire [31:0] req_addr,output wire [4:0] req_beats,
 output wire wr_valid,input wire wr_ready,output wire [31:0] wr_data,
 output wire [3:0] wr_strb,output wire wr_last,
 input wire rd_valid,output wire rd_ready,input wire [31:0] rd_data,
 input wire rd_last,input wire [1:0] rd_resp,
 input wire rsp_valid,output wire rsp_ready,input wire rsp_error,input wire [7:0] rsp_code
);
localparam [3:0] IDLE=0,ROW_INIT=1,READ_REQ=2,READ_DATA=3,READ_RSP=4,
 WRITE_PREP=5,WRITE_REQ=6,WRITE_DATA=7,WRITE_RSP=8;
reg [3:0] state;
reg start_d,done_r,error_r,read_bad;
reg [31:0] source_row,destination_row,row_mask[0:11];
reg [15:0] color_r;
reg [3:0] read_pos;
reg [4:0] read_beats,read_beat,write_beats,write_beat;
reg [8:0] row;
reg [7:0] first_word,end_word,write_pos;
wire [31:0] group_offset=({26'd0,group_id}<<14)+({26'd0,group_id}<<12)+({26'd0,group_id}<<10);
wire source_ok=src_addr==32'h02800000+group_offset;
wire [31:0] read_address=source_row+{26'd0,read_pos,2'd0};
wire [10:0] read_page_words=(13'd4096-{1'b0,read_address[11:0]})>>2;
wire [4:0] read_remaining=5'd12-{1'b0,read_pos};
wire [4:0] next_read_beats=read_remaining<read_page_words?read_remaining:read_page_words[4:0];
wire [4:0] read_index={1'b0,read_pos}+read_beat;
wire [31:0] write_address=destination_row+{22'd0,write_pos,2'd0};
wire [10:0] write_page_words=(13'd4096-{1'b0,write_address[11:0]})>>2;
wire [8:0] write_remaining={1'b0,end_word}-{1'b0,write_pos};
wire [4:0] next_write_beats=write_remaining<16 ?
 (write_remaining<write_page_words?write_remaining[4:0]:write_page_words[4:0]):
 (write_page_words<16?write_page_words[4:0]:5'd16);
wire [8:0] selected_dword={1'b0,write_pos}+{4'd0,write_beat};
wire [3:0] selected_mask_word=selected_dword[7:4];
wire [4:0] selected_mask_bit={selected_dword[3:0],1'b0};
wire [1:0] selected_strobe=row_mask[selected_mask_word][selected_mask_bit+:2];
assign busy=state!=IDLE;
assign done=done_r&&!status_clr;assign error=error_r&&!status_clr;
assign req_valid=state==READ_REQ||state==WRITE_REQ;
assign req_write=state==WRITE_REQ;assign req_addr=state==READ_REQ?read_address:write_address;
assign req_beats=state==READ_REQ?next_read_beats:next_write_beats;
assign wr_valid=state==WRITE_DATA;assign wr_data={color_r,color_r};
assign wr_strb={{2{selected_strobe[1]}},{2{selected_strobe[0]}}};
assign wr_last=write_beat==write_beats-1'b1;
assign rd_ready=state==READ_DATA;
assign rsp_ready=state==READ_DATA||state==READ_RSP||state==WRITE_RSP;
always @(posedge user_clk)if(state==READ_DATA&&rd_valid&&rd_ready&&rd_resp==0)
 row_mask[read_index]<=rd_data;
task fail;
 input [7:0] code;
 begin state<=IDLE;done_r<=0;error_r<=1;error_code<=code;end
endtask
task read_complete;
 begin
  if({1'b0,read_pos}+read_beats<12)begin read_pos<=read_pos+read_beats;state<=READ_REQ;end
  else state<=WRITE_PREP;
 end
endtask
task row_complete;
 begin
  if(row==447)begin state<=IDLE;done_r<=1;error_r<=0;error_code<=0;end
  else begin row<=row+1'b1;source_row<=source_row+48;destination_row<=destination_row+1280;state<=ROW_INIT;end
 end
endtask
always @(posedge user_clk or negedge dma_rst_n)begin
 if(!dma_rst_n)begin
  state<=IDLE;start_d<=0;done_r<=0;error_r<=0;error_code<=0;read_bad<=0;
  source_row<=0;destination_row<=0;color_r<=0;read_pos<=0;read_beats<=0;read_beat<=0;write_beats<=0;write_beat<=0;
  row<=0;first_word<=192;end_word<=0;write_pos<=0;
 end else begin
  start_d<=start;
  if(status_clr&&!busy)begin done_r<=0;error_r<=0;error_code<=0;end
  if(start&&!start_d&&!busy)begin
   done_r<=0;error_r<=0;error_code<=0;
   if(!count||count>1024)fail(`BLT_HWERR_GEOMETRY);
   else if(src_addr[1:0]!=0)fail(`BLT_HWERR_ALIGNMENT);
   else if(!source_ok||(dst_addr!=32'h01100040&&dst_addr!=32'h01900040))fail(`BLT_HWERR_RANGE);
   else if(!ddr_ready)fail(`BLT_HWERR_NOT_READY);
   else begin source_row<=src_addr;destination_row<=dst_addr+32'h5100;color_r<=color;row<=0;state<=ROW_INIT;end
  end
  case(state)
   ROW_INIT:begin read_pos<=0;first_word<=192;end_word<=0;state<=READ_REQ;end
   READ_REQ:if(req_ready)begin read_beats<=next_read_beats;read_beat<=0;read_bad<=0;state<=READ_DATA;end
   READ_DATA:begin
    if(rd_valid)begin
     if(rd_resp!=0||rd_last!=(read_beat==read_beats-1'b1))read_bad<=1;
     if(rd_resp==0&&rd_data!=0)begin
      if({read_index[3:0],4'd0}<first_word)first_word<={read_index[3:0],4'd0};
      end_word<=({3'd0,read_index}+8'd1)<<4;
     end
     if(rd_last||read_beat==read_beats-1'b1)state<=READ_RSP;else read_beat<=read_beat+1'b1;
    end
    if(rsp_valid)begin
     if(rsp_error||read_bad||!rd_valid||!rd_last||read_beat!=read_beats-1'b1||rd_resp!=0)fail(`BLT_HWERR_BUS);
     else read_complete();
    end
   end
   READ_RSP:if(rsp_valid)begin if(rsp_error||read_bad)fail(`BLT_HWERR_BUS);else read_complete();end
   WRITE_PREP:begin
    if(end_word==0)row_complete();else begin write_pos<=first_word;state<=WRITE_REQ;end
   end
   WRITE_REQ:if(req_ready)begin write_beats<=next_write_beats;write_beat<=0;state<=WRITE_DATA;end
   WRITE_DATA:if(wr_ready)begin if(wr_last)state<=WRITE_RSP;else write_beat<=write_beat+1'b1;end
   WRITE_RSP:if(rsp_valid)begin
    if(rsp_error)fail(`BLT_HWERR_BUS);
    else if(write_pos+write_beats<end_word)begin write_pos<=write_pos+write_beats;state<=WRITE_REQ;end
    else row_complete();
   end
   default:begin end
  endcase
 end
end
endmodule

`include "include/bitblt_regs.vh"
`timescale 1ns/1ps
module bitblt_queue_core #
(
    parameter                       MAX_BURST_BEATS = `BLT_DMA_MAX_BEATS,
    parameter ENABLE_QUEUE=1, EXTENDED_READS=1, ENABLE_AFFINE=0, ENABLE_MODEL=0, ENABLE_LASER=0, ENABLE_MASK=0, ENABLE_VERTEX=0, SHARE_AFFINE=1
)
(
    // Clock, reset and platform status
    input  wire                     user_clk,
    input  wire                     dma_rst_n,
    input  wire                     ddr_ready,

    // Upstream latched command and parameters (no APB here)
    input  wire [7:0]               cmd,
    input  wire [31:0]              src_addr,      // ignored by FILL
    input  wire [31:0]              dst_addr,
    input  wire [15:0]              w,             // pixels
    input  wire [15:0]              h,             // pixels
    input  wire [15:0]              src_stride,    // ignored by FILL
    input  wire [15:0]              dst_stride,    // pixels
    input  wire [15:0]              color,         // FILL colour, RGB565
    input  wire [15:0]              colorkey,      // COLORKEY / KEY_ALPHA
    input  wire [7:0]               alpha,         // ALPHA / KEY_ALPHA
    input  wire                     start,         // one-cycle pulse
    input  wire                     status_clr,    // high: clear DONE/ERROR/ERROR_CODE
                                                   // (APB STATUS W1C); ignored while busy

    output wire                     busy,
    output wire                     done,          // = done_r, forced low while status_clr
    output wire                     error,         // = error_r, forced low while status_clr
    output wire [7:0]               error_code,

    // Engine client: request
    output wire                     req_valid,
    input  wire                     req_ready,
    output wire                     req_write,
    output wire [31:0]              req_addr,
    output wire [4:0]               req_beats,

    // Engine client: write data
    output wire                     wr_valid,
    input  wire                     wr_ready,
    output wire [31:0]              wr_data,
    output wire [3:0]               wr_strb,
    output wire                     wr_last,

    // Engine client: read data
    input  wire                     rd_valid,
    input  wire [31:0]              rd_data,
    input  wire                     rd_last,
    input  wire [1:0]               rd_resp,
    output wire                     rd_ready,

    // Engine client: transaction result
    input  wire                     rsp_valid,
    output wire                     rsp_ready,
    input  wire                     rsp_error,
    input  wire [7:0]               rsp_code
);

// Queue command 0x06: src_addr is a64-byte-aligned immutable list, w is
// descriptor count1..4096, h must be1. A descriptor is16little-endian words:
// magic QGJ1, cmd, src, dst, {h,w}, {src_stride,dst_stride}, {key,color},
// alpha, then8zero words. Each completed raster command retires before the
// next descriptor is read. Write windows and all raster checks remain intact.
localparam [2:0] Q_IDLE=0,Q_REQ=1,Q_READ=2,Q_RSP=3,Q_VALIDATE=4,Q_LAUNCH=5,Q_RUN=6;
localparam [7:0] CMD_QUEUE=8'h06;
localparam [31:0] MAGIC=32'h51474a31;
reg [2:0] q_state;
reg direct_prepare,direct_mask_prepare,direct_vertex_prepare;
reg q_mode,q_done,q_error,start_d,direct_start,q_start,q_clear,q_read_bad;
reg [7:0] q_error_code;
reg [31:0] q_address;
reg [15:0] q_left;
reg [4:0] q_word;
reg [31:0] job[0:15];
wire c_busy,c_done,c_error;
wire [7:0] c_error_code;
wire c_req_valid,c_req_ready,c_req_write,c_wr_valid,c_wr_ready,c_wr_last;
wire [31:0] c_req_addr,c_wr_data;
wire [4:0] c_req_beats;
wire [3:0] c_wr_strb;
wire c_rd_valid,c_rd_ready,c_rsp_valid,c_rsp_ready;
// Registered request boundary separates raster geometry from engine range
// validation. The single-entry elastic register holds every request unchanged
// through downstream backpressure; data/result channels keep their handshakes.
reg request_hold_valid,request_hold_write;
reg [31:0] request_hold_addr;reg [4:0] request_hold_beats;
wire raw_req_valid,raw_req_write;
wire [31:0] raw_req_addr;wire [4:0] raw_req_beats;
wire raw_req_ready=!request_hold_valid||req_ready;
assign req_valid=request_hold_valid;
assign req_write=request_hold_write;
assign req_addr=request_hold_addr;
assign req_beats=request_hold_beats;
always @(posedge user_clk or negedge dma_rst_n)begin
 if(!dma_rst_n)begin request_hold_valid<=0;request_hold_write<=0;request_hold_addr<=0;request_hold_beats<=0;end
 else if(raw_req_ready)begin
  request_hold_valid<=raw_req_valid;
  if(raw_req_valid)begin request_hold_write<=raw_req_write;request_hold_addr<=raw_req_addr;request_hold_beats<=raw_req_beats;end
 end
end
wire fetch=(q_state==Q_REQ)||(q_state==Q_READ)||(q_state==Q_RSP);
wire queue_active=(q_state!=Q_IDLE);
wire accept=start&&!start_d&&!busy;
wire [32:0] list_end={1'b0,src_addr}+{11'd0,w,6'd0};
wire [31:0] list_slot_end=src_addr<`BLT_FRAME_B_BASE ? `BLT_FRAME_B_BASE :
                         src_addr<`BLT_ASSET_BASE ? `BLT_ASSET_BASE : `BLT_GRAPHICS_END;
wire list_legacy_ok=src_addr>=`BLT_FRAME_A_BASE&&list_end<={1'b0,list_slot_end};
wire list_extended_ok=EXTENDED_READS&&
    ((src_addr>=32'h00001000&&list_end<=33'h00400000)||
     (src_addr>=32'h04000000&&list_end<=33'h08000000));
wire mask_prepare_job=ENABLE_MASK&&!q_mode&&direct_mask_prepare;
wire mask_job=ENABLE_MASK&&q_mode&&job[1][7:0]==11;
wire mask_descriptor=ENABLE_MASK&&job[1][7:0]==11;
wire prepare_job=ENABLE_LASER&&!q_mode&&direct_prepare;
wire laser_job=ENABLE_LASER&&q_mode&&(job[1][7:0]==9);
wire laser_descriptor=ENABLE_LASER&&(job[1][7:0]==9);
wire model_job=ENABLE_MODEL&&q_mode&&(job[1][7:0]==8);
wire model_descriptor=ENABLE_MODEL&&(job[1][7:0]==8);
wire affine_job=ENABLE_AFFINE&&q_mode&&(job[1][7:0]==7);
wire affine_descriptor=ENABLE_AFFINE&&(job[1][7:0]==7);
wire descriptor_bad=(job[0]!=MAGIC)||(job[1][31:8]!=0)||
 (mask_descriptor ? (job[4][31:16]!=1||job[5]!=640||job[6][31:16]!=0||job[7]!=255||job[9][31:6]!=0||
   (|(job[10]|job[11]|job[12]|job[13]|job[14]|job[15]))) : laser_descriptor ? (job[4][31:16]!=1||job[5]!=640||job[6][31:16]!=0||job[7]!=255||
   (|(job[9]|job[10]|job[11]|job[12]|job[13]|job[14]|job[15]))) : model_descriptor ? (job[4][31:16]!=1||job[5]!=640||job[6]!=32'hf81f0000||job[7]!=255||
   (|(job[8]|job[9]|job[10]|job[11]|job[12]|job[13]|job[14]|job[15]))) : affine_descriptor ? (job[7]!=255||job[5][31:16]!=16||job[14]!=32'h00100010) :
  ((job[1][7:0]<1)||(job[1][7:0]>5)||(job[7][31:8]!=0)||
   (|(job[8]|job[9]|job[10]|job[11]|job[12]|job[13]|job[14]|job[15]))));
assign busy=queue_active||direct_start||c_busy||request_hold_valid;
assign done=q_mode?(q_done&&!status_clr):c_done;
assign error=q_mode?(q_error&&!status_clr):c_error;
assign error_code=q_mode?q_error_code:c_error_code;
assign raw_req_valid=fetch?(q_state==Q_REQ):c_req_valid;
assign raw_req_write=fetch?1'b0:c_req_write;
assign raw_req_addr=fetch?q_address:c_req_addr;
assign raw_req_beats=fetch?5'd16:c_req_beats;
assign c_req_ready=!fetch&&raw_req_ready;
assign wr_valid=!fetch&&c_wr_valid;
assign wr_data=c_wr_data;
assign wr_strb=c_wr_strb;
assign wr_last=c_wr_last;
assign c_wr_ready=!fetch&&wr_ready;
assign rd_ready=fetch?(q_state==Q_READ):c_rd_ready;
assign c_rd_valid=!fetch&&rd_valid;
assign rsp_ready=fetch?((q_state==Q_READ)||(q_state==Q_RSP)):c_rsp_ready;
assign c_rsp_valid=!fetch&&rsp_valid;
wire r_busy,r_done,r_error;
wire [7:0] r_error_code;
wire r_req_valid,r_req_ready,r_req_write,r_wr_valid,r_wr_ready,r_wr_last;
wire [31:0] r_req_addr,r_wr_data;
wire [4:0] r_req_beats;
wire [3:0] r_wr_strb;
wire r_rd_valid,r_rd_ready,r_rsp_valid,r_rsp_ready;
wire a_busy,a_done,a_error;
wire [7:0] a_error_code;
wire a_req_valid,a_req_ready,a_req_write,a_wr_valid,a_wr_ready,a_wr_last;
wire [31:0] a_req_addr,a_wr_data;
wire [4:0] a_req_beats;
wire [3:0] a_wr_strb;
wire a_rd_valid,a_rd_ready,a_rsp_valid,a_rsp_ready;
wire m_busy,m_done,m_error;
wire [7:0] m_error_code;
wire m_req_valid,m_req_ready,m_req_write,m_wr_valid,m_wr_ready,m_wr_last;
wire [31:0] m_req_addr,m_wr_data;wire [4:0] m_req_beats;wire [3:0] m_wr_strb;
wire m_rd_valid,m_rd_ready,m_rsp_valid,m_rsp_ready;
wire l_busy,l_done,l_error;
wire [7:0] l_error_code;
wire l_req_valid,l_req_ready,l_req_write,l_wr_valid,l_wr_ready,l_wr_last;
wire [31:0] l_req_addr,l_wr_data;wire [4:0] l_req_beats;wire [3:0] l_wr_strb;
wire l_rd_valid,l_rd_ready,l_rsp_valid,l_rsp_ready;
wire p_busy,p_done,p_error;
wire [7:0] p_error_code;
wire p_req_valid,p_req_ready,p_req_write,p_wr_valid,p_wr_ready,p_wr_last;
wire [31:0] p_req_addr,p_wr_data;wire [4:0] p_req_beats;wire [3:0] p_wr_strb;
wire p_rd_valid,p_rd_ready,p_rsp_valid,p_rsp_ready;
wire x_busy,x_done,x_error;wire [7:0] x_error_code;
wire x_req_valid,x_req_ready,x_req_write,x_wr_valid,x_wr_ready,x_wr_last;
wire [31:0] x_req_addr,x_wr_data;wire [4:0] x_req_beats;wire [3:0] x_wr_strb;
wire x_rd_valid,x_rd_ready,x_rsp_valid,x_rsp_ready;
wire u_busy,u_done,u_error;wire [7:0] u_error_code;
wire u_req_valid,u_req_ready,u_req_write,u_wr_valid,u_wr_ready,u_wr_last;
wire [31:0] u_req_addr,u_wr_data;wire [4:0] u_req_beats;wire [3:0] u_wr_strb;
wire u_rd_valid,u_rd_ready,u_rsp_valid,u_rsp_ready;
assign c_busy=mask_prepare_job?u_busy:mask_job?x_busy:prepare_job?p_busy:laser_job?l_busy:model_job?m_busy:affine_job?a_busy:r_busy;
assign c_done=mask_prepare_job?u_done:mask_job?x_done:prepare_job?p_done:laser_job?l_done:model_job?m_done:affine_job?a_done:r_done;
assign c_error=mask_prepare_job?u_error:mask_job?x_error:prepare_job?p_error:laser_job?l_error:model_job?m_error:affine_job?a_error:r_error;
assign c_error_code=mask_prepare_job?u_error_code:mask_job?x_error_code:prepare_job?p_error_code:laser_job?l_error_code:model_job?m_error_code:affine_job?a_error_code:r_error_code;
assign c_req_valid=mask_prepare_job?u_req_valid:mask_job?x_req_valid:prepare_job?p_req_valid:laser_job?l_req_valid:model_job?m_req_valid:affine_job?a_req_valid:r_req_valid;
assign c_req_write=mask_prepare_job?u_req_write:mask_job?x_req_write:prepare_job?p_req_write:laser_job?l_req_write:model_job?m_req_write:affine_job?a_req_write:r_req_write;
assign c_req_addr=mask_prepare_job?u_req_addr:mask_job?x_req_addr:prepare_job?p_req_addr:laser_job?l_req_addr:model_job?m_req_addr:affine_job?a_req_addr:r_req_addr;
assign c_req_beats=mask_prepare_job?u_req_beats:mask_job?x_req_beats:prepare_job?p_req_beats:laser_job?l_req_beats:model_job?m_req_beats:affine_job?a_req_beats:r_req_beats;
assign c_wr_valid=mask_prepare_job?u_wr_valid:mask_job?x_wr_valid:prepare_job?p_wr_valid:laser_job?l_wr_valid:model_job?m_wr_valid:affine_job?a_wr_valid:r_wr_valid;
assign c_wr_data=mask_prepare_job?u_wr_data:mask_job?x_wr_data:prepare_job?p_wr_data:laser_job?l_wr_data:model_job?m_wr_data:affine_job?a_wr_data:r_wr_data;
assign c_wr_strb=mask_prepare_job?u_wr_strb:mask_job?x_wr_strb:prepare_job?p_wr_strb:laser_job?l_wr_strb:model_job?m_wr_strb:affine_job?a_wr_strb:r_wr_strb;
assign c_wr_last=mask_prepare_job?u_wr_last:mask_job?x_wr_last:prepare_job?p_wr_last:laser_job?l_wr_last:model_job?m_wr_last:affine_job?a_wr_last:r_wr_last;
assign c_rd_ready=mask_prepare_job?u_rd_ready:mask_job?x_rd_ready:prepare_job?p_rd_ready:laser_job?l_rd_ready:model_job?m_rd_ready:affine_job?a_rd_ready:r_rd_ready;
assign c_rsp_ready=mask_prepare_job?u_rsp_ready:mask_job?x_rsp_ready:prepare_job?p_rsp_ready:laser_job?l_rsp_ready:model_job?m_rsp_ready:affine_job?a_rsp_ready:r_rsp_ready;
assign r_req_ready=!mask_prepare_job&&!mask_job&&!prepare_job&&!laser_job&&!affine_job&&!model_job&&c_req_ready;
assign x_req_ready=mask_job&&c_req_ready;
assign u_req_ready=mask_prepare_job&&c_req_ready;
assign p_req_ready=prepare_job&&c_req_ready;
assign l_req_ready=laser_job&&c_req_ready;
assign m_req_ready=model_job&&c_req_ready;
assign a_req_ready=affine_job&&c_req_ready;
assign r_wr_ready=!mask_prepare_job&&!mask_job&&!prepare_job&&!laser_job&&!affine_job&&!model_job&&c_wr_ready;
assign x_wr_ready=mask_job&&c_wr_ready;
assign u_wr_ready=mask_prepare_job&&c_wr_ready;
assign p_wr_ready=prepare_job&&c_wr_ready;
assign l_wr_ready=laser_job&&c_wr_ready;
assign m_wr_ready=model_job&&c_wr_ready;
assign a_wr_ready=affine_job&&c_wr_ready;
assign r_rd_valid=!mask_prepare_job&&!mask_job&&!prepare_job&&!laser_job&&!affine_job&&!model_job&&c_rd_valid;
assign x_rd_valid=mask_job&&c_rd_valid;
assign u_rd_valid=mask_prepare_job&&c_rd_valid;
assign p_rd_valid=prepare_job&&c_rd_valid;
assign l_rd_valid=laser_job&&c_rd_valid;
assign m_rd_valid=model_job&&c_rd_valid;
assign a_rd_valid=affine_job&&c_rd_valid;
assign r_rsp_valid=!mask_prepare_job&&!mask_job&&!prepare_job&&!laser_job&&!affine_job&&!model_job&&c_rsp_valid;
assign x_rsp_valid=mask_job&&c_rsp_valid;
assign u_rsp_valid=mask_prepare_job&&c_rsp_valid;
assign p_rsp_valid=prepare_job&&c_rsp_valid;
assign l_rsp_valid=laser_job&&c_rsp_valid;
assign m_rsp_valid=model_job&&c_rsp_valid;
assign a_rsp_valid=affine_job&&c_rsp_valid;
bitblt_core #(.MAX_BURST_BEATS(MAX_BURST_BEATS),.EXTENDED_READS(EXTENDED_READS)) u_raster(
 .user_clk(user_clk),.dma_rst_n(dma_rst_n),.ddr_ready(ddr_ready),
 .cmd(q_mode?job[1][7:0]:cmd),.src_addr(q_mode?job[2]:src_addr),
 .dst_addr(q_mode?job[3]:dst_addr),.w(q_mode?job[4][15:0]:w),.h(q_mode?job[4][31:16]:h),
 .src_stride(q_mode?job[5][31:16]:src_stride),.dst_stride(q_mode?job[5][15:0]:dst_stride),
 .color(q_mode?job[6][15:0]:color),.colorkey(q_mode?job[6][31:16]:colorkey),.alpha(q_mode?job[7][7:0]:alpha),
 .start((q_start&&!mask_job&&!laser_job&&!affine_job&&!model_job)||(direct_start&&!mask_prepare_job&&!prepare_job)),.status_clr(status_clr||q_clear||direct_start),
 .busy(r_busy),.done(r_done),.error(r_error),.error_code(r_error_code),
 .req_valid(r_req_valid),.req_ready(r_req_ready),.req_write(r_req_write),.req_addr(r_req_addr),.req_beats(r_req_beats),
 .wr_valid(r_wr_valid),.wr_ready(r_wr_ready),.wr_data(r_wr_data),.wr_strb(r_wr_strb),.wr_last(r_wr_last),
 .rd_valid(r_rd_valid),.rd_ready(r_rd_ready),.rd_data(rd_data),.rd_last(rd_last),.rd_resp(rd_resp),
 .rsp_valid(r_rsp_valid),.rsp_ready(r_rsp_ready),.rsp_error(rsp_error),.rsp_code(rsp_code)
);
generate if(SHARE_AFFINE)begin:shared_affine_enabled
wire  model_aff_start;
wire  model_aff_status_clr;
wire  model_aff_cache_invalidate;
wire [31:0] model_aff_src_addr;
wire [31:0] model_aff_dst_addr;
wire [31:0] model_aff_source_version;
wire [15:0] model_aff_w;
wire [15:0] model_aff_h;
wire [15:0] model_aff_dst_stride;
wire [15:0] model_aff_colorkey;
wire [31:0] model_aff_qa;
wire [31:0] model_aff_qb;
wire [31:0] model_aff_qc;
wire [31:0] model_aff_qd;
wire [31:0] model_aff_qe;
wire [31:0] model_aff_qf;
wire  model_aff_req_ready;
wire  model_aff_wr_ready;
wire  model_aff_rd_valid;
wire  model_aff_rsp_valid;
wire  shared_aff_busy;
wire  shared_aff_done;
wire  shared_aff_error;
wire [7:0] shared_aff_error_code;
wire  shared_aff_req_valid;
wire  shared_aff_req_write;
wire [31:0] shared_aff_req_addr;
wire [4:0] shared_aff_req_beats;
wire  shared_aff_wr_valid;
wire [31:0] shared_aff_wr_data;
wire [3:0] shared_aff_wr_strb;
wire  shared_aff_wr_last;
wire  shared_aff_rd_ready;
wire  shared_aff_rsp_ready;
reg shared_last_model;
always @(posedge user_clk or negedge dma_rst_n)begin
 if(!dma_rst_n)shared_last_model<=0;else shared_last_model<=model_job;
end
bitblt_affine_core u_affine(
.user_clk(user_clk) ,
 .dma_rst_n(dma_rst_n) ,
 .ddr_ready(ddr_ready) ,
 .start(model_job ? model_aff_start : (q_start&&affine_job)) ,
 .status_clr(model_job ? model_aff_status_clr : (status_clr||q_clear||direct_start)) ,
 .cache_invalidate((accept&&ENABLE_QUEUE&&cmd==CMD_QUEUE)||(model_job!=shared_last_model)) ,
 .src_addr(model_job ? model_aff_src_addr : (job[2])) ,
 .dst_addr(model_job ? model_aff_dst_addr : (job[3])) ,
 .source_version(model_job ? model_aff_source_version : (job[15])) ,
 .w(model_job ? model_aff_w : (job[4][15:0])) ,
 .h(model_job ? model_aff_h : (job[4][31:16])) ,
 .dst_stride(model_job ? model_aff_dst_stride : (job[5][15:0])) ,
 .colorkey(model_job ? model_aff_colorkey : (job[6][31:16])) ,
 .qa(model_job ? model_aff_qa : (job[8])) ,
 .qb(model_job ? model_aff_qb : (job[9])) ,
 .qc(model_job ? model_aff_qc : (job[10])) ,
 .qd(model_job ? model_aff_qd : (job[11])) ,
 .qe(model_job ? model_aff_qe : (job[12])) ,
 .qf(model_job ? model_aff_qf : (job[13])) ,
 .busy(shared_aff_busy) ,
 .done(shared_aff_done) ,
 .error(shared_aff_error) ,
 .error_code(shared_aff_error_code) ,
 .req_valid(shared_aff_req_valid) ,
 .req_ready(model_job ? model_aff_req_ready : (a_req_ready)) ,
 .req_write(shared_aff_req_write) ,
 .req_addr(shared_aff_req_addr) ,
 .req_beats(shared_aff_req_beats) ,
 .wr_valid(shared_aff_wr_valid) ,
 .wr_ready(model_job ? model_aff_wr_ready : (a_wr_ready)) ,
 .wr_data(shared_aff_wr_data) ,
 .wr_strb(shared_aff_wr_strb) ,
 .wr_last(shared_aff_wr_last) ,
 .rd_valid(model_job ? model_aff_rd_valid : (a_rd_valid)) ,
 .rd_ready(shared_aff_rd_ready) ,
 .rd_data(rd_data) ,
 .rd_last(rd_last) ,
 .rd_resp(rd_resp) ,
 .rsp_valid(model_job ? model_aff_rsp_valid : (a_rsp_valid)) ,
 .rsp_ready(shared_aff_rsp_ready) ,
 .rsp_error(rsp_error) ,
 .rsp_code(rsp_code));
assign a_busy=!model_job&&shared_aff_busy;
assign a_done=!model_job&&shared_aff_done;
assign a_error=!model_job&&shared_aff_error;
assign a_error_code=shared_aff_error_code;
assign a_req_valid=!model_job&&shared_aff_req_valid;
assign a_req_write=shared_aff_req_write;
assign a_req_addr=shared_aff_req_addr;
assign a_req_beats=shared_aff_req_beats;
assign a_wr_valid=!model_job&&shared_aff_wr_valid;
assign a_wr_data=shared_aff_wr_data;
assign a_wr_strb=shared_aff_wr_strb;
assign a_wr_last=!model_job&&shared_aff_wr_last;
assign a_rd_ready=!model_job&&shared_aff_rd_ready;
assign a_rsp_ready=!model_job&&shared_aff_rsp_ready;
bitblt_model_core #(.EXTERNAL_AFFINE(1)) u_model(
 .user_clk(user_clk),.dma_rst_n(dma_rst_n),.ddr_ready(ddr_ready),
 .start(q_start&&model_job),.status_clr(status_clr||q_clear||direct_start),
 .cache_invalidate(accept&&ENABLE_QUEUE&&cmd==CMD_QUEUE),.src_addr(job[2]),.dst_addr(job[3]),.count(job[4][15:0]),
 .busy(m_busy),.done(m_done),.error(m_error),.error_code(m_error_code),
 .req_valid(m_req_valid),.req_ready(m_req_ready),.req_write(m_req_write),.req_addr(m_req_addr),.req_beats(m_req_beats),
 .wr_valid(m_wr_valid),.wr_ready(m_wr_ready),.wr_data(m_wr_data),.wr_strb(m_wr_strb),.wr_last(m_wr_last),
 .rd_valid(m_rd_valid),.rd_ready(m_rd_ready),.rd_data(rd_data),.rd_last(rd_last),.rd_resp(rd_resp),
 .rsp_valid(m_rsp_valid),.rsp_ready(m_rsp_ready),.rsp_error(rsp_error),.rsp_code(rsp_code),
.shared_start(model_aff_start),
.shared_status_clr(model_aff_status_clr),
.shared_cache_invalidate(model_aff_cache_invalidate),
.shared_src_addr(model_aff_src_addr),
.shared_dst_addr(model_aff_dst_addr),
.shared_source_version(model_aff_source_version),
.shared_w(model_aff_w),
.shared_h(model_aff_h),
.shared_dst_stride(model_aff_dst_stride),
.shared_colorkey(model_aff_colorkey),
.shared_qa(model_aff_qa),
.shared_qb(model_aff_qb),
.shared_qc(model_aff_qc),
.shared_qd(model_aff_qd),
.shared_qe(model_aff_qe),
.shared_qf(model_aff_qf),
.shared_req_ready(model_aff_req_ready),
.shared_wr_ready(model_aff_wr_ready),
.shared_rd_valid(model_aff_rd_valid),
.shared_rsp_valid(model_aff_rsp_valid),
.shared_busy(model_job&&shared_aff_busy),
.shared_done(model_job&&shared_aff_done),
.shared_error(model_job&&shared_aff_error),
.shared_error_code(shared_aff_error_code),
.shared_req_valid(model_job&&shared_aff_req_valid),
.shared_req_write(shared_aff_req_write),
.shared_req_addr(shared_aff_req_addr),
.shared_req_beats(shared_aff_req_beats),
.shared_wr_valid(model_job&&shared_aff_wr_valid),
.shared_wr_data(shared_aff_wr_data),
.shared_wr_strb(shared_aff_wr_strb),
.shared_wr_last(model_job&&shared_aff_wr_last),
.shared_rd_ready(model_job&&shared_aff_rd_ready),
.shared_rsp_ready(model_job&&shared_aff_rsp_ready));
end else begin:private_affine_enabled
bitblt_affine_core u_affine(
 .user_clk(user_clk),.dma_rst_n(dma_rst_n),.ddr_ready(ddr_ready),
 .start(q_start&&affine_job),.status_clr(status_clr||q_clear||direct_start),
 .cache_invalidate(accept&&ENABLE_QUEUE&&cmd==CMD_QUEUE),
 .src_addr(job[2]),.dst_addr(job[3]),.source_version(job[15]),
 .w(job[4][15:0]),.h(job[4][31:16]),.dst_stride(job[5][15:0]),.colorkey(job[6][31:16]),
 .qa(job[8]),.qb(job[9]),.qc(job[10]),.qd(job[11]),.qe(job[12]),.qf(job[13]),
 .busy(a_busy),.done(a_done),.error(a_error),.error_code(a_error_code),
 .req_valid(a_req_valid),.req_ready(a_req_ready),.req_write(a_req_write),.req_addr(a_req_addr),.req_beats(a_req_beats),
 .wr_valid(a_wr_valid),.wr_ready(a_wr_ready),.wr_data(a_wr_data),.wr_strb(a_wr_strb),.wr_last(a_wr_last),
 .rd_valid(a_rd_valid),.rd_ready(a_rd_ready),.rd_data(rd_data),.rd_last(rd_last),.rd_resp(rd_resp),
 .rsp_valid(a_rsp_valid),.rsp_ready(a_rsp_ready),.rsp_error(rsp_error),.rsp_code(rsp_code));
bitblt_model_core u_model(
 .user_clk(user_clk),.dma_rst_n(dma_rst_n),.ddr_ready(ddr_ready),
 .start(q_start&&model_job),.status_clr(status_clr||q_clear||direct_start),
 .cache_invalidate(accept&&ENABLE_QUEUE&&cmd==CMD_QUEUE),.src_addr(job[2]),.dst_addr(job[3]),.count(job[4][15:0]),
 .busy(m_busy),.done(m_done),.error(m_error),.error_code(m_error_code),
 .req_valid(m_req_valid),.req_ready(m_req_ready),.req_write(m_req_write),.req_addr(m_req_addr),.req_beats(m_req_beats),
 .wr_valid(m_wr_valid),.wr_ready(m_wr_ready),.wr_data(m_wr_data),.wr_strb(m_wr_strb),.wr_last(m_wr_last),
 .rd_valid(m_rd_valid),.rd_ready(m_rd_ready),.rd_data(rd_data),.rd_last(rd_last),.rd_resp(rd_resp),
 .rsp_valid(m_rsp_valid),.rsp_ready(m_rsp_ready),.rsp_error(rsp_error),.rsp_code(rsp_code));
end endgenerate
generate if(ENABLE_LASER)begin:legacy_prepare_enabled
bitblt_laser_prepare_core u_laser_p(
 .user_clk(user_clk),.dma_rst_n(dma_rst_n),.ddr_ready(ddr_ready),
 .start(direct_start&&prepare_job),.status_clr(status_clr||q_clear||direct_start),
 .src_addr(src_addr),.dst_addr(dst_addr),.count(h==1?w:16'd0),
 .busy(p_busy),.done(p_done),.error(p_error),.error_code(p_error_code),
 .req_valid(p_req_valid),.req_ready(p_req_ready),.req_write(p_req_write),.req_addr(p_req_addr),.req_beats(p_req_beats),
 .wr_valid(p_wr_valid),.wr_ready(p_wr_ready),.wr_data(p_wr_data),.wr_strb(p_wr_strb),.wr_last(p_wr_last),
 .rd_valid(p_rd_valid),.rd_ready(p_rd_ready),.rd_data(rd_data),.rd_last(rd_last),.rd_resp(rd_resp),
 .rsp_valid(p_rsp_valid),.rsp_ready(p_rsp_ready),.rsp_error(rsp_error),.rsp_code(rsp_code));
end else begin:legacy_prepare_disabled
 // All these outputs are unselected because prepare_job is constant0.
 assign p_busy=0,p_done=0,p_error=0,p_error_code=0;
 assign p_req_valid=0,p_req_write=0,p_req_addr=0,p_req_beats=0;
 assign p_wr_valid=0,p_wr_data=0,p_wr_strb=0,p_wr_last=0;
 assign p_rd_ready=0,p_rsp_ready=0;
end endgenerate
bitblt_laser_span_core u_laser_l(
 .user_clk(user_clk),.dma_rst_n(dma_rst_n),.ddr_ready(ddr_ready),
 .start(q_start&&laser_job),.status_clr(status_clr||q_clear||direct_start),
 .src_addr(job[8]),.dst_addr(job[3]),.count(job[4][15:0]),.color(job[6][15:0]),
 .busy(l_busy),.done(l_done),.error(l_error),.error_code(l_error_code),
 .req_valid(l_req_valid),.req_ready(l_req_ready),.req_write(l_req_write),.req_addr(l_req_addr),.req_beats(l_req_beats),
 .wr_valid(l_wr_valid),.wr_ready(l_wr_ready),.wr_data(l_wr_data),.wr_strb(l_wr_strb),.wr_last(l_wr_last),
 .rd_valid(l_rd_valid),.rd_ready(l_rd_ready),.rd_data(rd_data),.rd_last(rd_last),.rd_resp(rd_resp),
 .rsp_valid(l_rsp_valid),.rsp_ready(l_rsp_ready),.rsp_error(rsp_error),.rsp_code(rsp_code));
bitblt_laser_mask_prepare_core #(.ENABLE_VERTEX(ENABLE_VERTEX)) u_mask_u(
 .raw_mode(direct_vertex_prepare),
 .user_clk(user_clk),.dma_rst_n(dma_rst_n),.ddr_ready(ddr_ready),
 .start(direct_start&&mask_prepare_job),.status_clr(status_clr||q_clear||direct_start),.src_addr(src_addr),.dst_addr(dst_addr),.count(h==1?w:16'd0),
 .busy(u_busy),.done(u_done),.error(u_error),.error_code(u_error_code),
 .req_valid(u_req_valid),.req_ready(u_req_ready),.req_write(u_req_write),.req_addr(u_req_addr),.req_beats(u_req_beats),
 .wr_valid(u_wr_valid),.wr_ready(u_wr_ready),.wr_data(u_wr_data),.wr_strb(u_wr_strb),.wr_last(u_wr_last),
 .rd_valid(u_rd_valid),.rd_ready(u_rd_ready),.rd_data(rd_data),.rd_last(rd_last),.rd_resp(rd_resp),
 .rsp_valid(u_rsp_valid),.rsp_ready(u_rsp_ready),.rsp_error(rsp_error),.rsp_code(rsp_code));
bitblt_laser_mask_core u_mask_x(
 .user_clk(user_clk),.dma_rst_n(dma_rst_n),.ddr_ready(ddr_ready),
 .start(q_start&&mask_job),.status_clr(status_clr||q_clear||direct_start),.src_addr(job[8]),.dst_addr(job[3]),.count(job[4][15:0]),.color(job[6][15:0]),.group_id(job[9][5:0]),
 .busy(x_busy),.done(x_done),.error(x_error),.error_code(x_error_code),
 .req_valid(x_req_valid),.req_ready(x_req_ready),.req_write(x_req_write),.req_addr(x_req_addr),.req_beats(x_req_beats),
 .wr_valid(x_wr_valid),.wr_ready(x_wr_ready),.wr_data(x_wr_data),.wr_strb(x_wr_strb),.wr_last(x_wr_last),
 .rd_valid(x_rd_valid),.rd_ready(x_rd_ready),.rd_data(rd_data),.rd_last(rd_last),.rd_resp(rd_resp),
 .rsp_valid(x_rsp_valid),.rsp_ready(x_rsp_ready),.rsp_error(rsp_error),.rsp_code(rsp_code));
task fail_queue;
 input [7:0] code;
 begin q_state<=Q_IDLE;q_done<=0;q_error<=1;q_error_code<=code;q_clear<=1;end
endtask
always @(posedge user_clk or negedge dma_rst_n)begin
 if(!dma_rst_n)begin
  direct_prepare<=0;direct_mask_prepare<=0;direct_vertex_prepare<=0;q_state<=Q_IDLE;q_mode<=0;q_done<=0;q_error<=0;q_error_code<=0;start_d<=0;
  direct_start<=0;q_start<=0;q_clear<=0;q_read_bad<=0;q_address<=0;q_left<=0;q_word<=0;
 end else begin
  start_d<=start;direct_start<=0;q_start<=0;q_clear<=0;
  if(status_clr&&!busy)begin q_done<=0;q_error<=0;q_error_code<=0;end
  if(accept)begin
    direct_prepare<=ENABLE_LASER&&cmd==10;direct_mask_prepare<=(ENABLE_MASK&&cmd==12)||(ENABLE_VERTEX&&ENABLE_MASK&&cmd==13);direct_vertex_prepare<=ENABLE_VERTEX&&ENABLE_MASK&&cmd==13;
   if(ENABLE_QUEUE&&cmd==CMD_QUEUE)begin
    q_mode<=1;q_done<=0;q_error<=0;q_error_code<=0;q_clear<=1;
    q_address<=src_addr;q_left<=w;q_word<=0;q_read_bad<=0;
    if(w==0||w>4096||h!=1)fail_queue(`BLT_HWERR_GEOMETRY);
    else if(src_addr[5:0]!=0)fail_queue(`BLT_HWERR_ALIGNMENT);
    else if(!list_legacy_ok&&!list_extended_ok)fail_queue(`BLT_HWERR_RANGE);
    else if(!ddr_ready)fail_queue(`BLT_HWERR_NOT_READY);
    else q_state<=Q_REQ;
   end else begin q_mode<=0;direct_start<=1;end
  end
  case(q_state)
   Q_REQ:if(raw_req_ready)begin q_state<=Q_READ;q_word<=0;q_read_bad<=0;end
   Q_READ:begin
    if(rd_valid)begin
     job[q_word[3:0]]<=rd_data;
     if(rd_resp!=0||rd_last!=(q_word==15))q_read_bad<=1;
     if(rd_last||q_word==15)q_state<=Q_RSP;else q_word<=q_word+1'b1;
    end
    if(rsp_valid)begin
     if(rsp_error||q_read_bad)fail_queue(`BLT_HWERR_BUS);
     else if(rd_valid&&rd_last&&q_word==15&&rd_resp==0)q_state<=Q_VALIDATE;
     else fail_queue(`BLT_HWERR_BUS);
    end
   end
   Q_RSP:if(rsp_valid)begin
    if(rsp_error||q_read_bad)fail_queue(`BLT_HWERR_BUS);
    else q_state<=Q_VALIDATE;
   end
   Q_VALIDATE:begin
    if(descriptor_bad)fail_queue(`BLT_HWERR_COMMAND);
    else begin q_clear<=1;q_state<=Q_LAUNCH;end
   end
   Q_LAUNCH:begin q_start<=1;q_state<=Q_RUN;end
   Q_RUN:begin
    if(c_error)fail_queue(c_error_code);
    else if(c_done)begin
     q_clear<=1;
     if(q_left==1)begin q_state<=Q_IDLE;q_done<=1;q_error<=0;q_error_code<=0;end
     else begin q_left<=q_left-1'b1;q_address<=q_address+64;q_state<=Q_REQ;end
    end
   end
   default:begin end
  endcase
 end
end
endmodule
