// SPDX-License-Identifier: Apache-2.0
// Profile oca_fdi_wire_v1.
//
// Both AOU_TOP instances are FDI protocol-layer (LP) clients. Each expects an
// adapter (PL) partner. This module is that partner for both dies and a beat
// pipe between them. It is not a UCIe PHY, retry buffer, or CRC checker.
//
// Link state per side follows the sequence in aou_lsm_driver.do_bringup with
// clk_req_hold_bringup=1 (hw/ip/aou/dv/uvm/env/fdi/l2/aou_lsm_driver.svh):
// Reset, pl_clk_req until lp_clk_ack, pl_inband_pres held with pl_clk_req,
// wait for lp_state_req==Active, pl_rx_active_req until lp_rx_active_sts,
// then pl_state_sts=Active, then drop pl_clk_req. The gap between steps is
// LAT cycles. LAT defaults to 2, inside the L2 agent's lat_min..lat_max of
// 1..6. That range is the bench's adapter model, not a number taken from a
// UCIe text in this workspace.
//
// Mainband: a beat is accepted when the source is Active, lp_valid and
// lp_irdy are 1, pl_trdy is 1, and the pipe has a free slot. It is presented
// once, in order, as pl_valid/pl_data on the other side once that side is
// Active. pl_flit_cancel and pl_stallreq are tied 0. Nothing is dropped or
// duplicated. force_trdy_low withholds pl_trdy on both sides; the source
// bridge holds its beat.
//
// This profile is a simplified transport. It has no replay buffer, no CRC,
// and no mainband retry. The events below are not one flush. What happens
// to a beat still in the pipe is a rule of oca_fdi_wire_v1, not a quotation
// of UCIe r1.1 (that text is not in this workspace).
//
//   Event                         Accept  Deliver  Pipe contents
//   por_n low (this module's rst) stop    stop     discarded, because the
//                                                  pipe registers reset
//   AOU_SW_RESET / a die I_RESETN no effect on this module. Callers must
//                                 not tie those resets to rst_n if the beat
//                                 is supposed to survive them.
//   cmd LinkReset (pl_state 4'h9) stop    stop     discarded on that cycle.
//                                                  Profile assumption: there
//                                                  is nowhere to keep a beat
//                                                  across a link reset.
//   cmd LinkError (pl_state 4'hA) stop    stop     retained. Delivery stays
//                                                  blocked while LinkError
//                                                  is held.
//   cmd Retrain (pl_state 4'hB)   stop    stop     retained. cmd Retrain-exit
//                                                  drives Active and resumes
//                                                  the same beats.
//   cmd ToReset (pl_state 4'h0,   stop    stop     discarded on that cycle,
//   presence dropped)                              including beats LinkError
//                                                  had retained. This is the
//                                                  adapter leaving for Reset.
//   cmd Restart                   bring-up from state 0, as after power-on.
//                                 The pipe is not cleared again here. A beat
//                                 that survived would still be delivered.
//                                 LinkReset and ToReset are what clear it.
//   hold_deliver                  accept  stop     retained. Test stall.
//                                                  Not pl_stallreq, which
//                                                  stays 0.
//
// L1, Disabled, PM entry, and LinkDisable are not driven. lp_linkerror still
// forces the bring-up error state and is not a recovery sequence.

