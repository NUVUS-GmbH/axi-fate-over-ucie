// SPDX-License-Identifier: Apache-2.0
// Two AOU_TOP instances, profile oca_aou_pair_1x512_sp64, transport
// oca_fdi_wire_v1, target oca_pair_mem_v1.
//
// AXI USER is tied 0. The driver's loop index is not placed on any DUT pin.
// The scoreboard pairs responses with requests by AXI ID and per-ID order,
// which are fields the bridge already carries.

`timescale 1ns/1ps

module tb_aou_pair;
    localparam int DATA_W = 512;
    localparam int STRB_W = DATA_W/8;
    localparam int SQ     = 32;

    logic clk, pclk, por_n, rst_n, prst_n;

    function automatic string viol_name(input int code);
        case (code)
            0: viol_name = "MSGTYPE";
            1: viol_name = "MISCOP";
            2: viol_name = "ACTIVATIONOP";
            3: viol_name = "DLENGTH";
            4: viol_name = "RSVD_NONZERO";
            5: viol_name = "MSGSTART";
            6: viol_name = "ACT_SEQ";
            7: viol_name = "MSG_ORDER";
            8: viol_name = "CRD_UNDERFLOW";
            9: viol_name = "MISC_PLACEMENT";
            10: viol_name = "ADV_ORDER";
            11: viol_name = "RP_RANGE";
            12: viol_name = "FDID";
            13: viol_name = "CRD_OVERFLOW";
            14: viol_name = "RP_MAP";
            default: viol_name = "UNKNOWN";
        endcase
    endfunction

    function automatic bit scn_is_p4(input string s);
        scn_is_p4 = (s == "a_before_req" || s == "a_mid_w" || s == "a_queued" ||
                     s == "a_wire" || s == "a_after_exec" || s == "a_b_held" ||
                     s == "a_early" || s == "a_stale" || s == "a_linkerror" ||
                     s == "a_retrain" || s == "a_core_rst" || s == "b_keep_b" ||
                     s == "b_uni" ||
                     (s.len() >= 2 && s.substr(0, 1) == "r_"));
    endfunction

    function automatic bit scn_is_p5(input string s);
        scn_is_p5 = (s.len() >= 2 && s.substr(0, 1) == "f_");
    endfunction

    function automatic bit scn_is_p6(input string s);
        scn_is_p6 = (s.len() >= 2 && s.substr(0, 1) == "n_");
    endfunction
    int unsigned cyc;

    initial clk = 1'b0;
    always #0.5 clk = ~clk;
    initial begin
        pclk = 1'b0;
        forever #5 pclk = ~pclk;
    end
    initial begin
        por_n = 1'b0;
        repeat (30) @(posedge clk);
        por_n = 1'b1;
    end
    assign rst_n  = por_n;
    assign prst_n = por_n;

    always_ff @(posedge clk or negedge rst_n) begin
        if (!rst_n) cyc <= 0;
        else        cyc <= cyc + 1;
    end

    string scn;
    initial begin
        scn = "rw";
        void'($value$plusargs("scn=%s", scn));
        p4_mode = scn_is_p4(scn) || scn_is_p5(scn);
        epoch_cyc = 0;
    end

    logic early_mode;
    logic force_trdy_low;
    initial begin
        force_trdy_low = 1'b0;
        early_mode = 1'b0;
    end

    // Manager (S) and observed response pins, one per die.
    logic [1:0][9:0]  s_awid, s_arid, s_bid, s_rid;
    logic [1:0][63:0] s_awaddr, s_araddr;
    logic [1:0][7:0]  s_awlen, s_arlen;
    logic [1:0][2:0]  s_awsize, s_arsize;
    logic [1:0][1:0]  s_awburst;
    logic [1:0][3:0]  s_awcache;
    logic [1:0]       s_awvalid, s_awready, s_wvalid, s_wready, s_wlast;
    logic [1:0]       s_bvalid, s_bready, s_arvalid, s_arready, s_rvalid, s_rready, s_rlast;
    logic [1:0][1:0]  s_bresp, s_rresp;
    logic [1:0][DATA_W-1:0] s_wdata, s_rdata;
    logic [1:0][STRB_W-1:0] s_wstrb;

    logic [1:0][31:0] paddr, pwdata, prdata;
    logic [1:0]       psel, penable, pwrite, pready, pslverr;

    logic [1:0]       int_act, int_early, int_wdt, link_up_pin;
    logic [1:0][3:0]  fdi_fsm;
    logic [1:0]       act_en_pin, act_dis_pin;

    logic [1:0][3:0]  lp_state_req, pl_state_sts;
    logic [1:0]       lp_wake_req, lp_clk_ack, lp_rx_active_sts, lp_linkerror;
    logic [1:0]       lp_valid, lp_irdy, lp_stallack;
    logic [1:0]       pl_inband, pl_clk_req, pl_wake_ack, pl_rx_req;
    logic [1:0]       pl_valid, pl_trdy, pl_stallreq, pl_cancel;
    logic [1:0][DATA_W-1:0] lp_data, pl_data;
    // Optional byte capture for the independent C++ AoU 0.8 codec audit.
    integer aou08_capture_fd = 0;
    string aou08_capture_path;
    integer aou08_capture_phase[2] = '{0,0};
    logic [2047:0] aou08_capture_flit[2];
    initial begin
        if ($value$plusargs("aou08_capture=%s", aou08_capture_path)) begin
            aou08_capture_fd = $fopen(aou08_capture_path, "w");
            if (!aou08_capture_fd) $fatal(1, "cannot open AoU capture");
        end
    end
    always @(posedge clk) if (rst_n && aou08_capture_fd) begin
        for (int side=0;side<2;side++) if (lp_valid[side] && lp_irdy[side] && pl_trdy[side]) begin
            aou08_capture_flit[side][aou08_capture_phase[side]*DATA_W +: DATA_W] = lp_data[side];
            if (aou08_capture_phase[side]==2048/DATA_W-1) begin
                $fwrite(aou08_capture_fd, "%0d ", side);
                for (int b=0;b<256;b++) $fwrite(aou08_capture_fd,"%02x",aou08_capture_flit[side][b*8+:8]);
                $fwrite(aou08_capture_fd,"\n");
                aou08_capture_phase[side]=0;
            end else aou08_capture_phase[side]++;
        end
    end

    logic [1:0]       wire_up;
    logic             wire_err;
    logic [1:0][31:0] n_accept, n_deliver, n_trdy_block, wire_fsm;
    logic [31:0]      max_occ;

    // Target-side observations copied out of the generate for the scoreboard.
    logic [1:0][9:0]  m_awid, m_arid, m_bid, m_rid;
    logic [1:0][63:0] m_awaddr, m_araddr;
    logic [1:0][7:0]  m_awlen, m_arlen;
    logic [1:0]       m_awvalid, m_awready, m_wvalid, m_wready, m_wlast;
    logic [1:0]       m_bvalid, m_bready, m_arvalid, m_arready, m_rvalid, m_rready, m_rlast;
    logic [1:0][DATA_W-1:0] m_wdata, m_rdata;
    logic [1:0][STRB_W-1:0] m_wstrb;
    logic [1:0][31:0] tgt_aw, tgt_wlast, tgt_ar, tgt_rlast, tgt_b;

    logic [1:0][15:0] chk_viol;
    logic [1:0]       chk_trig;
    logic [14:0]      chk_class [1:0];
    logic [31:0]      chk_lp_flit [1:0];
    logic [31:0]      chk_pl_flit [1:0];
    logic [1:0][7:0]  chk_code;

    int n_err;
    int n_err_aw;
    int n_err_b;
    int n_err_mon;
    int b_hold_cyc [1:0];
    int r_hold_cyc [1:0];
    int max_ost;
    int ost_now;
    int s_aw_n [1:0];
    int s_wbeat_n [1:0];
    int s_wlast_n [1:0];
    int s_b_n [1:0];
    int s_b_okay [1:0];
    int s_b_offer [1:0];
    logic s_bvalid_d [1:0];
    logic s_rvalid_d [1:0];
    int s_ar_n [1:0];
    int s_rbeat_n [1:0];
    int s_rlast_n [1:0];
    int s_r_n [1:0];
    int s_r_okay [1:0];
    int s_r_offer [1:0];
    int m_aw_n [1:0];
    int m_wbeat_n [1:0];
    int m_wlast_n [1:0];
    int first_b_cyc [1:0];
    int first_mwlast_cyc [1:0];
    int trace_aw_cyc [1:0];
    int trace_acc_at_aw [1:0];
    int trace_maw_cyc [1:0];
    int trace_mw_cyc [1:0];
    int trace_mb_cyc [1:0];
    int trace_b_offer_cyc [1:0];
    int trace_b_hs_cyc [1:0];
    bit trace_done [1:0];
    bit b_before_tgt [1:0];
    int link_up_cyc [1:0];
    int act_en_cyc [1:0];

    // Offer rule. A new beat is presented when VALID rises, including a
    // same-cycle handshake, or when VALID stays 1 across a handshake with
    // no gap. Cycles that hold VALID under READY=0 are the same offer.
    function automatic bit new_offer(input bit valid, input bit valid_d, input bit hs_d);
        new_offer = valid && (!valid_d || hs_d);
    endfunction

    logic [1:0] core_run;
    logic [1:0] mem_hold_b, mem_hold_r, mem_abandon, mem_tight;
    logic       rev_same_edge, rev_watch;
    logic       effect_en, mem_stall_arm, p5_cfg_on, p5_arm_wdt;
    logic [15:0] mem_w_stall_n;
    logic [31:0] p5_early_word, p5_wdt_thr;
    int          p5_sideband_nz;
    logic [1:0] rev_mgr_en, rev_mem_en, sw_d, rev_closed, rev_post_arm;
    int         rev_abd_cyc [1:0];
    int         gap_aw [1:0], gap_w [1:0], gap_ar [1:0];
    int         gap_b_hs [1:0], gap_r_hs [1:0], gap_b_off [1:0], gap_r_off [1:0];
    int         slverr_b [1:0], slverr_r [1:0];
    logic [1:0] lp_valid_d, lp_irdy_d, pl_trdy_d, pl_valid_d;
    logic [3:0] pl_state_d [1:0];
    logic [1:0] f_pre_lpv, f_pre_irdy, f_pre_trdy, f_pre_plv;
    logic [1:0] f_edge_lpv, f_edge_irdy, f_edge_trdy, f_edge_plv;
    logic [3:0] f_pre_st [1:0], f_edge_st [1:0];
    logic [1:0] chk_seen;
    logic [14:0] chk_vec [1:0];
    logic        chk_cap_dir [1:0];
    logic [2:0] wire_cmd;
    logic       wire_cmd_req, wire_cmd_done, hold_deliver;
    logic [1:0] wire_cmd_mask;
    logic [1:0] int_down;
    logic [1:0] sw_pin;
    logic [1:0] abd_mgr;
    bit         p4_mode = 1'b0;
    bit         seq_win = 1'b0;
    int         epoch_cyc = 0;
    initial begin
        core_run = 2'b11;
        mem_hold_b = '0;
        mem_hold_r = '0;
        mem_abandon = '0;
        rev_same_edge = 1'b0;
        rev_watch = 1'b0;
        rev_mgr_en = '0;
        rev_mem_en = '0;
        rev_closed = '0;
        chk_seen = '0;
        rev_abd_cyc[0] = 0;
        rev_abd_cyc[1] = 0;
        mem_tight = '0;
        wire_cmd = '0;
        wire_cmd_req = 1'b0;
        wire_cmd_mask = '0;
        hold_deliver = 1'b0;
        abd_mgr = '0;
        effect_en = 1'b0;
        mem_stall_arm = 1'b0;
        mem_w_stall_n = '0;
        p5_cfg_on = 1'b0;
        p5_arm_wdt = 1'b0;
        p5_early_word = '0;
        p5_wdt_thr = 32'h000C_3500;
        mon_b_pls = '0;
        mon_r_pls = '0;
        mon_bid[0] = '0;
        mon_bid[1] = '0;
        mon_rid[0] = '0;
        mon_rid[1] = '0;
        mon_eff_add[0] = 0;
        mon_eff_add[1] = 0;
    end

    // The wire ties these off. A nonzero sample would mean this run was
    // not the profile that leaves cancel and stallreq undriven.
    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) p5_sideband_nz <= 0;
        else if (|pl_cancel || |pl_stallreq)
            p5_sideband_nz <= p5_sideband_nz + 1;
    end

    int b_hist [1:0][4];
    int r_hist [1:0][4];
    int b_rise_n [1:0];
    int r_rise_n [1:0];
    int b_gapless [1:0];
    int r_gapless [1:0];
    int b_hold_n [1:0];
    int r_hold_n [1:0];
    int b_unstable [1:0];
    int r_unstable [1:0];
    logic b_hs_d [1:0];
    logic r_hs_d [1:0];
    logic [9:0] b_cap_id [1:0];
    logic [1:0] b_cap_resp [1:0];
    logic [9:0] r_cap_id [1:0];
    logic [DATA_W-1:0] r_cap_data [1:0];
    logic [1:0] r_cap_resp [1:0];
    logic r_cap_last [1:0];
    int mb_hist [1:0][4];
    int mr_hist [1:0][4];
    int mr_offer [1:0];
    int mr_rise [1:0];
    int mr_gapless [1:0];
    logic m_bvalid_d [1:0];
    logic m_rvalid_d [1:0];
    logic m_bhs_d [1:0];
    logic m_rhs_d [1:0];
    logic [1:0][1:0] m_bresp, m_rresp;
    int corr_n [1:0];
    logic [9:0] corr_id [1:0][0:SQ-1];
    logic [63:0] corr_addr [1:0][0:SQ-1];
    int corr_aw [1:0][0:SQ-1];
    int corr_b [1:0][0:SQ-1];
    int corr_mw [1:0][0:SQ-1];
    int corr_effect [1:0][0:SQ-1];
    logic [9:0] corr_bid [1:0][0:SQ-1];
    bit corr_b_done [1:0][0:SQ-1];
    bit corr_b_drop [1:0][0:SQ-1];
    bit corr_mw_done [1:0][0:SQ-1];
    int old_resp_after [1:0];
    int new_resp_after [1:0];
    int late_b [1:0];
    // Phase 6 checker probes. These are scoreboard inputs. They are not
    // DUT pins, and a catch here is not a DUT failure.
    logic [1:0]  mon_b_pls;
    logic [9:0]  mon_bid [1:0];
    logic [1:0]  mon_r_pls;
    logic [9:0]  mon_rid [1:0];
    int          mon_eff_add [1:0];
    int discard_mgr_b [1:0];
    int discard_mgr_r [1:0];
    int seq_b_hs [1:0];
    int seq_r_hs [1:0];
    int seq_b_offer [1:0];
    int pulse_b_hs [1:0];
    int pulse_r_hs [1:0];
    int pulse_b_offer [1:0];
    int pulse_cyc [1:0];
    logic pulse_bvalid [1:0];
    logic pulse_bready [1:0];
    logic [1:0] pulse_bresp [1:0];
    logic pulse_rvalid [1:0];
    logic pulse_rready [1:0];
    logic [1:0] pulse_rresp [1:0];
    logic [9:0] pulse_rid [1:0];
    logic pulse_rlast [1:0];
    logic [9:0] pulse_bid [1:0];
    bit pulse_seen [1:0];
    logic [1:0][31:0] tgt_bytes, tgt_disc_b, tgt_disc_r, tgt_bq, tgt_rq, tgt_effect, tgt_neffect;
    wire  [1:0] sw_edge;
    wire  [1:0] mem_abd_pin;
    assign sw_edge = {2{rev_same_edge}} & rev_mgr_en & sw_pin & ~sw_d;
    assign mem_abd_pin = mem_abandon | ({2{rev_same_edge}} & rev_mem_en & sw_pin);
    logic [1:0][31:0] wire_discard, wire_occ;

    logic [9:0]  wq_id   [1:0][0:SQ-1];
    logic [63:0] wq_addr [1:0][0:SQ-1];
    logic [7:0]  wq_len  [1:0][0:SQ-1];
    int          wq_n    [1:0];
    int          wq_rd   [1:0];
    int          w_beat  [1:0];

    logic [9:0]  rq_id   [1:0][0:SQ-1];
    logic [63:0] rq_addr [1:0][0:SQ-1];
    logic [7:0]  rq_len  [1:0][0:SQ-1];
    int          rq_n    [1:0];
    int          rq_rd   [1:0];
    int          r_beat  [1:0];

    // Issued on die s, consumed as a manager-port request on die 1-s.
    logic [63:0] xw_addr [1:0][0:SQ-1];
    logic [7:0]  xw_len  [1:0][0:SQ-1];
    int          xw_n [1:0], xw_rd [1:0], xw_beat [1:0];
    logic [63:0] xr_addr [1:0][0:SQ-1];
    int          xr_n [1:0], xr_rd [1:0];

    function automatic logic [7:0] exp_byte(input logic [63:0] addr, input int beat, input int i);
        exp_byte = addr[7:0] ^ addr[15:8] ^ beat[7:0] ^ i[7:0] ^ 8'h5A;
    endfunction

    function automatic logic [DATA_W-1:0] exp_beat(input logic [63:0] addr, input int beat);
        for (int i = 0; i < 64; i++)
            exp_beat[i*8 +: 8] = exp_byte(addr, beat, i);
    endfunction

    task automatic apb_xfer(input int d, input bit wr, input logic [31:0] addr,
                            input logic [31:0] wdata, output logic [31:0] rdata);
        int guard;
        @(negedge pclk);
        psel[d]     <= 1'b1;
        penable[d]  <= 1'b0;
        pwrite[d]   <= wr;
        paddr[d]    <= addr;
        pwdata[d]   <= wr ? wdata : '0;
        @(negedge pclk);
        penable[d]  <= 1'b1;
        guard = 0;
        forever begin
            @(posedge pclk);
            if (pready[d] === 1'b1) begin
                rdata = prdata[d];
                break;
            end
            guard++;
            if (guard > 1000) begin
                n_err++;
                $display("APB timeout die %0d addr %h", d, addr);
                break;
            end
        end
        @(negedge pclk);
        psel[d]    <= 1'b0;
        penable[d] <= 1'b0;
    endtask

    task automatic apb_write(input int d, input logic [31:0] addr, input logic [31:0] data);
        logic [31:0] unused;
        apb_xfer(d, 1'b1, addr, data, unused);
    endtask

    task automatic apb_read(input int d, input logic [31:0] addr, output logic [31:0] data);
        apb_xfer(d, 1'b0, addr, '0, data);
    endtask

    task automatic wait_clk(input int n);
        repeat (n) @(posedge clk);
    endtask

    task automatic s_write(input int d, input logic [9:0] id, input logic [63:0] addr,
                           input logic [7:0] len);
        int guard;
        @(negedge clk);
        s_awvalid[d] <= 1'b1;
        s_awid[d]    <= id;
        s_awaddr[d]  <= addr;
        s_awlen[d]   <= len;
        s_awsize[d]  <= 3'd6;
        s_awburst[d] <= 2'b01;
        s_awcache[d] <= 4'h0;
        guard = 0;
        do begin
            @(posedge clk);
            guard++;
            if (guard > (p4_mode ? 4000 : 30000)) begin
                n_err++;
                $display("AW timeout die %0d addr %h", d, addr);
                return;
            end
        end while (!(s_awvalid[d] && s_awready[d]));
        @(negedge clk);
        s_awvalid[d] <= 1'b0;
        begin
            int b;
            b = 0;
            while (b <= int'(len)) begin
                s_wvalid[d] <= 1'b1;
                s_wlast[d]  <= (b == int'(len));
                s_wstrb[d]  <= '1;
                s_wdata[d]  <= exp_beat(addr, b);
                guard = 0;
                do begin
                    @(posedge clk);
                    guard++;
                    if (guard > (p4_mode ? 4000 : 30000)) begin
                        n_err++;
                        $display("W timeout die %0d", d);
                        return;
                    end
                end while (!(s_wvalid[d] && s_wready[d]));
                @(negedge clk);
                b++;
            end
        end
        s_wvalid[d] <= 1'b0;
        s_wlast[d]  <= 1'b0;
    endtask

    task automatic s_read(input int d, input logic [9:0] id, input logic [63:0] addr,
                          input logic [7:0] len);
        int guard;
        @(negedge clk);
        s_arvalid[d] <= 1'b1;
        s_arid[d]    <= id;
        s_araddr[d]  <= addr;
        s_arlen[d]   <= len;
        s_arsize[d]  <= 3'd6;
        guard = 0;
        do begin
            @(posedge clk);
            guard++;
            if (guard > (p4_mode ? 4000 : 30000)) begin
                n_err++;
                $display("AR timeout die %0d", d);
                return;
            end
        end while (!(s_arvalid[d] && s_arready[d]));
        @(negedge clk);
        s_arvalid[d] <= 1'b0;
    endtask

    task automatic wait_b(input int d, input int need);
        int guard;
        guard = 0;
        while (s_b_n[d] < need) begin
            @(posedge clk);
            guard++;
            if (guard > (p4_mode ? 4000 : 80000)) begin
                n_err++;
                $display("B wait timeout die %0d have %0d need %0d", d, s_b_n[d], need);
                return;
            end
        end
    endtask

    task automatic wait_rlast(input int d, input int need);
        int guard;
        guard = 0;
        while (s_rlast_n[d] < need) begin
            @(posedge clk);
            guard++;
            if (guard > (p4_mode ? 4000 : 80000)) begin
                n_err++;
                $display("R wait timeout die %0d have %0d need %0d", d, s_rlast_n[d], need);
                return;
            end
        end
    endtask

    task automatic wait_tgt_wlast(input int src, input int need);
        int dst;
        int guard;
        dst = 1 - src;
        guard = 0;
        while (tgt_wlast[dst] < need) begin
            @(posedge clk);
            guard++;
            if (guard > (p4_mode ? 4000 : 80000)) begin
                n_err++;
                $display("target WLAST timeout src %0d have %0d need %0d", src, tgt_wlast[dst], need);
                return;
            end
        end
    endtask

    task automatic activate_die(input int d, input bit initiator, input bit early);
        logic [31:0] rd;
        int guard;
        if (early) begin
            // early_bresp_en is bit 0. early_always_en / write_resp_always_en is bit 15.
            // wdt_en (bit 16) stays 0.
            apb_write(d, 32'h0028, 32'h0000_8001);
            wait_clk(40);
            apb_read(d, 32'h0028, rd);
            if (rd[0] !== 1'b1 || rd[15] !== 1'b1) begin
                n_err++;
                $display("early register readback die %0d = %h", d, rd);
            end
        end
        if (initiator) begin
            apb_write(d, 32'h0008, 32'h0000_0001);
        end else begin
            guard = 0;
            forever begin
                @(posedge pclk);
                guard++;
                if (int_act[d] === 1'b1) break;
                if (guard > 20000) begin
                    n_err++;
                    $display("INT_ACTIVATE_START timeout die %0d", d);
                    return;
                end
            end
            apb_read(d, 32'h0008, rd);
            apb_write(d, 32'h0008, (rd | 32'h1) & ~32'h100);
        end
        guard = 0;
        forever begin
            apb_read(d, 32'h0008, rd);
            if (rd[2] === 1'b1) begin
                act_en_cyc[d] = cyc;
                // Clear INT_ACTIVATE_START (w1c, bit 8) without setting activate_start.
                apb_write(d, 32'h0008, (rd & ~32'h1) | 32'h100);
                return;
            end
            guard++;
            if (guard > 400) begin
                n_err++;
                $display("ENABLED timeout die %0d AOU_INIT=%h fsm=%h link=%b",
                         d, rd, fdi_fsm[d], link_up_pin[d]);
                return;
            end
        end
    endtask

    // ---------------------------------------------------------------------
    // Two bridges
    // ---------------------------------------------------------------------
    generate
        for (genvar d = 0; d < 2; d++) begin : g_die
            logic [0:0][9:0]  s_awid_c, s_arid_c, s_bid_c, s_rid_c;
            logic [0:0][9:0]  m_awid_c, m_arid_c, m_bid_c, m_rid_c;
            logic [0:0][63:0] s_awaddr_c, s_araddr_c, m_awaddr_c, m_araddr_c;
            logic [0:0][7:0]  s_awlen_c, s_arlen_c, m_awlen_c, m_arlen_c;
            logic [0:0][2:0]  s_awsize_c, s_arsize_c, m_awsize_c, m_arsize_c;
            logic [0:0][1:0]  s_awburst_c, m_awburst_c, s_arburst_c, m_arburst_c;
            logic [0:0]       s_awlock_c, s_arlock_c, m_awlock_c, m_arlock_c;
            logic [0:0][3:0]  s_awcache_c, s_arcache_c, m_awcache_c, m_arcache_c;
            logic [0:0][2:0]  s_awprot_c, s_arprot_c, m_awprot_c, m_arprot_c;
            logic [0:0][3:0]  s_awqos_c, s_arqos_c, m_awqos_c, m_arqos_c;
            logic [0:0][15:0] s_awuser_c, s_aruser_c, s_wuser_c, m_awuser_c, m_aruser_c;
            logic [0:0][15:0] s_buser_c, s_ruser_c, m_buser_c, m_ruser_c, m_wuser_c;
            logic [0:0]       s_awvalid_c, s_awready_c, s_wvalid_c, s_wready_c, s_wlast_c;
            logic [0:0]       s_bvalid_c, s_bready_c, s_arvalid_c, s_arready_c;
            logic [0:0]       s_rvalid_c, s_rready_c, s_rlast_c;
            logic [0:0][1:0]  s_bresp_c, s_rresp_c, m_bresp_c, m_rresp_c;
            logic [0:0][DATA_W-1:0] s_wdata_c, s_rdata_c, m_wdata_c, m_rdata_c;
            logic [0:0][STRB_W-1:0] s_wstrb_c, m_wstrb_c;
            logic [0:0]       m_awvalid_c, m_awready_c, m_wvalid_c, m_wready_c, m_wlast_c;
            logic [0:0]       m_bvalid_c, m_bready_c, m_arvalid_c, m_arready_c;
            logic [0:0]       m_rvalid_c, m_rready_c, m_rlast_c;
            logic [15:0]      viol_cnt;
            logic [14:0]      viol, enabled;
            logic             vtrig;
            logic             cap_v, cap_dir;
            logic [3:0]       cap_code;
            logic [31:0]      cap_seq, lp_seq, pl_seq;
            logic [5:0]       cap_gidx;
            logic [39:0]      cap_g;
            logic [1:0]       xviol;
            logic             xtrig;
            logic [15:0]      xcnt;
            logic             xcap;
            logic             xcode, xdie;
            logic [1:0]       xchk_st, xobs_st, xcompared;
            logic [31:0]      xseq;
            logic [31:0]      mem_aw, mem_wlast, mem_ar, mem_rlast, mem_b;

            assign s_awid_c[0]    = s_awid[d];
            assign s_awaddr_c[0]  = s_awaddr[d];
            assign s_awlen_c[0]   = s_awlen[d];
            assign s_awsize_c[0]  = s_awsize[d];
            assign s_awburst_c[0] = s_awburst[d];
            assign s_awlock_c[0]  = 1'b0;
            assign s_awcache_c[0] = s_awcache[d];
            assign s_awprot_c[0]  = '0;
            assign s_awqos_c[0]   = '0;
            assign s_awuser_c[0]  = '0;
            assign s_awvalid_c[0] = s_awvalid[d];
            assign s_awready[d]   = s_awready_c[0];
            assign s_wdata_c[0]   = s_wdata[d];
            assign s_wstrb_c[0]   = s_wstrb[d];
            assign s_wlast_c[0]   = s_wlast[d];
            assign s_wuser_c[0]   = '0;
            assign s_wvalid_c[0]  = s_wvalid[d];
            assign s_wready[d]    = s_wready_c[0];
            assign s_bid[d]       = s_bid_c[0];
            assign s_bresp[d]     = s_bresp_c[0];
            assign s_bvalid[d]    = s_bvalid_c[0];
            assign s_bready_c[0]  = s_bready[d];
            assign s_arid_c[0]    = s_arid[d];
            assign s_araddr_c[0]  = s_araddr[d];
            assign s_arlen_c[0]   = s_arlen[d];
            assign s_arsize_c[0]  = s_arsize[d];
            assign s_arburst_c[0] = 2'b01;
            assign s_arlock_c[0]  = 1'b0;
            assign s_arcache_c[0] = '0;
            assign s_arprot_c[0]  = '0;
            assign s_arqos_c[0]   = '0;
            assign s_aruser_c[0]  = '0;
            assign s_arvalid_c[0] = s_arvalid[d];
            assign s_arready[d]   = s_arready_c[0];
            assign s_rid[d]       = s_rid_c[0];
            assign s_rdata[d]     = s_rdata_c[0];
            assign s_rresp[d]     = s_rresp_c[0];
            assign s_rlast[d]     = s_rlast_c[0];
            assign s_rvalid[d]    = s_rvalid_c[0];
            assign s_rready_c[0]  = s_rready[d];

            assign m_awid[d]      = m_awid_c[0];
            assign m_awaddr[d]    = m_awaddr_c[0];
            assign m_awlen[d]     = m_awlen_c[0];
            assign m_awvalid[d]   = m_awvalid_c[0];
            assign m_awready_c[0] = m_awready[d];
            assign m_wdata[d]     = m_wdata_c[0];
            assign m_wstrb[d]     = m_wstrb_c[0];
            assign m_wlast[d]     = m_wlast_c[0];
            assign m_wvalid[d]    = m_wvalid_c[0];
            assign m_wready_c[0]  = m_wready[d];
            assign m_wuser_c[0]   = '0;
            assign m_buser_c[0]   = '0;
            assign m_ruser_c[0]   = '0;
            assign m_bid_c[0]     = m_bid[d];
            assign m_bvalid_c[0]  = m_bvalid[d];
            assign m_bready[d]    = m_bready_c[0];
            assign m_arid[d]      = m_arid_c[0];
            assign m_araddr[d]    = m_araddr_c[0];
            assign m_arlen[d]     = m_arlen_c[0];
            assign m_arvalid[d]   = m_arvalid_c[0];
            assign m_arready_c[0] = m_arready[d];
            assign m_rid_c[0]     = m_rid[d];
            assign m_rdata_c[0]   = m_rdata[d];
            assign m_rlast_c[0]   = m_rlast[d];
            assign m_rvalid_c[0]  = m_rvalid[d];
            assign m_rready[d]    = m_rready_c[0];

            assign tgt_aw[d]    = mem_aw;
            assign tgt_wlast[d] = mem_wlast;
            assign tgt_ar[d]    = mem_ar;
            assign tgt_rlast[d] = mem_rlast;
            assign tgt_b[d]     = mem_b;
            assign chk_viol[d]  = viol_cnt;
            assign chk_vec[d]    = viol;
            assign chk_cap_dir[d] = cap_dir;
            assign chk_trig[d]  = vtrig;
            assign chk_class[d] = enabled;
            assign chk_lp_flit[d] = lp_seq;
            assign chk_pl_flit[d] = pl_seq;
            assign chk_code[d]  = {4'b0, cap_code};

            AOU_TOP #(
                .RP_COUNT  (1),
                .FDI_CONFIG(1),
                .RP0_AXI_DATA_WD(512),
                .RP1_AXI_DATA_WD(512),
                .RP2_AXI_DATA_WD(512),
                .RP3_AXI_DATA_WD(512)
            ) u_dut (
                .I_CLK(clk), .I_RESETN(por_n & core_run[d]), .I_PCLK(pclk), .I_PRESETN(prst_n),
                .I_AOU_APB_SI0_PSEL(psel[d]), .I_AOU_APB_SI0_PENABLE(penable[d]),
                .I_AOU_APB_SI0_PADDR(paddr[d]), .I_AOU_APB_SI0_PWRITE(pwrite[d]),
                .I_AOU_APB_SI0_PWDATA(pwdata[d]),
                .O_AOU_APB_SI0_PRDATA(prdata[d]), .O_AOU_APB_SI0_PREADY(pready[d]),
                .O_AOU_APB_SI0_PSLVERR(pslverr[d]),
                .O_AOU_RX_AXI_M_ARID(m_arid_c), .O_AOU_RX_AXI_M_ARADDR(m_araddr_c),
                .O_AOU_RX_AXI_M_ARLEN(m_arlen_c), .O_AOU_RX_AXI_M_ARSIZE(m_arsize_c),
                .O_AOU_RX_AXI_M_ARBURST(m_arburst_c), .O_AOU_RX_AXI_M_ARLOCK(m_arlock_c),
                .O_AOU_RX_AXI_M_ARCACHE(m_arcache_c), .O_AOU_RX_AXI_M_ARPROT(m_arprot_c),
                .O_AOU_RX_AXI_M_ARQOS(m_arqos_c), .O_AOU_RX_AXI_M_ARUSER(m_aruser_c),
                .O_AOU_RX_AXI_M_ARVALID(m_arvalid_c), .I_AOU_RX_AXI_M_ARREADY(m_arready_c),
                .I_AOU_TX_AXI_M_RID(m_rid_c), .I_AOU_TX_AXI_M_RDATA(m_rdata_c),
                .I_AOU_TX_AXI_M_RRESP(m_rresp_c), .I_AOU_TX_AXI_M_RLAST(m_rlast_c),
                .I_AOU_TX_AXI_M_RUSER(m_ruser_c), .I_AOU_TX_AXI_M_RVALID(m_rvalid_c),
                .O_AOU_TX_AXI_M_RREADY(m_rready_c),
                .O_AOU_RX_AXI_M_AWID(m_awid_c), .O_AOU_RX_AXI_M_AWADDR(m_awaddr_c),
                .O_AOU_RX_AXI_M_AWLEN(m_awlen_c), .O_AOU_RX_AXI_M_AWSIZE(m_awsize_c),
                .O_AOU_RX_AXI_M_AWBURST(m_awburst_c), .O_AOU_RX_AXI_M_AWLOCK(m_awlock_c),
                .O_AOU_RX_AXI_M_AWCACHE(m_awcache_c), .O_AOU_RX_AXI_M_AWPROT(m_awprot_c),
                .O_AOU_RX_AXI_M_AWQOS(m_awqos_c), .O_AOU_RX_AXI_M_AWUSER(m_awuser_c),
                .O_AOU_RX_AXI_M_AWVALID(m_awvalid_c), .I_AOU_RX_AXI_M_AWREADY(m_awready_c),
                .O_AOU_RX_AXI_M_WDATA(m_wdata_c), .O_AOU_RX_AXI_M_WSTRB(m_wstrb_c),
                .O_AOU_RX_AXI_M_WLAST(m_wlast_c), .O_AOU_RX_AXI_M_WUSER(m_wuser_c),
                .O_AOU_RX_AXI_M_WVALID(m_wvalid_c), .I_AOU_RX_AXI_M_WREADY(m_wready_c),
                .I_AOU_TX_AXI_M_BID(m_bid_c), .I_AOU_TX_AXI_M_BRESP(m_bresp_c),
                .I_AOU_TX_AXI_M_BUSER(m_buser_c), .I_AOU_TX_AXI_M_BVALID(m_bvalid_c),
                .O_AOU_TX_AXI_M_BREADY(m_bready_c),
                .I_AOU_TX_AXI_S_ARID(s_arid_c), .I_AOU_TX_AXI_S_ARADDR(s_araddr_c),
                .I_AOU_TX_AXI_S_ARLEN(s_arlen_c), .I_AOU_TX_AXI_S_ARSIZE(s_arsize_c),
                .I_AOU_TX_AXI_S_ARBURST(s_arburst_c), .I_AOU_TX_AXI_S_ARLOCK(s_arlock_c),
                .I_AOU_TX_AXI_S_ARCACHE(s_arcache_c), .I_AOU_TX_AXI_S_ARPROT(s_arprot_c),
                .I_AOU_TX_AXI_S_ARQOS(s_arqos_c), .I_AOU_TX_AXI_S_ARUSER(s_aruser_c),
                .I_AOU_TX_AXI_S_ARVALID(s_arvalid_c), .O_AOU_TX_AXI_S_ARREADY(s_arready_c),
                .O_AOU_RX_AXI_S_RID(s_rid_c), .O_AOU_RX_AXI_S_RDATA(s_rdata_c),
                .O_AOU_RX_AXI_S_RRESP(s_rresp_c), .O_AOU_RX_AXI_S_RLAST(s_rlast_c),
                .O_AOU_RX_AXI_S_RUSER(s_ruser_c), .O_AOU_RX_AXI_S_RVALID(s_rvalid_c),
                .I_AOU_RX_AXI_S_RREADY(s_rready_c),
                .I_AOU_TX_AXI_S_AWID(s_awid_c), .I_AOU_TX_AXI_S_AWADDR(s_awaddr_c),
                .I_AOU_TX_AXI_S_AWLEN(s_awlen_c), .I_AOU_TX_AXI_S_AWSIZE(s_awsize_c),
                .I_AOU_TX_AXI_S_AWBURST(s_awburst_c), .I_AOU_TX_AXI_S_AWLOCK(s_awlock_c),
                .I_AOU_TX_AXI_S_AWCACHE(s_awcache_c), .I_AOU_TX_AXI_S_AWPROT(s_awprot_c),
                .I_AOU_TX_AXI_S_AWQOS(s_awqos_c), .I_AOU_TX_AXI_S_AWUSER(s_awuser_c),
                .I_AOU_TX_AXI_S_AWVALID(s_awvalid_c), .O_AOU_TX_AXI_S_AWREADY(s_awready_c),
                .I_AOU_TX_AXI_S_WDATA(s_wdata_c), .I_AOU_TX_AXI_S_WSTRB(s_wstrb_c),
                .I_AOU_TX_AXI_S_WLAST(s_wlast_c), .I_AOU_TX_AXI_S_WUSER(s_wuser_c),
                .I_AOU_TX_AXI_S_WVALID(s_wvalid_c), .O_AOU_TX_AXI_S_WREADY(s_wready_c),
                .O_AOU_RX_AXI_S_BID(s_bid_c), .O_AOU_RX_AXI_S_BRESP(s_bresp_c),
                .O_AOU_RX_AXI_S_BUSER(s_buser_c), .O_AOU_RX_AXI_S_BVALID(s_bvalid_c),
                .I_AOU_RX_AXI_S_BREADY(s_bready_c),
                .I_FDI_PL_0_VALID(pl_valid[d]), .I_FDI_PL_0_DATA(pl_data[d]),
                .I_FDI_PL_0_FLIT_CANCEL(pl_cancel[d]), .I_FDI_PL_0_TRDY(pl_trdy[d]),
                .I_FDI_PL_0_STALLREQ(pl_stallreq[d]), .I_FDI_PL_0_STATE_STS(pl_state_sts[d]),
                .O_FDI_LP_0_DATA(lp_data[d]), .O_FDI_LP_0_VALID(lp_valid[d]),
                .O_FDI_LP_0_IRDY(lp_irdy[d]), .O_FDI_LP_0_STALLACK(lp_stallack[d]),
                .I_PL_INBAND_PRES(pl_inband[d]), .I_PL_CLK_REQ(pl_clk_req[d]),
                .I_PL_WAKE_ACK(pl_wake_ack[d]), .I_PL_RX_ACTIVE_REQ(pl_rx_req[d]),
                .O_LP_STATE_REQ(lp_state_req[d]), .O_LP_WAKE_REQ(lp_wake_req[d]),
                .O_LP_CLK_ACK(lp_clk_ack[d]), .O_LP_RX_ACTIVE_STS(lp_rx_active_sts[d]),
                .O_LP_LINKERROR(lp_linkerror[d]),
                .I_SW_ACTIVATE_START(1'b0), .I_SW_LINKERROR_INJECT(1'b0),
                .O_FDI_FSM_STATE(fdi_fsm[d]), .O_FDI_LINK_UP(link_up_pin[d]),
                .INT_REQ_LINKRESET(), .INT_SI0_ID_MISMATCH(), .INT_MI0_ID_MISMATCH(),
                .INT_EARLY_RESP_ERR(int_early[d]), .INT_EARLY_WDT_ERR(int_wdt[d]),
                .INT_ACTIVATE_START(int_act[d]), .INT_DEACTIVATE_START(),
                .INT_FDI_LINK_DOWN(int_down[d]),
                .TIEL_DFT_MODESCAN(1'b0)
            );

            assign act_en_pin[d]  = u_dut.w_aou_activate_st_enabled;
            assign act_dis_pin[d] = u_dut.w_aou_activate_st_disabled;
            assign sw_pin[d] = u_dut.w_sw_reset;
            assign m_bresp[d] = m_bresp_c[0];
            assign m_rresp[d] = m_rresp_c[0];

            oca_pair_mem #(.RESP_LAT(32), .DATA_W(DATA_W)) u_mem (
                .clk(clk), .rst_n(por_n),
                .stall_arm((scn == "bp_w") || mem_stall_arm),
                .aw_stall(16'd0), .w_stall(scn == "bp_w" ? 16'd40 : mem_w_stall_n), .ar_stall(16'd0),
                .hold_b(mem_hold_b[d]), .hold_r(mem_hold_r[d]),
                .abandon(mem_abd_pin[d]), .tight_r(mem_tight[d]),
                .effect_en(effect_en),
                .awid(m_awid_c[0]), .awaddr(m_awaddr_c[0]), .awlen(m_awlen_c[0]),
                .awsize(m_awsize_c[0]), .awburst(m_awburst_c[0]),
                .awvalid(m_awvalid_c[0]), .awready(m_awready[d]),
                .wdata(m_wdata_c[0]), .wstrb(m_wstrb_c[0]), .wlast(m_wlast_c[0]),
                .wvalid(m_wvalid_c[0]), .wready(m_wready[d]),
                .bid(m_bid[d]), .bresp(m_bresp_c[0]), .bvalid(m_bvalid[d]), .bready(m_bready_c[0]),
                .arid(m_arid_c[0]), .araddr(m_araddr_c[0]), .arlen(m_arlen_c[0]),
                .arsize(m_arsize_c[0]), .arvalid(m_arvalid_c[0]), .arready(m_arready[d]),
                .rid(m_rid[d]), .rdata(m_rdata[d]), .rresp(m_rresp_c[0]), .rlast(m_rlast[d]),
                .rvalid(m_rvalid[d]), .rready(m_rready_c[0]),
                .n_aw(mem_aw), .n_wlast(mem_wlast), .n_ar(mem_ar),
                .n_rlast(mem_rlast), .n_b(mem_b),
                .n_bytes(tgt_bytes[d]), .n_discard_b(tgt_disc_b[d]),
                .n_discard_r(tgt_disc_r[d]), .n_b_queued(tgt_bq[d]),
                .n_r_queued(tgt_rq[d]),
                .last_effect_cyc(tgt_effect[d]),
                .n_effect(tgt_neffect[d])
            );

            AOU_FDI_CHECKER #(
                .FDI_IF_BYTES(64),
                .RP_COUNT(1),
                .FDID(0)
            ) u_chk (
                .I_CLK(clk), .I_RESETN(por_n & core_run[d]),
                .I_LINK_RESET(pl_state_sts[d] == 4'h0),
                .I_LP_VALID(lp_valid[d]), .I_LP_IRDY(lp_irdy[d]),
                .I_LP_DATA(lp_data[d]), .I_PL_TRDY(pl_trdy[d]),
                .I_PL_VALID(pl_valid[d]), .I_PL_DATA(pl_data[d]),
                .I_PL_FLIT_CANCEL(pl_cancel[d]),
                .I_CFG_RP_DEST_RP({2'd3, 2'd2, 2'd1, 2'd0}),
                .I_LP_ACT_ST_DISABLED(act_dis_pin[d]),
                .I_LP_ACT_ST_ENABLED(act_en_pin[d]),
                .I_PL_ACT_ST_DISABLED(1'b0),
                .I_PL_ACT_ST_ENABLED(1'b0),
                .O_VIOLATION(viol), .O_VIOLATION_TRIGGER(vtrig), .O_VIOLATION_CNT(viol_cnt),
                .O_CAPTURE_VALID(cap_v), .O_CAPTURE_CODE(cap_code), .O_CAPTURE_DIR(cap_dir),
                .O_CAPTURE_FLIT_SEQ(cap_seq), .O_CAPTURE_GRANULE_IDX(cap_gidx),
                .O_CAPTURE_GRANULE(cap_g), .O_CHECK_ENABLED(enabled),
                .O_LP_FLIT_SEQ(lp_seq), .O_PL_FLIT_SEQ(pl_seq),
                .O_XCHK_VIOLATION(xviol), .O_XCHK_TRIGGER(xtrig), .O_XCHK_CNT(xcnt),
                .O_XCHK_CAPTURE_VALID(xcap), .O_XCHK_CAPTURE_CODE(xcode),
                .O_XCHK_CAPTURE_DIE(xdie), .O_XCHK_CAPTURE_CHK_ST(xchk_st),
                .O_XCHK_CAPTURE_OBS_ST(xobs_st), .O_XCHK_CAPTURE_FLIT_SEQ(xseq),
                .O_XCHK_COMPARED(xcompared), .I_ERR_CLEAR(1'b0)
            );
        end
    endgenerate

    oca_fdi_wire #(.DATA_W(DATA_W), .LAT(2), .DEPTH(16)) u_wire (
        .clk(clk), .rst_n(por_n), .force_trdy_low(force_trdy_low),
        .cmd(wire_cmd), .cmd_req(wire_cmd_req), .cmd_mask(wire_cmd_mask),
        .hold_deliver(hold_deliver), .cmd_done(wire_cmd_done),
        .n_discard(wire_discard), .occupancy(wire_occ),
        .lp_state_req(lp_state_req), .lp_wake_req(lp_wake_req), .lp_clk_ack(lp_clk_ack),
        .lp_rx_active_sts(lp_rx_active_sts), .lp_linkerror(lp_linkerror),
        .lp_valid(lp_valid), .lp_irdy(lp_irdy), .lp_stallack(lp_stallack), .lp_data(lp_data),
        .pl_state_sts(pl_state_sts), .pl_inband_pres(pl_inband), .pl_clk_req(pl_clk_req),
        .pl_wake_ack(pl_wake_ack), .pl_rx_active_req(pl_rx_req),
        .pl_valid(pl_valid), .pl_data(pl_data), .pl_trdy(pl_trdy),
        .pl_stallreq(pl_stallreq), .pl_flit_cancel(pl_cancel),
        .link_up(wire_up), .bringup_err(wire_err),
        .n_accept(n_accept), .n_deliver(n_deliver), .n_trdy_block(n_trdy_block),
        .max_occupancy(max_occ), .fsm_state(wire_fsm)
    );

    // ---------------------------------------------------------------------
    // Scoreboard. Pointers are testbench state. AXI ID is the only key.
    // ---------------------------------------------------------------------
    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            max_ost <= 0;
            n_err_aw <= 0;
            for (int d = 0; d < 2; d++) begin
                s_aw_n[d] <= 0; s_wbeat_n[d] <= 0; s_wlast_n[d] <= 0;
                s_b_n[d] <= 0; s_b_okay[d] <= 0; s_b_offer[d] <= 0;
                s_r_offer[d] <= 0;
                s_bvalid_d[d] <= 1'b0; s_rvalid_d[d] <= 1'b0;
                b_hs_d[d] <= 1'b0; r_hs_d[d] <= 1'b0;
                b_rise_n[d] <= 0; r_rise_n[d] <= 0;
                b_gapless[d] <= 0; r_gapless[d] <= 0;
                b_hold_n[d] <= 0; r_hold_n[d] <= 0;
                b_unstable[d] <= 0; r_unstable[d] <= 0;
                for (int c = 0; c < 4; c++) b_hist[d][c] <= 0;
                wq_n[d] <= 0; wq_rd[d] <= 0; w_beat[d] <= 0;
                first_b_cyc[d] <= -1;
                trace_aw_cyc[d] <= -1; trace_acc_at_aw[d] <= 0;
                trace_b_hs_cyc[d] <= -1; trace_b_offer_cyc[d] <= -1;
                trace_done[d] <= 0;
                b_before_tgt[d] <= 0;
                link_up_cyc[d] <= -1;
            end
        end else begin
            ost_now = 0;
            for (int d = 0; d < 2; d++) begin
                if (link_up_pin[d] && link_up_cyc[d] < 0) link_up_cyc[d] <= cyc;
                // new_offer counts a rising VALID and a beat presented on the
                // cycle after a handshake with VALID still 1. A held VALID is
                // not another offer. Rising-only is kept so a gapless beat is
                // visible as offer > rise.
                if (new_offer(s_bvalid[d], s_bvalid_d[d], b_hs_d[d])) begin
                    s_b_offer[d] <= s_b_offer[d] + 1;
                    b_cap_id[d] <= s_bid[d];
                    b_cap_resp[d] <= s_bresp[d];
                    if (seq_win) seq_b_offer[d] <= seq_b_offer[d] + 1;
                    if (sw_pin[d]) pulse_b_offer[d] <= pulse_b_offer[d] + 1;
                end else if (s_bvalid[d] && !s_bready[d]) begin
                    b_hold_n[d] <= b_hold_n[d] + 1;
                    if (s_bid[d] !== b_cap_id[d] || s_bresp[d] !== b_cap_resp[d])
                        b_unstable[d] <= b_unstable[d] + 1;
                end
                if (s_bvalid[d] && !s_bvalid_d[d]) b_rise_n[d] <= b_rise_n[d] + 1;
                if (s_bvalid[d] && s_bvalid_d[d] && b_hs_d[d]) b_gapless[d] <= b_gapless[d] + 1;
                if (new_offer(s_rvalid[d], s_rvalid_d[d], r_hs_d[d])) begin
                    s_r_offer[d] <= s_r_offer[d] + 1;
                    r_cap_id[d] <= s_rid[d];
                    r_cap_data[d] <= s_rdata[d];
                    r_cap_resp[d] <= s_rresp[d];
                    r_cap_last[d] <= s_rlast[d];
                end else if (s_rvalid[d] && !s_rready[d]) begin
                    r_hold_n[d] <= r_hold_n[d] + 1;
                    if (s_rid[d] !== r_cap_id[d] || s_rdata[d] !== r_cap_data[d] ||
                        s_rresp[d] !== r_cap_resp[d] || s_rlast[d] !== r_cap_last[d])
                        r_unstable[d] <= r_unstable[d] + 1;
                end
                if (s_rvalid[d] && !s_rvalid_d[d]) r_rise_n[d] <= r_rise_n[d] + 1;
                if (s_rvalid[d] && s_rvalid_d[d] && r_hs_d[d]) r_gapless[d] <= r_gapless[d] + 1;
                b_hs_d[d] <= s_bvalid[d] && s_bready[d];
                r_hs_d[d] <= s_rvalid[d] && s_rready[d];
                s_bvalid_d[d] <= s_bvalid[d];
                s_rvalid_d[d] <= s_rvalid[d];
                lp_valid_d[d] <= lp_valid[d];
                lp_irdy_d[d] <= lp_irdy[d];
                pl_trdy_d[d] <= pl_trdy[d];
                pl_valid_d[d] <= pl_valid[d];
                pl_state_d[d] <= pl_state_sts[d];
                sw_d[d] <= sw_pin[d];
                if (rev_post_arm[d]) begin
                    if (rev_watch)
                        $display("REV_FDI die=%0d pre lpv=%b irdy=%b trdy=%b plv=%b st=%h acc=%b edge lpv=%b irdy=%b trdy=%b plv=%b st=%h acc=%b post lpv=%b irdy=%b trdy=%b plv=%b st=%h acc=%b edge_cyc=%0d post_cyc=%0d",
                                 d, f_pre_lpv[d], f_pre_irdy[d], f_pre_trdy[d], f_pre_plv[d], f_pre_st[d],
                                 f_pre_lpv[d] && f_pre_irdy[d] && f_pre_trdy[d],
                                 f_edge_lpv[d], f_edge_irdy[d], f_edge_trdy[d], f_edge_plv[d], f_edge_st[d],
                                 f_edge_lpv[d] && f_edge_irdy[d] && f_edge_trdy[d],
                                 lp_valid[d], lp_irdy[d], pl_trdy[d], pl_valid[d], pl_state_sts[d],
                                 lp_valid[d] && lp_irdy[d] && pl_trdy[d],
                                 pulse_cyc[d], cyc);
                    rev_post_arm[d] <= 1'b0;
                end
                if (sw_pin[d] && !pulse_seen[d]) begin
                    pulse_seen[d] <= 1'b1;
                    pulse_cyc[d] <= cyc;
                    f_pre_lpv[d] <= lp_valid_d[d];
                    f_pre_irdy[d] <= lp_irdy_d[d];
                    f_pre_trdy[d] <= pl_trdy_d[d];
                    f_pre_plv[d] <= pl_valid_d[d];
                    f_pre_st[d] <= pl_state_d[d];
                    f_edge_lpv[d] <= lp_valid[d];
                    f_edge_irdy[d] <= lp_irdy[d];
                    f_edge_trdy[d] <= pl_trdy[d];
                    f_edge_plv[d] <= pl_valid[d];
                    f_edge_st[d] <= pl_state_sts[d];
                    rev_post_arm[d] <= 1'b1;
                    pulse_bvalid[d] <= s_bvalid[d];
                    pulse_bready[d] <= s_bready[d];
                    pulse_bresp[d] <= s_bresp[d];
                    pulse_bid[d] <= s_bid[d];
                    pulse_rvalid[d] <= s_rvalid[d];
                    pulse_rready[d] <= s_rready[d];
                    pulse_rresp[d] <= s_rresp[d];
                    pulse_rid[d] <= s_rid[d];
                    pulse_rlast[d] <= s_rlast[d];
                end
                if (abd_mgr[d] || sw_edge[d]) begin
                    wq_n[d] <= 0;
                    wq_rd[d] <= 0;
                    w_beat[d] <= 0;
                end else if (s_awvalid[d] && s_awready[d]) begin
                    if (wq_n[d] >= SQ) n_err_aw <= n_err_aw + 1;
                    else begin
                        wq_id[d][(wq_rd[d] + wq_n[d]) % SQ]   <= s_awid[d];
                        wq_addr[d][(wq_rd[d] + wq_n[d]) % SQ] <= s_awaddr[d];
                        wq_len[d][(wq_rd[d] + wq_n[d]) % SQ]  <= s_awlen[d];
                        wq_n[d] <= wq_n[d] + 1;
                    end
                    s_aw_n[d] <= s_aw_n[d] + 1;
                    if (trace_aw_cyc[d] < 0) begin
                        trace_aw_cyc[d]   <= cyc;
                        trace_acc_at_aw[d] <= n_accept[d];
                    end
                end
                if (!abd_mgr[d] && s_wvalid[d] && s_wready[d] && wq_n[d] > 0) begin
                    if (s_wdata[d] !== exp_beat(wq_addr[d][wq_rd[d]], w_beat[d])) begin
                        n_err_aw <= n_err_aw + 1;
                        $display("S W data mismatch die %0d beat %0d", d, w_beat[d]);
                    end
                    if ((w_beat[d] == int'(wq_len[d][wq_rd[d]])) != s_wlast[d]) begin
                        n_err_aw <= n_err_aw + 1;
                        $display("S WLAST mismatch die %0d", d);
                    end
                    s_wbeat_n[d] <= s_wbeat_n[d] + 1;
                    if (s_wlast[d]) begin
                        s_wlast_n[d] <= s_wlast_n[d] + 1;
                        wq_rd[d] <= (wq_rd[d] + 1) % SQ;
                        wq_n[d]  <= wq_n[d] - 1;
                        w_beat[d] <= 0;
                    end else w_beat[d] <= w_beat[d] + 1;
                end
                if (s_bvalid[d] && s_bready[d]) begin
                    s_b_n[d] <= s_b_n[d] + 1;
                    b_hist[d][s_bresp[d]] <= b_hist[d][s_bresp[d]] + 1;
                    if (seq_win) seq_b_hs[d] <= seq_b_hs[d] + 1;
                    if (sw_pin[d]) pulse_b_hs[d] <= pulse_b_hs[d] + 1;
                    if (s_bresp[d] == 2'b10) slverr_b[d] <= slverr_b[d] + 1;
                    if (s_bresp[d] == 2'b00) s_b_okay[d] <= s_b_okay[d] + 1;
                    else if (!p4_mode) begin
                        n_err_aw <= n_err_aw + 1;
                        $display("S BRESP die %0d = %0h", d, s_bresp[d]);
                    end else $display("OBS S BRESP die %0d = %0h cycle %0d", d, s_bresp[d], cyc);
                    if (first_b_cyc[d] < 0) begin
                        first_b_cyc[d] <= cyc;
                        trace_b_hs_cyc[d] <= cyc;
                        if (first_mwlast_cyc[1-d] < 0 || cyc < first_mwlast_cyc[1-d])
                            b_before_tgt[d] <= 1'b1;
                    end
                end
                if (s_bvalid[d] && !s_bready[d] && trace_b_offer_cyc[d] < 0 && s_aw_n[d] > 0)
                    trace_b_offer_cyc[d] <= cyc;
                ost_now += (s_aw_n[d] - s_b_n[d]) + (s_ar_n[d] - s_rlast_n[d]);
            end
            if (ost_now > max_ost) max_ost <= ost_now;
        end
    end

    // The B-channel queue is filled when local WLAST is observed, so a B is
    // paired with a write whose data has already been accepted. Declared here
    // and updated above — split so the declarations stay together.
    logic        bq_open [1:0][0:SQ-1];
    logic [9:0]  bq_id   [1:0][0:SQ-1];
    int          bq_n [1:0];
    int          bq_rd [1:0];
    int          trace_b_offer_cyc_i [1:0];

    // B IDs. A write enters this queue on its local WLAST. A B handshake
    // retires the oldest open entry of that AXI ID. Two OKAY responses with
    // the same ID are not distinguishable on B; the read-data check is what
    // fails if those two completions are swapped.
    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            n_err_b <= 0;
            for (int d = 0; d < 2; d++) begin
                bq_n[d]  = 0;
                bq_rd[d] = 0;
                late_b[d] = 0;
                discard_mgr_b[d] = 0;
                for (int k = 0; k < SQ; k++) bq_open[d][k] = 1'b0;
            end
        end else begin
            for (int d = 0; d < 2; d++) begin
                if (abd_mgr[d] || sw_edge[d]) begin
                    discard_mgr_b[d] = discard_mgr_b[d] + bq_n[d];
                    bq_n[d] = 0;
                    bq_rd[d] = 0;
                    for (int k = 0; k < SQ; k++) bq_open[d][k] = 1'b0;
                end else if (s_wvalid[d] && s_wready[d] && s_wlast[d] && wq_n[d] > 0) begin
                    bq_id[d][(bq_rd[d] + bq_n[d]) % SQ]   = wq_id[d][wq_rd[d]];
                    bq_open[d][(bq_rd[d] + bq_n[d]) % SQ] = 1'b1;
                    bq_n[d] = bq_n[d] + 1;
                end
                begin
                    logic [9:0] use_id;
                    bit from_mon;
                    bit take;
                    int idx;
                    bit found;
                    from_mon = mon_b_pls[d] && !(s_bvalid[d] && s_bready[d]);
                    take = (s_bvalid[d] && s_bready[d]) || from_mon;
                    use_id = from_mon ? mon_bid[d] : s_bid[d];
                    if (from_mon)
                        $display("NEG_SAMPLE class=monitor_mutation kind=b die=%0d pin_bvalid=%b pin_bready=%b pin_bid=%0h mon_bid=%0h open=%0d",
                                 d, s_bvalid[d], s_bready[d], s_bid[d], use_id, bq_n[d]);
                    if (take) begin
                    found = 0;
                    for (int k = 0; k < bq_n[d]; k++) begin
                        idx = (bq_rd[d] + k) % SQ;
                        if (bq_open[d][idx] && bq_id[d][idx] == use_id) begin
                            bq_open[d][idx] = 1'b0;
                            found = 1;
                            break;
                        end
                    end
                    if (!found) begin
                        if (p4_mode) begin
                            late_b[d] = late_b[d] + 1;
                            $display("OBS late B id %0h die %0d cycle %0d", use_id, d, cyc);
                        end else begin
                            n_err_b <= n_err_b + 1;
                            $display("S B id %0h has no open write on die %0d", use_id, d);
                        end
                    end
                    while (bq_n[d] > 0 && !bq_open[d][bq_rd[d]]) begin
                        bq_rd[d] = (bq_rd[d] + 1) % SQ;
                        bq_n[d]  = bq_n[d] - 1;
                    end
                    end
                end
            end
        end
    end

    always @(posedge clk or negedge rst_n) begin
        if (!rst_n) begin
            n_err_mon <= 0;
            for (int d = 0; d < 2; d++) begin
                s_ar_n[d] <= 0; s_rbeat_n[d] <= 0; s_rlast_n[d] <= 0;
                s_r_n[d] <= 0; s_r_okay[d] <= 0;
                m_aw_n[d] <= 0; m_wbeat_n[d] <= 0; m_wlast_n[d] <= 0;
                rq_n[d] <= 0; rq_rd[d] <= 0; r_beat[d] <= 0;
                xw_n[d] <= 0; xw_rd[d] <= 0; xw_beat[d] <= 0;
                xr_n[d] <= 0; xr_rd[d] <= 0;
                corr_n[d] <= 0;
                old_resp_after[d] <= 0; new_resp_after[d] <= 0;
                discard_mgr_r[d] <= 0;
                mr_offer[d] <= 0; mr_rise[d] <= 0; mr_gapless[d] <= 0;
                m_bvalid_d[d] <= 0; m_rvalid_d[d] <= 0;
                m_bhs_d[d] <= 0; m_rhs_d[d] <= 0;
                for (int c = 0; c < 4; c++) begin
                    r_hist[d][c] <= 0;
                    mb_hist[d][c] <= 0;
                    mr_hist[d][c] <= 0;
                end
                for (int k = 0; k < SQ; k++) begin
                    corr_b_done[d][k] <= 0;
                    corr_b_drop[d][k] <= 0;
                    corr_mw_done[d][k] <= 0;
                    corr_b[d][k] <= -1;
                    corr_mw[d][k] <= -1;
                    corr_effect[d][k] <= -1;
                end
                first_mwlast_cyc[d] <= -1;
                trace_maw_cyc[d] <= -1;
                trace_mw_cyc[d] <= -1;
                trace_mb_cyc[d] <= -1;
            end
        end else begin
            for (int d = 0; d < 2; d++) begin
                int src;
                src = 1 - d;
                if (m_bvalid[d] && m_bready[d]) mb_hist[d][m_bresp[d]] <= mb_hist[d][m_bresp[d]] + 1;
                if (new_offer(m_rvalid[d], m_rvalid_d[d], m_rhs_d[d])) mr_offer[d] <= mr_offer[d] + 1;
                if (m_rvalid[d] && !m_rvalid_d[d]) mr_rise[d] <= mr_rise[d] + 1;
                if (m_rvalid[d] && m_rvalid_d[d] && m_rhs_d[d]) mr_gapless[d] <= mr_gapless[d] + 1;
                if (m_rvalid[d] && m_rready[d]) mr_hist[d][m_rresp[d]] <= mr_hist[d][m_rresp[d]] + 1;
                m_bhs_d[d] <= m_bvalid[d] && m_bready[d];
                m_rhs_d[d] <= m_rvalid[d] && m_rready[d];
                m_bvalid_d[d] <= m_bvalid[d];
                m_rvalid_d[d] <= m_rvalid[d];
                if (abd_mgr[d] || sw_edge[d]) begin
                    bit keep_offer;
                    rev_closed[d] = 1'b1;
                    rev_abd_cyc[d] = cyc;
                    discard_mgr_r[d] = discard_mgr_r[d] + rq_n[d] + xr_n[d];
                    rq_n[d] = 0; rq_rd[d] = 0; r_beat[d] = 0;
                    xw_n[d] = 0; xw_rd[d] = 0; xw_beat[d] = 0;
                    xr_n[d] = 0; xr_rd[d] = 0;
                    keep_offer = 1'b0;
                    for (int k = 0; k < corr_n[d]; k++) begin
                        if (!corr_mw_done[d][k]) begin
                            corr_mw_done[d][k] = 1'b1;
                            corr_mw[d][k] = -1;
                            corr_effect[d][k] = -1;
                        end
                        // A slot whose B is still on the pin stays open so a
                        // handshake of that same offer counts as the old
                        // response. Every other unmatched slot is closed
                        // without a response, and a later B of the same ID
                        // binds to a request accepted after this point.
                        if (!corr_b_done[d][k] && !corr_b_drop[d][k]) begin
                            if (!keep_offer && s_bvalid[d] && corr_id[d][k] == s_bid[d])
                                keep_offer = 1'b1;
                            else
                                corr_b_drop[d][k] = 1'b1;
                        end
                    end
                end else if (s_awvalid[d] && s_awready[d]) begin
                    xw_addr[d][(xw_rd[d] + xw_n[d]) % SQ] = s_awaddr[d];
                    xw_len[d][(xw_rd[d] + xw_n[d]) % SQ]  = s_awlen[d];
                    xw_n[d] = xw_n[d] + 1;
                    if (corr_n[d] < SQ) begin
                        corr_id[d][corr_n[d]] = s_awid[d];
                        corr_addr[d][corr_n[d]] = s_awaddr[d];
                        corr_aw[d][corr_n[d]] = cyc;
                        corr_b[d][corr_n[d]] = -1;
                        corr_mw[d][corr_n[d]] = -1;
                        corr_effect[d][corr_n[d]] = -1;
                        corr_b_done[d][corr_n[d]] = 1'b0;
                        corr_b_drop[d][corr_n[d]] = 1'b0;
                        corr_mw_done[d][corr_n[d]] = 1'b0;
                        corr_n[d] = corr_n[d] + 1;
                    end
                end
                if (m_awvalid[d] && m_awready[d]) begin
                    m_aw_n[d] <= m_aw_n[d] + 1;
                    if (xw_n[src] == 0) begin
                        n_err_mon <= n_err_mon + 1;
                        $display("M AW on die %0d with no outstanding source write", d);
                    end else if (m_awaddr[d] !== xw_addr[src][xw_rd[src]] ||
                                 m_awlen[d] !== xw_len[src][xw_rd[src]]) begin
                        n_err_mon <= n_err_mon + 1;
                        $display("M AW die %0d addr %h expected %h", d, m_awaddr[d],
                                 xw_addr[src][xw_rd[src]]);
                    end
                    if (trace_maw_cyc[src] < 0) trace_maw_cyc[src] <= cyc;
                end
                if (m_wvalid[d] && m_wready[d] && xw_n[src] > 0) begin
                    if (m_wdata[d] !== exp_beat(xw_addr[src][xw_rd[src]], xw_beat[src])) begin
                        n_err_mon <= n_err_mon + 1;
                        $display("M W data mismatch die %0d", d);
                    end
                    if ((xw_beat[src] == int'(xw_len[src][xw_rd[src]])) != m_wlast[d]) begin
                        n_err_mon <= n_err_mon + 1;
                        $display("M WLAST mismatch die %0d", d);
                    end
                    m_wbeat_n[d] <= m_wbeat_n[d] + 1;
                    if (m_wlast[d]) begin
                        m_wlast_n[d] <= m_wlast_n[d] + 1;
                        if (first_mwlast_cyc[d] < 0) first_mwlast_cyc[d] <= cyc;
                        if (trace_mw_cyc[src] < 0) trace_mw_cyc[src] <= cyc;
                        for (int k = 0; k < corr_n[src]; k++) begin
                            if (!corr_mw_done[src][k]) begin
                                corr_mw_done[src][k] = 1'b1;
                                corr_mw[src][k] = cyc;
                                // The target writes this beat on this handshake.
                                // Kept separate from the local B cycle.
                                corr_effect[src][k] = cyc;
                                break;
                            end
                        end
                        xw_rd[src] = (xw_rd[src] + 1) % SQ;
                        xw_n[src]  = xw_n[src] - 1;
                        xw_beat[src] = 0;
                    end else xw_beat[src] = xw_beat[src] + 1;
                end
                // VALID fell with no handshake. The offer that was on the
                // pin belonged to the oldest open slot of that ID. Close it
                // so a later beat is not counted as that same response.
                if (p4_mode && epoch_cyc > 0 && s_bvalid_d[d] && !s_bvalid[d] && !b_hs_d[d]) begin
                    for (int k = 0; k < corr_n[d]; k++) begin
                        if (!corr_b_done[d][k] && !corr_b_drop[d][k] &&
                            corr_id[d][k] == b_cap_id[d]) begin
                            corr_b_drop[d][k] = 1'b1;
                            break;
                        end
                    end
                end
                begin
                    logic [9:0] use_id;
                    bit from_mon;
                    from_mon = mon_b_pls[d] && !(s_bvalid[d] && s_bready[d]);
                    use_id = from_mon ? mon_bid[d] : s_bid[d];
                    if ((s_bvalid[d] && s_bready[d]) || from_mon) begin
                    for (int k = 0; k < corr_n[d]; k++) begin
                        if (!corr_b_done[d][k] && !corr_b_drop[d][k] && corr_id[d][k] == use_id) begin
                            corr_b_done[d][k] = 1'b1;
                            corr_b[d][k] = cyc;
                            corr_bid[d][k] = use_id;
                            if (from_mon && p4_mode && epoch_cyc > 0 && cyc > epoch_cyc &&
                                corr_aw[d][k] < epoch_cyc)
                                $display("NEG_SAMPLE class=monitor_mutation kind=stale die=%0d mon_bid=%0h pin_bvalid=%b pin_hs=%b aw=%0d epoch=%0d",
                                         d, use_id, s_bvalid[d], s_bvalid[d] && s_bready[d],
                                         corr_aw[d][k], epoch_cyc);
                            if (p4_mode && epoch_cyc > 0 && cyc > epoch_cyc) begin
                                if (corr_aw[d][k] < epoch_cyc)
                                    old_resp_after[d] = old_resp_after[d] + 1;
                                else
                                    new_resp_after[d] = new_resp_after[d] + 1;
                            end
                            break;
                        end
                    end
                    end
                end
                if (m_bvalid[d] && m_bready[d] && trace_mb_cyc[src] < 0)
                    trace_mb_cyc[src] <= cyc;
                if (s_arvalid[d] && s_arready[d]) begin
                    s_ar_n[d] <= s_ar_n[d] + 1;
                    rq_id[d][(rq_rd[d] + rq_n[d]) % SQ]   = s_arid[d];
                    rq_addr[d][(rq_rd[d] + rq_n[d]) % SQ] = s_araddr[d];
                    rq_len[d][(rq_rd[d] + rq_n[d]) % SQ]  = s_arlen[d];
                    rq_n[d] = rq_n[d] + 1;
                    xr_addr[d][(xr_rd[d] + xr_n[d]) % SQ] = s_araddr[d];
                    xr_n[d] = xr_n[d] + 1;
                end
                if (mon_r_pls[d] && !(s_rvalid[d] && s_rready[d])) begin
                    $display("NEG_SAMPLE class=monitor_mutation kind=r die=%0d pin_rvalid=%b pin_rready=%b pin_rid=%0h mon_rid=%0h open=%0d expect=%0h",
                             d, s_rvalid[d], s_rready[d], s_rid[d], mon_rid[d], rq_n[d],
                             rq_n[d] > 0 ? rq_id[d][rq_rd[d]] : 10'h0);
                    if (rq_n[d] == 0) begin
                        n_err_mon <= n_err_mon + 1;
                        $display("S R id %0h has no open read on die %0d", mon_rid[d], d);
                    end else if (mon_rid[d] !== rq_id[d][rq_rd[d]]) begin
                        n_err_mon <= n_err_mon + 1;
                        $display("S RID die %0d got %0h expected %0h", d, mon_rid[d],
                                 rq_id[d][rq_rd[d]]);
                    end
                end else if (s_rvalid[d] && s_rready[d] && rq_n[d] > 0) begin
                    if (s_rid[d] !== rq_id[d][rq_rd[d]]) begin
                        n_err_mon <= n_err_mon + 1;
                        $display("S RID die %0d got %0h expected %0h", d, s_rid[d],
                                 rq_id[d][rq_rd[d]]);
                    end
                    if (s_rdata[d] !== exp_beat(rq_addr[d][rq_rd[d]], r_beat[d])) begin
                        n_err_mon <= n_err_mon + 1;
                        $display("S R data mismatch die %0d id %0h beat %0d", d, s_rid[d], r_beat[d]);
                    end
                    if ((r_beat[d] == int'(rq_len[d][rq_rd[d]])) != s_rlast[d]) begin
                        n_err_mon <= n_err_mon + 1;
                        $display("S RLAST mismatch die %0d", d);
                    end
                    s_rbeat_n[d] <= s_rbeat_n[d] + 1;
                    s_r_n[d] <= s_r_n[d] + 1;
                    r_hist[d][s_rresp[d]] <= r_hist[d][s_rresp[d]] + 1;
                    if (seq_win) seq_r_hs[d] <= seq_r_hs[d] + 1;
                    if (sw_pin[d]) pulse_r_hs[d] <= pulse_r_hs[d] + 1;
                    if (s_rresp[d] == 2'b10) slverr_r[d] <= slverr_r[d] + 1;
                    if (s_rresp[d] == 2'b00) s_r_okay[d] <= s_r_okay[d] + 1;
                    else if (!p4_mode) begin
                        n_err_mon <= n_err_mon + 1;
                        $display("S RRESP die %0d = %0h", d, s_rresp[d]);
                    end else $display("OBS S RRESP die %0d = %0h cycle %0d", d, s_rresp[d], cyc);
                    if (s_rlast[d]) begin
                        s_rlast_n[d] <= s_rlast_n[d] + 1;
                        rq_rd[d] = (rq_rd[d] + 1) % SQ;
                        rq_n[d]  = rq_n[d] - 1;
                        r_beat[d] = 0;
                    end else r_beat[d] = r_beat[d] + 1;
                end
                if (m_arvalid[d] && m_arready[d]) begin
                    if (xr_n[src] == 0 || m_araddr[d] !== xr_addr[src][xr_rd[src]]) begin
                        n_err_mon <= n_err_mon + 1;
                        $display("M AR die %0d addr %h", d, m_araddr[d]);
                    end else begin
                        xr_rd[src] = (xr_rd[src] + 1) % SQ;
                        xr_n[src]  = xr_n[src] - 1;
                    end
                end
                if (rev_watch && chk_viol[d] != 0 && !chk_seen[d]) begin
                    chk_seen[d] = 1'b1;
                    $display("REV_CHK_FIRST die=%0d cyc=%0d cnt=%0d code=%0d name=%s vec=%h dir=%b bvalid=%b bready=%b rvalid=%b rready=%b m_bvalid=%b m_bready=%b m_rvalid=%b m_rready=%b m_awvalid=%b m_arvalid=%b lpv=%b irdy=%b trdy=%b plv=%b fsm=%h act=%b%b",
                             d, cyc, chk_viol[d], chk_code[d], viol_name(chk_code[d]), chk_vec[d], chk_cap_dir[d],
                             s_bvalid[d], s_bready[d], s_rvalid[d], s_rready[d],
                             m_bvalid[d], m_bready[d], m_rvalid[d], m_rready[d],
                             m_awvalid[d], m_arvalid[d],
                             lp_valid[d], lp_irdy[d], pl_trdy[d], pl_valid[d],
                             fdi_fsm[d], act_en_pin[d], act_dis_pin[d]);
                end
                if (rev_watch && (pulse_seen[d] || sw_pin[d]) && !rev_closed[d]) begin
                    if (s_awvalid[d] && s_awready[d]) gap_aw[d] = gap_aw[d] + 1;
                    if (s_wvalid[d] && s_wready[d]) gap_w[d] = gap_w[d] + 1;
                    if (s_arvalid[d] && s_arready[d]) gap_ar[d] = gap_ar[d] + 1;
                    if (s_bvalid[d] && s_bready[d]) gap_b_hs[d] = gap_b_hs[d] + 1;
                    if (s_rvalid[d] && s_rready[d]) gap_r_hs[d] = gap_r_hs[d] + 1;
                    if (s_bvalid[d] && !s_bvalid_d[d]) gap_b_off[d] = gap_b_off[d] + 1;
                    if (s_rvalid[d] && !s_rvalid_d[d]) gap_r_off[d] = gap_r_off[d] + 1;
                    if ((s_awvalid[d] && s_awready[d]) || (s_wvalid[d] && s_wready[d]) ||
                        (s_arvalid[d] && s_arready[d]) || (s_bvalid[d] && s_bready[d]) ||
                        (s_rvalid[d] && s_rready[d]) || s_bvalid[d] || s_rvalid[d] ||
                        m_bvalid[d] || m_rvalid[d])
                        $display("REV_IV die=%0d cyc=%0d aw=%b%b w=%b%b ar=%b%b b=%b%b r=%b%b rid=%0h rresp=%0h rlast=%b m_b=%b%b m_r=%b%b",
                                 d, cyc, s_awvalid[d], s_awready[d], s_wvalid[d], s_wready[d],
                                 s_arvalid[d], s_arready[d], s_bvalid[d], s_bready[d],
                                 s_rvalid[d], s_rready[d], s_rid[d], s_rresp[d], s_rlast[d],
                                 m_bvalid[d], m_bready[d], m_rvalid[d], m_rready[d]);
                end
            end
        end
    end

`include "pair_phase4_seq.svh"
`include "pair_phase5_seq.svh"
`include "pair_phase6_neg.svh"

    initial begin
        int guard;
        int nwr;
        int nrd;
        logic [9:0] idv;
        n_err = 0;
        for (int d = 0; d < 2; d++) begin
            s_awvalid[d] = 0; s_wvalid[d] = 0; s_arvalid[d] = 0;
            s_bready[d]  = 1; s_rready[d]  = 1;
            s_awid[d] = 0; s_awaddr[d] = 0; s_awlen[d] = 0; s_awsize[d] = 3'd6;
            s_awburst[d] = 2'b01; s_awcache[d] = 0;
            s_wdata[d] = 0; s_wstrb[d] = 0; s_wlast[d] = 0;
            s_arid[d] = 0; s_araddr[d] = 0; s_arlen[d] = 0; s_arsize[d] = 3'd6;
            psel[d] = 0; penable[d] = 0; pwrite[d] = 0; paddr[d] = 0; pwdata[d] = 0;
            b_hold_cyc[d] = 0; r_hold_cyc[d] = 0;
        end
        wait (rst_n === 1'b1);
        $display("PAIR epoch reset released at cycle %0d", cyc);
        guard = 0;
        while (!(wire_up[0] && wire_up[1] && link_up_pin[0] && link_up_pin[1])) begin
            @(posedge clk);
            guard++;
            if (wire_err || guard > 20000) begin
                n_err++;
                $display("link bring-up failed wire_err=%b fsm %0d/%0d pin %b%b",
                         wire_err, wire_fsm[1][3:0], wire_fsm[0][3:0],
                         link_up_pin[1], link_up_pin[0]);
                break;
            end
        end
        $display("PAIR links Active cycles %0d %0d", link_up_cyc[0], link_up_cyc[1]);
        if (scn_is_p6(scn)) begin
            run_phase6();
        end else if (scn_is_p5(scn)) begin
            run_phase5();
        end else begin
        early_mode = (scn == "early1" || scn == "a_early");
        fork
            activate_die(0, 1'b1, early_mode);
            activate_die(1, 1'b0, early_mode);
        join
        $display("PAIR activation cycles %0d %0d early %0d", act_en_cyc[0], act_en_cyc[1], early_mode);
        if (n_err == 0 && act_en_pin[0] && act_en_pin[1]) begin
            if (scn == "rw" || scn == "early0" || scn == "early1") begin
                nwr = 2; nrd = 2;
                if (scn != "rw") begin nwr = 1; nrd = 1; end
                for (int i = 0; i < nwr; i++) begin
                    s_write(0, 10'(i), 64'h1000 + i*64'h400, 8'd0);
                    s_write(1, 10'(i), 64'h8000 + i*64'h400, 8'd0);
                end
                wait_tgt_wlast(0, nwr);
                wait_tgt_wlast(1, nwr);
                for (int i = 0; i < nrd; i++) begin
                    s_read(0, 10'(i), 64'h1000 + i*64'h400, 8'd0);
                    s_read(1, 10'(i), 64'h8000 + i*64'h400, 8'd0);
                end
                wait_b(0, nwr); wait_b(1, nwr);
                wait_rlast(0, nrd); wait_rlast(1, nrd);
            end else if (scn == "multi") begin
                s_write(0, 10'd1, 64'h1000, 8'd3);
                s_write(1, 10'd1, 64'h8000, 8'd3);
                wait_tgt_wlast(0, 1); wait_tgt_wlast(1, 1);
                s_read(0, 10'd1, 64'h1000, 8'd3);
                s_read(1, 10'd1, 64'h8000, 8'd3);
                wait_b(0, 1); wait_b(1, 1);
                wait_rlast(0, 1); wait_rlast(1, 1);
            end else if (scn == "ids") begin
                // Two same-ID writes, then two different IDs outstanding, then
                // same-ID reads whose data exposes a swapped response.
                s_bready[0] <= 1'b0;
                s_write(0, 10'd7, 64'h1000, 8'd0);
                s_write(0, 10'd7, 64'h1400, 8'd0);
                s_write(0, 10'd1, 64'h1800, 8'd0);
                s_write(0, 10'd3, 64'h1C00, 8'd0);
                @(negedge clk);
                s_bready[0] <= 1'b1;
                s_write(1, 10'd2, 64'h8000, 8'd0);
                wait_tgt_wlast(0, 4); wait_tgt_wlast(1, 1);
                s_read(0, 10'd7, 64'h1000, 8'd0);
                s_read(0, 10'd7, 64'h1400, 8'd0);
                s_read(0, 10'd1, 64'h1800, 8'd0);
                s_read(0, 10'd3, 64'h1C00, 8'd0);
                s_read(1, 10'd2, 64'h8000, 8'd0);
                wait_b(0, 4); wait_b(1, 1);
                wait_rlast(0, 4); wait_rlast(1, 1);
            end else if (scn == "bp_b") begin
                s_bready[0] <= 1'b0;
                fork
                    s_write(0, 10'd4, 64'h1000, 8'd0);
                    begin
                        wait (s_bvalid[0] === 1'b1);
                        begin
                            logic [9:0] hold_id;
                            logic [1:0] hold_resp;
                            hold_id = s_bid[0];
                            hold_resp = s_bresp[0];
                            for (int i = 0; i < 40; i++) begin
                                @(posedge clk);
                                b_hold_cyc[0]++;
                                if (s_bvalid[0] !== 1'b1 || s_bid[0] !== hold_id ||
                                    s_bresp[0] !== hold_resp) n_err++;
                            end
                        end
                        @(negedge clk);
                        s_bready[0] <= 1'b1;
                    end
                join
                s_write(1, 10'd4, 64'h8000, 8'd0);
                wait_tgt_wlast(0, 1); wait_tgt_wlast(1, 1);
                wait_b(0, 1); wait_b(1, 1);
                s_read(0, 10'd4, 64'h1000, 8'd0);
                s_read(1, 10'd4, 64'h8000, 8'd0);
                wait_rlast(0, 1); wait_rlast(1, 1);
            end else if (scn == "bp_r") begin
                s_write(0, 10'd5, 64'h1000, 8'd0);
                s_write(1, 10'd5, 64'h8000, 8'd0);
                wait_tgt_wlast(0, 1); wait_tgt_wlast(1, 1);
                wait_b(0, 1); wait_b(1, 1);
                s_rready[0] <= 1'b0;
                fork
                    s_read(0, 10'd5, 64'h1000, 8'd0);
                    begin
                        wait (s_rvalid[0] === 1'b1);
                        begin
                            logic [9:0] hold_id;
                            logic [DATA_W-1:0] hold_data;
                            hold_id = s_rid[0];
                            hold_data = s_rdata[0];
                            for (int i = 0; i < 40; i++) begin
                                @(posedge clk);
                                r_hold_cyc[0]++;
                                if (s_rvalid[0] !== 1'b1 || s_rlast[0] !== 1'b1 ||
                                    s_rid[0] !== hold_id || s_rdata[0] !== hold_data ||
                                    s_rresp[0] !== 2'b00) n_err++;
                            end
                        end
                        @(negedge clk);
                        s_rready[0] <= 1'b1;
                    end
                join
                s_read(1, 10'd5, 64'h8000, 8'd0);
                wait_rlast(0, 1); wait_rlast(1, 1);
            end else if (scn == "bp_trdy") begin
                force_trdy_low = 1'b1;
                fork
                    s_write(0, 10'd6, 64'h1000, 8'd0);
                    s_write(1, 10'd6, 64'h8000, 8'd0);
                    begin
                        repeat (40) @(posedge clk);
                        force_trdy_low = 1'b0;
                    end
                join
                if (n_trdy_block[0] == 0 && n_trdy_block[1] == 0) begin
                    n_err++;
                    $display("pl_trdy backpressure produced no blocked cycle");
                end
                wait_tgt_wlast(0, 1); wait_tgt_wlast(1, 1);
                wait_b(0, 1); wait_b(1, 1);
                s_read(0, 10'd6, 64'h1000, 8'd0);
                s_read(1, 10'd6, 64'h8000, 8'd0);
                wait_rlast(0, 1); wait_rlast(1, 1);
            end else if (scn == "bp_w") begin
                s_write(0, 10'd8, 64'h1000, 8'd0);
                s_write(1, 10'd8, 64'h8000, 8'd0);
                wait_tgt_wlast(0, 1); wait_tgt_wlast(1, 1);
                wait_b(0, 1); wait_b(1, 1);
                s_read(0, 10'd8, 64'h1000, 8'd0);
                s_read(1, 10'd8, 64'h8000, 8'd0);
                wait_rlast(0, 1); wait_rlast(1, 1);
            end else if (scn == "buf") begin
                s_bready[0] <= 1'b0;
                s_bready[1] <= 1'b0;
                for (int i = 0; i < 8; i++) begin
                    idv = 10'(i[1:0]);
                    s_write(0, idv, 64'h1000 + i*64'h400, 8'd0);
                    s_write(1, idv, 64'h8000 + i*64'h400, 8'd0);
                end
                @(negedge clk);
                s_bready[0] <= 1'b1;
                s_bready[1] <= 1'b1;
                wait_tgt_wlast(0, 8); wait_tgt_wlast(1, 8);
                wait_b(0, 8); wait_b(1, 8);
                for (int i = 0; i < 8; i++) begin
                    idv = 10'(i[1:0]);
                    s_read(0, idv, 64'h1000 + i*64'h400, 8'd0);
                    s_read(1, idv, 64'h8000 + i*64'h400, 8'd0);
                end
                wait_rlast(0, 8); wait_rlast(1, 8);
            end else if (scn == "gap") begin
                // Target presents R beats with VALID held across handshakes.
                // The default contract still drops VALID for one cycle.
                mem_tight[0] = 1'b1;
                mem_tight[1] = 1'b1;
                s_write(0, 10'd1, 64'h1000, 8'd3);
                s_write(1, 10'd1, 64'h8000, 8'd3);
                wait_tgt_wlast(0, 1); wait_tgt_wlast(1, 1);
                s_read(0, 10'd1, 64'h1000, 8'd3);
                s_read(1, 10'd1, 64'h8000, 8'd3);
                wait_b(0, 1); wait_b(1, 1);
                wait_rlast(0, 1); wait_rlast(1, 1);
                if (mr_gapless[0] == 0 || mr_gapless[1] == 0) begin
                    n_err++;
                    $display("gapless R offer was not observed on the target");
                end
            end else if (p4_mode) begin
                phase4_campaign();
            end else begin
                n_err++;
                $display("unknown scn %s", scn);
            end
        end
        end
        wait_clk(50);
        if (b_unstable[0] != 0 || b_unstable[1] != 0 || r_unstable[0] != 0 || r_unstable[1] != 0) begin
            n_err++;
            $display("response payload changed while VALID was held");
        end
        if (!new_offer(1'b1, 1'b0, 1'b0) || new_offer(1'b1, 1'b1, 1'b0) ||
            !new_offer(1'b1, 1'b1, 1'b1) || new_offer(1'b0, 1'b1, 1'b1)) begin
            n_err++;
            $display("offer rule self-check failed");
        end
        $display("PAIR_OFFER_RULE rise=%0d hold=%0d gapless=%0d idle=%0d",
                 new_offer(1'b1, 1'b0, 1'b0), new_offer(1'b1, 1'b1, 1'b0),
                 new_offer(1'b1, 1'b1, 1'b1), new_offer(1'b0, 1'b0, 1'b0));
        if (scn == "early0" || scn == "early1") begin
            for (int d = 0; d < 2; d++) begin
                if (corr_n[d] < 1 || !corr_b_done[d][0] || !corr_mw_done[d][0] ||
                    corr_bid[d][0] !== corr_id[d][0] || corr_effect[d][0] < 0) begin
                    n_err++;
                    $display("early correlation missing die %0d", d);
                end else if (scn == "early1" && !(corr_b[d][0] < corr_effect[d][0])) begin
                    n_err++;
                    $display("early1 local B is not before the target effect die %0d", d);
                end else if (scn == "early0" && !(corr_b[d][0] > corr_effect[d][0])) begin
                    n_err++;
                    $display("early0 local B is not after the target effect die %0d", d);
                end
            end
        end
        if (chk_viol[0] != 0 || chk_viol[1] != 0) begin
            n_err++;
            $display("FDI checker violations die0 %0d code %0h die1 %0d code %0h",
                     chk_viol[0], chk_code[0], chk_viol[1], chk_code[1]);
        end
        $display("TRACE die0 aw=%0d acc_at_aw=%0d maw=%0d mwlast=%0d mb=%0d b_offer=%0d b_hs=%0d",
                 trace_aw_cyc[0], trace_acc_at_aw[0], trace_maw_cyc[0], trace_mw_cyc[0],
                 trace_mb_cyc[0], trace_b_offer_cyc[0], trace_b_hs_cyc[0]);
        $display("TRACE die1 aw=%0d acc_at_aw=%0d maw=%0d mwlast=%0d mb=%0d b_offer=%0d b_hs=%0d",
                 trace_aw_cyc[1], trace_acc_at_aw[1], trace_maw_cyc[1], trace_mw_cyc[1],
                 trace_mb_cyc[1], trace_b_offer_cyc[1], trace_b_hs_cyc[1]);
        n_err = n_err + n_err_aw + n_err_b + n_err_mon;
        $display("PAIR_SUM scn=%s cyc=%0d err=%0d early=%0d max_ost=%0d",
                 scn, cyc, n_err, early_mode, max_ost);
        $display("PAIR_AXI d0 aw=%0d wbeat=%0d wlast=%0d b_hs=%0d b_okay=%0d b_offer=%0d ar=%0d rbeat=%0d rlast=%0d r_hs=%0d r_okay=%0d r_offer=%0d",
                 s_aw_n[0], s_wbeat_n[0], s_wlast_n[0], s_b_n[0], s_b_okay[0], s_b_offer[0],
                 s_ar_n[0], s_rbeat_n[0], s_rlast_n[0], s_r_n[0], s_r_okay[0], s_r_offer[0]);
        $display("PAIR_AXI d1 aw=%0d wbeat=%0d wlast=%0d b_hs=%0d b_okay=%0d b_offer=%0d ar=%0d rbeat=%0d rlast=%0d r_hs=%0d r_okay=%0d r_offer=%0d",
                 s_aw_n[1], s_wbeat_n[1], s_wlast_n[1], s_b_n[1], s_b_okay[1], s_b_offer[1],
                 s_ar_n[1], s_rbeat_n[1], s_rlast_n[1], s_r_n[1], s_r_okay[1], s_r_offer[1]);
        $display("PAIR_TGT d0 aw=%0d wlast=%0d b=%0d ar=%0d rlast=%0d  d1 aw=%0d wlast=%0d b=%0d ar=%0d rlast=%0d",
                 tgt_aw[0], tgt_wlast[0], tgt_b[0], tgt_ar[0], tgt_rlast[0],
                 tgt_aw[1], tgt_wlast[1], tgt_b[1], tgt_ar[1], tgt_rlast[1]);
        $display("PAIR_FDI acc=%0d,%0d del=%0d,%0d trdy_block=%0d,%0d occ=%0d left=%0d,%0d lp=%b%b cancel=0 stallreq=0",
                 n_accept[0], n_accept[1], n_deliver[0], n_deliver[1],
                 n_trdy_block[0], n_trdy_block[1], max_occ,
                 u_wire.g_pipe[0].count, u_wire.g_pipe[1].count, lp_valid[1], lp_valid[0]);
        for (int d = 0; d < 2; d++) begin
            $display("PAIR_RESP d%0d b=%0d,%0d,%0d,%0d unexp=%0d r=%0d,%0d,%0d,%0d runexp=%0d mb=%0d,%0d,%0d,%0d mr=%0d,%0d,%0d,%0d",
                     d, b_hist[d][0], b_hist[d][1], b_hist[d][2], b_hist[d][3],
                     b_hist[d][1] + b_hist[d][2] + b_hist[d][3],
                     r_hist[d][0], r_hist[d][1], r_hist[d][2], r_hist[d][3],
                     r_hist[d][1] + r_hist[d][2] + r_hist[d][3],
                     mb_hist[d][0], mb_hist[d][1], mb_hist[d][2], mb_hist[d][3],
                     mr_hist[d][0], mr_hist[d][1], mr_hist[d][2], mr_hist[d][3]);
            $display("PAIR_OFFER d%0d b_offer=%0d b_rise=%0d b_gapless=%0d b_hold=%0d b_unstable=%0d r_offer=%0d r_rise=%0d r_gapless=%0d r_hold=%0d r_unstable=%0d mr_offer=%0d mr_rise=%0d mr_gapless=%0d",
                     d, s_b_offer[d], b_rise_n[d], b_gapless[d], b_hold_n[d], b_unstable[d],
                     s_r_offer[d], r_rise_n[d], r_gapless[d], r_hold_n[d], r_unstable[d],
                     mr_offer[d], mr_rise[d], mr_gapless[d]);
            for (int k = 0; k < corr_n[d] && k < 4; k++) begin
                bit same_wr;
                same_wr = corr_b_done[d][k] && corr_mw_done[d][k] &&
                          (corr_bid[d][k] == corr_id[d][k]) && (corr_effect[d][k] >= 0);
                $display("PAIR_CORR d%0d slot=%0d id=%0h addr=%h aw=%0d b=%0d bid=%0h mw=%0d effect=%0d mem_effect=%0d same=%0d",
                         d, k, corr_id[d][k], corr_addr[d][k], corr_aw[d][k], corr_b[d][k],
                         corr_bid[d][k], corr_mw[d][k], corr_effect[d][k], tgt_effect[1 - d], same_wr);
            end
        end
        $display("PAIR_EARLY b_before_tgt=%0d,%0d b_cyc=%0d,%0d mwlast_cyc=%0d,%0d hold_b=%0d hold_r=%0d",
                 b_before_tgt[0], b_before_tgt[1], first_b_cyc[0], first_b_cyc[1],
                 first_mwlast_cyc[0], first_mwlast_cyc[1], b_hold_cyc[0], r_hold_cyc[0]);
        $display("PAIR_CHK en0=%h viol0=%0d flit0=%0d/%0d en1=%h viol1=%0d flit1=%0d/%0d int_early=%b%b int_wdt=%b%b",
                 chk_class[0], chk_viol[0], chk_lp_flit[0], chk_pl_flit[0],
                 chk_class[1], chk_viol[1], chk_lp_flit[1], chk_pl_flit[1],
                 int_early[1], int_early[0], int_wdt[1], int_wdt[0]);
        if (n_err != 0) $fatal(1, "PAIR FAIL %0d errors", n_err);
        $display("PAIR PASS");
        $finish;
    end

    initial begin
        repeat (250000) @(posedge clk);
        $display("PAIR_TIMEOUT cyc=%0d", cyc);
        $fatal(1, "timeout");
    end
endmodule
