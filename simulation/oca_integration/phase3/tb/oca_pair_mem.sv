// SPDX-License-Identifier: Apache-2.0
// Target contract oca_pair_mem_v1.
//
// One AXI subordinate for one RP. It executes every request the bridge
// presents. It has no testbench transaction tag, no duplicate filter, and
// no stale-response window.
//
// - INCR bursts. AW/AR BURST is not rewritten.
// - SIZE selects the beat width the bridge presents. Bytes outside that
//   width are ignored. WSTRB selects written bytes.
// - A write updates memory on the W handshake, before B is offered.
// - B is offered RESP_LAT cycles after the WLAST handshake, one ID at a
//   time, in the order WLAST completed. BRESP is OKAY (2'b00).
// - R beats start RESP_LAT cycles after the AR handshake, in AR order.
//   Each beat is the bytes currently in memory. RRESP is OKAY. RLAST is
//   1 on the last beat and 0 on earlier beats.
// - AWREADY, WREADY, and ARREADY stay 1 except for a single programmed
//   low interval (aw_stall / w_stall / ar_stall cycles) that begins the
//   first time that channel's VALID is seen after stall_arm.
// - B and R wait while the bridge holds the corresponding READY low.
//   The offered ID, RESP, data, and LAST stay constant while VALID is 1
//   and READY is 0.
// - Power-on reset (rst_n) withdraws VALID and discards a response that
//   had not yet been offered. Bytes already written stay. rst_n is the
//   power-on reset of this model. A later AOU_SW_RESET or die I_RESETN
//   does not clear this memory unless the caller pulses rst_n, which the
//   pair bench does not do after time 0.
// - abandon, while rst_n stays 1, discards queued and offered responses
//   and an accepted address whose data is still outstanding. It does not
//   write the byte array. That is the attached-subordinate recovery of
//   integration guide 3.1.1, invoked by the test, not a second copy of
//   the bridge reset. Leaving abandon at 0 keeps the response queued:
//   that is a deliberate contract violation when the bridge has reset.
// - hold_b keeps a completed write's B in the queue and does not offer it.
// - hold_r does the same for a completed read's R beats.
// - tight_r presents the next R beat on the handshake cycle, with VALID
//   held. The default leaves the one-cycle VALID gap.
// - effect_en arms a test-target counter. Each W handshake that stores at
//   least one byte increments n_effect by 1. The byte array is unchanged
//   by that increment: storing the same bytes again still counts again.
//   This is not an AXI atomic, and abandon does not roll it back.