`timescale 1ns/1ps

module oca_fdi_wire #(
    parameter int DATA_W = 512,
    parameter int LAT    = 2,
    parameter int DEPTH  = 16
) (
    input  logic                          clk,
    input  logic                          rst_n,
    input  logic                          force_trdy_low,
    // cmd is sampled on the rising edge of cmd_req. cmd_mask selects sides.
    // 1 LinkReset, 2 LinkError, 3 Retrain, 4 ToReset, 5 Retrain exit, 6 Restart.
    input  logic [2:0]                    cmd,
    input  logic                          cmd_req,
    input  logic [1:0]                    cmd_mask,
    input  logic                          hold_deliver,

    input  logic [1:0][3:0]               lp_state_req,
    input  logic [1:0]                    lp_wake_req,
    input  logic [1:0]                    lp_clk_ack,
    input  logic [1:0]                    lp_rx_active_sts,
    input  logic [1:0]                    lp_linkerror,
    input  logic [1:0]                    lp_valid,
    input  logic [1:0]                    lp_irdy,
    input  logic [1:0]                    lp_stallack,
    input  logic [1:0][DATA_W-1:0]        lp_data,

    output logic [1:0][3:0]               pl_state_sts,
    output logic [1:0]                    pl_inband_pres,
    output logic [1:0]                    pl_clk_req,
    output logic [1:0]                    pl_wake_ack,
    output logic [1:0]                    pl_rx_active_req,
    output logic [1:0]                    pl_valid,
    output logic [1:0][DATA_W-1:0]        pl_data,
    output logic [1:0]                    pl_trdy,
    output logic [1:0]                    pl_stallreq,
    output logic [1:0]                    pl_flit_cancel,
    output logic [1:0]                    link_up,
    output logic                          bringup_err,

    output logic [1:0][31:0]              n_accept,
    output logic [1:0][31:0]              n_deliver,
    output logic [1:0][31:0]              n_trdy_block,
    output logic [1:0][31:0]              n_discard,
    output logic [31:0]                   max_occupancy,
    output logic [1:0][31:0]              occupancy,
    output logic [1:0][31:0]              fsm_state,
    output logic                          cmd_done
);

    localparam int BR_TMO = 8000;
    localparam int PTR_W  = $clog2(DEPTH);

    logic [31:0] cyc;
    always_ff @(posedge clk or negedge rst_n) begin
        if (!rst_n) cyc <= '0;
        else        cyc <= cyc + 1'b1;
    end

    logic cmd_req_d;
    wire  cmd_rise = cmd_req & ~cmd_req_d;
    always_ff @(posedge clk or negedge rst_n) begin
        if (!rst_n) cmd_req_d <= 1'b0;
        else        cmd_req_d <= cmd_req;
    end

    // Discard is combinational on the command edge so a pop in that same
    // cycle cannot deliver a beat the command is abandoning.
    wire [1:0] discard_now;
    assign discard_now[0] = cmd_rise && cmd_mask[0] && (cmd == 3'd1 || cmd == 3'd4);
    assign discard_now[1] = cmd_rise && cmd_mask[1] && (cmd == 3'd1 || cmd == 3'd4);

    assign pl_stallreq    = '0;
    assign pl_flit_cancel = '0;

    logic side_err;
    assign bringup_err = side_err;

    logic [1:0] push;
    logic [1:0] pop;
    logic [1:0][PTR_W:0] occ;

    generate
        for (genvar s = 0; s < 2; s++) begin : g_side
            logic [4:0]  st;
            logic [15:0] wait_n;
            logic [15:0] tmo;
            logic [LAT:0] wake_dly;

            always_ff @(posedge clk or negedge rst_n) begin
                if (!rst_n) wake_dly <= '0;
                else        wake_dly <= {wake_dly[LAT-1:0], lp_wake_req[s]};
            end
            assign pl_wake_ack[s] = wake_dly[LAT];

            // 0 hold reset, 1 clk req, 2 wait clk ack, 3 gap, 4 inband,
            // 5 wait Active req, 6 gap, 7 rx req, 8 wait rx sts, 9 gap,
            // 10 drive Active, 11 drop clk, 12 up, 13 error
            always_ff @(posedge clk or negedge rst_n) begin
                if (!rst_n) begin
                    st                 <= 4'd0;
                    wait_n             <= '0;
                    tmo                <= '0;
                    pl_state_sts[s]    <= 4'h0;
                    pl_inband_pres[s]  <= 1'b0;
                    pl_clk_req[s]      <= 1'b0;
                    pl_rx_active_req[s]<= 1'b0;
                    link_up[s]         <= 1'b0;
                end else if (lp_linkerror[s]) begin
                    st <= 5'd13;
                end else if (cmd_rise && cmd_mask[s]) begin
                    // One edge, one transition. Holding cmd_req does not repeat it.
                    case (cmd)
                        3'd1: begin
                            pl_state_sts[s]     <= 4'h9;
                            link_up[s]          <= 1'b0;
                            pl_rx_active_req[s] <= 1'b0;
                            st <= 5'd20;
                            $display("WIRE side %0d LinkReset at cycle %0d", s, cyc);
                        end
                        3'd2: begin
                            pl_state_sts[s] <= 4'hA;
                            link_up[s]      <= 1'b0;
                            st <= 5'd21;
                            $display("WIRE side %0d LinkError at cycle %0d", s, cyc);
                        end
                        3'd3: begin
                            pl_state_sts[s] <= 4'hB;
                            link_up[s]      <= 1'b0;
                            st <= 5'd22;
                            $display("WIRE side %0d Retrain at cycle %0d", s, cyc);
                        end
                        3'd4: begin
                            pl_state_sts[s]     <= 4'h0;
                            pl_inband_pres[s]   <= 1'b0;
                            pl_clk_req[s]       <= 1'b0;
                            pl_rx_active_req[s] <= 1'b0;
                            link_up[s]          <= 1'b0;
                            st <= 5'd23;
                            $display("WIRE side %0d ToReset at cycle %0d", s, cyc);
                        end
                        3'd5: begin
                            pl_state_sts[s] <= 4'h1;
                            link_up[s]      <= 1'b1;
                            st <= 5'd12;
                            $display("WIRE side %0d Retrain exit at cycle %0d", s, cyc);
                        end
                        3'd6: begin
                            st                  <= 5'd0;
                            wait_n              <= '0;
                            tmo                 <= '0;
                            link_up[s]          <= 1'b0;
                            pl_state_sts[s]     <= 4'h0;
                            pl_inband_pres[s]   <= 1'b0;
                            pl_clk_req[s]       <= 1'b0;
                            pl_rx_active_req[s] <= 1'b0;
                            $display("WIRE side %0d restart at cycle %0d", s, cyc);
                        end
                        default: st <= st;
                    endcase
                end else begin
                    case (st)
                        4'd0: begin
                            pl_state_sts[s] <= 4'h0;
                            if (wait_n == LAT[15:0]) begin
                                st     <= 4'd1;
                                wait_n <= '0;
                                tmo    <= '0;
                            end else wait_n <= wait_n + 1'b1;
                        end
                        4'd1: begin
                            pl_clk_req[s] <= 1'b1;
                            st            <= 4'd2;
                            tmo           <= '0;
                        end
                        4'd2: begin
                            if (lp_clk_ack[s] === 1'b1) begin
                                st     <= 4'd3;
                                wait_n <= '0;
                            end else if (tmo == BR_TMO[15:0]) st <= 4'd13;
                            else tmo <= tmo + 1'b1;
                        end
                        4'd3: begin
                            if (wait_n == LAT[15:0]) begin
                                pl_inband_pres[s] <= 1'b1;
                                st     <= 4'd5;
                                wait_n <= '0;
                                tmo    <= '0;
                            end else wait_n <= wait_n + 1'b1;
                        end
                        4'd5: begin
                            if (lp_state_req[s] === 4'h1) begin
                                st     <= 4'd6;
                                wait_n <= '0;
                            end else if (tmo == BR_TMO[15:0]) st <= 4'd13;
                            else tmo <= tmo + 1'b1;
                        end
                        4'd6: begin
                            if (wait_n == LAT[15:0]) begin
                                pl_rx_active_req[s] <= 1'b1;
                                st     <= 4'd8;
                                wait_n <= '0;
                                tmo    <= '0;
                            end else wait_n <= wait_n + 1'b1;
                        end
                        4'd8: begin
                            if (lp_rx_active_sts[s] === 1'b1) begin
                                st     <= 4'd9;
                                wait_n <= '0;
                            end else if (tmo == BR_TMO[15:0]) st <= 4'd13;
                            else tmo <= tmo + 1'b1;
                        end
                        4'd9: begin
                            if (wait_n == LAT[15:0]) begin
                                pl_state_sts[s] <= 4'h1;
                                st     <= 4'd11;
                                wait_n <= '0;
                                tmo    <= '0;
                            end else wait_n <= wait_n + 1'b1;
                        end
                        4'd11: begin
                            pl_clk_req[s] <= 1'b0;
                            if (lp_clk_ack[s] === 1'b0) begin
                                link_up[s] <= 1'b1;
                                st         <= 4'd12;
                                $display("WIRE side %0d Active at cycle %0d", s, cyc);
                            end else if (tmo == BR_TMO[15:0]) st <= 4'd13;
                            else tmo <= tmo + 1'b1;
                        end
                        4'd12: begin
                            link_up[s] <= 1'b1;
                        end
                        5'd20: begin
                            pl_state_sts[s]     <= 4'h9;
                            link_up[s]          <= 1'b0;
                            pl_rx_active_req[s] <= 1'b0;
                        end
                        5'd21: begin
                            pl_state_sts[s] <= 4'hA;
                            link_up[s]      <= 1'b0;
                        end
                        5'd22: begin
                            pl_state_sts[s] <= 4'hB;
                            link_up[s]      <= 1'b0;
                        end
                        5'd23: begin
                            pl_state_sts[s]     <= 4'h0;
                            pl_inband_pres[s]   <= 1'b0;
                            pl_clk_req[s]       <= 1'b0;
                            pl_rx_active_req[s] <= 1'b0;
                            link_up[s]          <= 1'b0;
                        end
                        default: begin
                            st <= 5'd13;
                        end
                    endcase
                end
            end

            assign fsm_state[s] = {27'd0, st};

            always_ff @(posedge clk or negedge rst_n) begin
                if (!rst_n) begin
                    n_accept[s]     <= '0;
                    n_trdy_block[s] <= '0;
                end else begin
                    if (push[s]) n_accept[s] <= n_accept[s] + 1'b1;
                    if (link_up[s] && (lp_valid[s] || lp_irdy[s]) && !pl_trdy[s])
                        n_trdy_block[s] <= n_trdy_block[s] + 1'b1;
                end
            end
        end
    endgenerate

    always_ff @(posedge clk or negedge rst_n) begin
        if (!rst_n) side_err <= 1'b0;
        else if (g_side[0].st == 4'd13 || g_side[1].st == 4'd13) begin
            side_err <= 1'b1;
            if (!side_err)
                $display("WIRE bring-up error side0 st=%0d side1 st=%0d linkerror=%b%b cycle %0d",
                         g_side[0].st, g_side[1].st, lp_linkerror[1], lp_linkerror[0], cyc);
        end
    end

    generate
        for (genvar s = 0; s < 2; s++) begin : g_pipe
            localparam int D = 1 - s;
            logic [DATA_W-1:0] slot [0:DEPTH-1];
            logic [PTR_W-1:0]  wptr, rptr;
            logic [PTR_W:0]    count;

            assign occ[s] = count;
            assign occupancy[s] = 32'(count);
            assign pl_trdy[s] = link_up[s] && (count < DEPTH[PTR_W:0]) && !force_trdy_low;
            assign push[s] = pl_trdy[s] && lp_valid[s] && lp_irdy[s];
            // hold_deliver parks a beat. discard_now abandons it on LinkReset
            // or ToReset. Both suppress pop in the same cycle.
            assign pop[D] = link_up[D] && (count != '0) && !hold_deliver && !discard_now[s];
            assign pl_valid[D] = pop[D];
            assign pl_data[D]  = slot[rptr];

            always_ff @(posedge clk or negedge rst_n) begin
                if (!rst_n) begin
                    wptr  <= '0;
                    rptr  <= '0;
                    count <= '0;
                    n_deliver[D] <= '0;
                    n_discard[s] <= '0;
                end else if (discard_now[s]) begin
                    n_discard[s] <= n_discard[s] + 32'(count);
                    wptr  <= '0;
                    rptr  <= '0;
                    count <= '0;
                    if (count != '0)
                        $display("WIRE discard src %0d beats %0d at cycle %0d cmd %0d head=%h",
                                 s, count, cyc, cmd, slot[rptr][31:0]);
                end else begin
                    if (push[s] && !pop[D]) count <= count + 1'b1;
                    else if (!push[s] && pop[D]) count <= count - 1'b1;
                    if (push[s]) begin
                        slot[wptr] <= lp_data[s];
                        wptr <= wptr + 1'b1;
                    end
                    if (pop[D]) begin
                        rptr <= rptr + 1'b1;
                        n_deliver[D] <= n_deliver[D] + 1'b1;
                    end
                end
            end
        end
    endgenerate

    always_ff @(posedge clk or negedge rst_n) begin
        if (!rst_n) max_occupancy <= '0;
        else begin
            if ({27'd0, occ[0]} > max_occupancy) max_occupancy <= {27'd0, occ[0]};
            if ({27'd0, occ[1]} > max_occupancy) max_occupancy <= {27'd0, occ[1]};
        end
    end

    // lp_stallack is observed and not acted on. Stallreq is not driven.
    wire unused_stall = |lp_stallack;
    wire unused_ok = unused_stall ^ unused_stall;

    function automatic bit side_at(input logic [4:0] st, input logic up, input logic [3:0] pls,
                                   input logic masked, input logic [2:0] which);
        if (!masked) side_at = 1'b1;
        else case (which)
            3'd1: side_at = (st == 5'd20);
            3'd2: side_at = (st == 5'd21);
            3'd3: side_at = (st == 5'd22);
            3'd4: side_at = (st == 5'd23);
            3'd5: side_at = (st == 5'd12) && (pls == 4'h1);
            3'd6: side_at = (st == 5'd12) && up;
            default: side_at = 1'b0;
        endcase
    endfunction
    assign cmd_done = cmd_req &&
                      side_at(g_side[0].st, link_up[0], pl_state_sts[0], cmd_mask[0], cmd) &&
                      side_at(g_side[1].st, link_up[1], pl_state_sts[1], cmd_mask[1], cmd);

endmodule