`timescale 1ns/1ps

module oca_pair_mem #(
    parameter int RESP_LAT = 2,
    parameter int DATA_W   = 512
) (
    input  logic               clk,
    input  logic               rst_n,
    input  logic               stall_arm,
    input  logic [15:0]        aw_stall,
    input  logic [15:0]        w_stall,
    input  logic [15:0]        ar_stall,
    input  logic               hold_b,
    input  logic               hold_r,
    input  logic               abandon,
    input  logic               tight_r,
    input  logic               effect_en,

    input  logic [9:0]         awid,
    input  logic [63:0]        awaddr,
    input  logic [7:0]         awlen,
    input  logic [2:0]         awsize,
    input  logic [1:0]         awburst,
    input  logic               awvalid,
    output logic               awready,

    input  logic [DATA_W-1:0]  wdata,
    input  logic [DATA_W/8-1:0] wstrb,
    input  logic               wlast,
    input  logic               wvalid,
    output logic               wready,

    output logic [9:0]         bid,
    output logic [1:0]         bresp,
    output logic               bvalid,
    input  logic               bready,

    input  logic [9:0]         arid,
    input  logic [63:0]        araddr,
    input  logic [7:0]         arlen,
    input  logic [2:0]         arsize,
    input  logic               arvalid,
    output logic               arready,

    output logic [9:0]         rid,
    output logic [DATA_W-1:0]  rdata,
    output logic [1:0]         rresp,
    output logic               rlast,
    output logic               rvalid,
    input  logic               rready,

    output logic [31:0]        n_aw,
    output logic [31:0]        n_wlast,
    output logic [31:0]        n_ar,
    output logic [31:0]        n_rlast,
    output logic [31:0]        n_b,
    output logic [31:0]        n_bytes,
    output logic [31:0]        n_discard_b,
    output logic [31:0]        n_discard_r,
    output logic [31:0]        n_b_queued,
    output logic [31:0]        n_r_queued,
    output logic [31:0]        last_effect_cyc,
    output logic [31:0]        n_effect
);

    localparam int STRB = DATA_W/8;
    logic [7:0] mem [0:65535];

    logic aw_stall_done, w_stall_done, ar_stall_done;
    logic [15:0] aw_stall_cnt, w_stall_cnt, ar_stall_cnt;

    assign bresp = 2'b00;
    assign rresp = 2'b00;

    always_ff @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            aw_stall_done <= 1'b0;
            w_stall_done  <= 1'b0;
            ar_stall_done <= 1'b0;
            aw_stall_cnt  <= '0;
            w_stall_cnt   <= '0;
            ar_stall_cnt  <= '0;
        end else if (stall_arm) begin
            if (!aw_stall_done && awvalid && aw_stall != 0) begin
                if (aw_stall_cnt == aw_stall) aw_stall_done <= 1'b1;
                else aw_stall_cnt <= aw_stall_cnt + 1'b1;
            end else if (aw_stall == 0) aw_stall_done <= 1'b1;
            if (!w_stall_done && wvalid && w_stall != 0) begin
                if (w_stall_cnt == w_stall) w_stall_done <= 1'b1;
                else w_stall_cnt <= w_stall_cnt + 1'b1;
            end else if (w_stall == 0) w_stall_done <= 1'b1;
            if (!ar_stall_done && arvalid && ar_stall != 0) begin
                if (ar_stall_cnt == ar_stall) ar_stall_done <= 1'b1;
                else ar_stall_cnt <= ar_stall_cnt + 1'b1;
            end else if (ar_stall == 0) ar_stall_done <= 1'b1;
        end
    end

    assign awready = rst_n && (aw_stall == 0 || aw_stall_done || !stall_arm);
    assign wready  = rst_n && (w_stall == 0 || w_stall_done || !stall_arm);
    assign arready = rst_n && (ar_stall == 0 || ar_stall_done || !stall_arm);

    // Outstanding write bursts whose address has been accepted and whose
    // W beats are still arriving, then a B queue of completed bursts.
    localparam int Q = 32;
    logic [9:0]  wq_id   [0:Q-1];
    logic [15:0] wq_addr [0:Q-1];
    logic [7:0]  wq_len  [0:Q-1];
    logic [2:0]  wq_size [0:Q-1];
    logic [7:0]  wq_beat [0:Q-1];
    int unsigned wq_w, wq_r, wq_n;

    logic [9:0]  bq_id [0:Q-1];
    int unsigned bq_w, bq_r, bq_n;
    int unsigned b_delay;
    logic [31:0] mcyc;
    assign n_b_queued = bq_n;

    logic [9:0]  rq_id   [0:Q-1];
    logic [15:0] rq_addr [0:Q-1];
    logic [7:0]  rq_len  [0:Q-1];
    logic [2:0]  rq_size [0:Q-1];
    logic [7:0]  rq_beat [0:Q-1];
    int unsigned rq_w, rq_r, rq_n;
    int unsigned r_delay;
    logic        r_busy;

    function automatic int unsigned beat_bytes(input logic [2:0] size);
        beat_bytes = 1 << size;
    endfunction

    // Blocking updates so an AW and the first W of that burst, or a WLAST
    // and the next AW, can share a cycle. The bridge is allowed to do both.
    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            wq_w = 0; wq_r = 0; wq_n = 0;
            bq_w = 0; bq_r = 0; bq_n = 0;
            rq_w = 0; rq_r = 0; rq_n = 0;
            b_delay = 0;
            r_delay = 0;
            r_busy  = 1'b0;
            bvalid  <= 1'b0;
            rvalid  <= 1'b0;
            bid     <= '0;
            rid     <= '0;
            rdata   <= '0;
            rlast   <= 1'b0;
            n_aw <= 0; n_wlast <= 0; n_ar <= 0; n_rlast <= 0; n_b <= 0;
            n_bytes <= 0; n_discard_b <= 0; n_discard_r <= 0;
            n_r_queued <= 0;
            last_effect_cyc <= 0; mcyc <= 0;
            n_effect <= 0;
        end else if (abandon) begin
            // Response recovery only. mem[] is not written here.
            mcyc <= mcyc + 1;
            n_discard_b <= n_discard_b + bq_n + (bvalid ? 32'd1 : 32'd0);
            n_discard_r <= n_discard_r + rq_n + (rvalid ? 32'd1 : 32'd0);
            wq_w = 0; wq_r = 0; wq_n = 0;
            bq_w = 0; bq_r = 0; bq_n = 0;
            rq_w = 0; rq_r = 0; rq_n = 0;
            b_delay = 0; r_delay = 0; r_busy = 1'b0;
            bvalid <= 1'b0;
            rvalid <= 1'b0;
            n_r_queued <= 0;
        end else begin
            int unsigned wrote;
            mcyc <= mcyc + 1;
            wrote = 0;
            if (awvalid && awready) begin
                wq_id[wq_w]   = awid;
                wq_addr[wq_w] = awaddr[15:0];
                wq_len[wq_w]  = awlen;
                wq_size[wq_w] = awsize;
                wq_beat[wq_w] = '0;
                wq_w = (wq_w + 1) % Q;
                wq_n = wq_n + 1;
                n_aw <= n_aw + 1;
            end
            if (wvalid && wready && wq_n != 0) begin
                int unsigned nbytes;
                nbytes = beat_bytes(wq_size[wq_r]);
                for (int i = 0; i < STRB; i++) begin
                    if (i < nbytes && wstrb[i]) begin
                        mem[16'(wq_addr[wq_r] + wq_beat[wq_r] * nbytes + i)] <= wdata[i*8 +: 8];
                        wrote = wrote + 1;
                    end
                end
                if (wrote != 0) begin
                    n_bytes <= n_bytes + wrote;
                    last_effect_cyc <= mcyc;
                    // One count per storing W beat. A second write of the
                    // same bytes counts again. abandon does not touch this.
                    if (effect_en) n_effect <= n_effect + 1;
                end
                if (wlast || wq_beat[wq_r] == wq_len[wq_r]) begin
                    bq_id[bq_w] = wq_id[wq_r];
                    bq_w = (bq_w + 1) % Q;
                    bq_n = bq_n + 1;
                    wq_r = (wq_r + 1) % Q;
                    wq_n = wq_n - 1;
                    n_wlast <= n_wlast + 1;
                end else begin
                    wq_beat[wq_r] = wq_beat[wq_r] + 1'b1;
                end
            end
            if (bvalid && bready) begin
                bvalid <= 1'b0;
                n_b <= n_b + 1;
            end else if (!bvalid && bq_n != 0 && !hold_b) begin
                if (b_delay >= RESP_LAT) begin
                    bid     <= bq_id[bq_r];
                    bvalid  <= 1'b1;
                    bq_r    = (bq_r + 1) % Q;
                    bq_n    = bq_n - 1;
                    b_delay = 0;
                end else b_delay = b_delay + 1;
            end

            if (arvalid && arready) begin
                rq_id[rq_w]   = arid;
                rq_addr[rq_w] = araddr[15:0];
                rq_len[rq_w]  = arlen;
                rq_size[rq_w] = arsize;
                rq_beat[rq_w] = '0;
                rq_w = (rq_w + 1) % Q;
                rq_n = rq_n + 1;
                n_ar <= n_ar + 1;
            end
            if (rvalid && rready && tight_r && !rlast && rq_n != 0) begin
                // Presenting a non-last beat already advanced rq_beat to the
                // next index. Offer that beat in this handshake cycle.
                int unsigned nbytes;
                nbytes = beat_bytes(rq_size[rq_r]);
                rid   <= rq_id[rq_r];
                rlast <= (rq_beat[rq_r] == rq_len[rq_r]);
                rvalid <= 1'b1;
                rdata <= '0;
                for (int i = 0; i < STRB; i++) begin
                    if (i < nbytes)
                        rdata[i*8 +: 8] <= mem[16'(rq_addr[rq_r] + rq_beat[rq_r] * nbytes + i)];
                end
                if (rq_beat[rq_r] == rq_len[rq_r]) begin
                    rq_r = (rq_r + 1) % Q;
                    rq_n = rq_n - 1;
                    r_busy = 1'b0;
                    r_delay = 0;
                end else rq_beat[rq_r] = rq_beat[rq_r] + 1'b1;
            end else if (rvalid && rready) begin
                rvalid <= 1'b0;
                if (rlast) n_rlast <= n_rlast + 1;
            end else if (!rvalid && rq_n != 0 && !hold_r) begin
                if (!r_busy) begin
                    if (r_delay >= RESP_LAT) r_busy = 1'b1;
                    else r_delay = r_delay + 1;
                end else begin
                    int unsigned nbytes;
                    nbytes = beat_bytes(rq_size[rq_r]);
                    rid   <= rq_id[rq_r];
                    rlast <= (rq_beat[rq_r] == rq_len[rq_r]);
                    rvalid <= 1'b1;
                    rdata <= '0;
                    for (int i = 0; i < STRB; i++) begin
                        if (i < nbytes)
                            rdata[i*8 +: 8] <= mem[16'(rq_addr[rq_r] + rq_beat[rq_r] * nbytes + i)];
                    end
                    if (rq_beat[rq_r] == rq_len[rq_r]) begin
                        rq_r = (rq_r + 1) % Q;
                        rq_n = rq_n - 1;
                        r_busy = 1'b0;
                        r_delay = 0;
                    end else rq_beat[rq_r] = rq_beat[rq_r] + 1'b1;
                end
            end
            n_r_queued <= rq_n;
        end
    end

endmodule
