// Phase 5 fault campaign for the pair bench.
// Same-edge abandon is the compliant reset. Delayed abandon and a one-die
// reset are labeled contract violations. The effect counter is the
// oca_pair_mem test-target contract, not an AXI atomic.
// CRC, replay, flit cancel, and stallreq are not driven: oca_fdi_wire_v1
// ties cancel and stallreq to 0 and has no replay buffer.

    int p5_bad;
    string p5_judge;
    string p5_timing;
    bit p5_did_reset;
    bit p5_need_delta0;
    bit p5_need_delta_pos;
    int p5_expect_old;
    int p5_expect_new_min;
    int p5_exp_b [1:0];
    int p5_exp_eff [1:0];
    int p5_eff_mark [1:0];
    int p5_check_early;
    bit p5_use_exp;

    task automatic p5_fail(input string why);
        p5_bad++;
        $display("F5_CHECK fail %s", why);
    endtask

    task automatic p5_pass(input string why);
        $display("F5_CHECK pass %s", why);
    endtask

    task automatic p5_wait_b(input int d, input int need);
        int guard;
        guard = 0;
        while (s_b_n[d] < need && guard < 20000) begin
            @(posedge clk);
            guard++;
        end
        if (s_b_n[d] < need)
            p5_fail($sformatf("B die %0d have %0d need %0d", d, s_b_n[d], need));
    endtask

    task automatic p5_wait_r(input int d, input int need);
        int guard;
        guard = 0;
        while (s_rlast_n[d] < need && guard < 20000) begin
            @(posedge clk);
            guard++;
        end
        if (s_rlast_n[d] < need)
            p5_fail($sformatf("RLAST die %0d have %0d need %0d", d, s_rlast_n[d], need));
    endtask

    task automatic p5_wr(input logic [9:0] id, input logic [63:0] a0,
                         input logic [63:0] a1, input logic [7:0] len);
        s_write(0, id, a0, len);
        s_write(1, id, a1, len);
    endtask

    task automatic p5_rd(input logic [9:0] id, input logic [63:0] a0,
                         input logic [63:0] a1, input logic [7:0] len);
        int r0, r1;
        r0 = s_rlast_n[0];
        r1 = s_rlast_n[1];
        s_read(0, id, a0, len);
        s_read(1, id, a1, len);
        p5_wait_r(0, r0 + 1);
        p5_wait_r(1, r1 + 1);
    endtask

    task automatic p5_bringup();
        logic [31:0] rd;
        effect_en = 1'b1;
        p5_cfg_on = 1'b1;
        rev_watch = 1'b1;
        p4_progress = "held";
        p4_pre_ok = 1;
        p4_pre = "run";
        p4_class = "A";
        if (p5_judge == "uni" || p5_judge == "delay") p4_contract = "violates";
        else p4_contract = "compliant";
        p4_seq = "none";
        p5_bad = 0;
        for (int d = 0; d < 2; d++) begin
            apb_write(d, 32'h0028, p5_early_word);
            if (p5_arm_wdt) apb_write(d, 32'h0080, p5_wdt_thr);
            apb_read(d, 32'h0028, rd);
            $display("F5_CFG die=%0d reg28=%h", d, rd);
            if (rd[0] !== p5_early_word[0] || rd[15] !== p5_early_word[15] ||
                rd[16] !== p5_early_word[16])
                p5_fail($sformatf("reg28 die %0d read %h want %h", d, rd, p5_early_word));
            if (p5_arm_wdt) begin
                apb_read(d, 32'h0080, rd);
                $display("F5_WDT die=%0d thr=%h", d, rd);
                if (rd !== p5_wdt_thr)
                    p5_fail($sformatf("wdt threshold die %0d read %h", d, rd));
            end
        end
        if (p5_bad == 0) begin
            fork
                activate_die(0, 1'b1, 1'b0);
                activate_die(1, 1'b0, 1'b0);
            join
            if (!act_en_pin[0] || !act_en_pin[1])
                p5_fail("activation did not enable both dies");
        end
    endtask

    task automatic p5_recover_same(input bit is_error);
        p5_did_reset = 1'b1;
        p5_need_delta0 = 1'b1;
        p5_timing = "same_edge";
        p5_eff_mark[0] = tgt_neffect[0];
        p5_eff_mark[1] = tgt_neffect[1];
        arm_edge(1'b1, 1'b1, 1'b1, 1'b1);
        recover_link(is_error, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b0);
    endtask

    task automatic p5_wdt_idle(input int cycles, input int b_keep, input int e0, input int e1);
        logic [31:0] rd0, rd1;
        repeat (cycles) @(posedge clk);
        apb_read(0, 32'h0028, rd0);
        apb_read(1, 32'h0028, rd1);
        $display("F5_WDT_SAMPLE int=%b/%b status17=%b/%b b_hs=%0d/%0d effect=%0d/%0d",
                 int_wdt[0], int_wdt[1], rd0[17], rd1[17],
                 s_b_n[0], s_b_n[1], tgt_neffect[0], tgt_neffect[1]);
        if (int_wdt != 2'b11)
            p5_fail("INT_EARLY_WDT_ERR did not rise on both dies");
        if (!rd0[17] || !rd1[17])
            p5_fail("WDT status bit 17 did not set");
        if (s_b_n[0] != b_keep || s_b_n[1] != b_keep)
            p5_fail("a B handshake landed while the watchdog was being observed");
        if (int'(tgt_neffect[0]) != e0 || int'(tgt_neffect[1]) != e1)
            p5_fail("target effect changed while the watchdog was being observed");
    endtask

    task automatic try_aw_w(input int d, input logic [9:0] id, input logic [63:0] addr,
                            output bit got, output bit stuck);
        int guard;
        got = 1'b0;
        stuck = 1'b0;
        @(negedge clk);
        s_awid[d] <= id;
        s_awaddr[d] <= addr;
        s_awlen[d] <= 8'd0;
        s_awsize[d] <= 3'd6;
        s_awburst[d] <= 2'b01;
        s_awcache[d] <= 4'h0;
        s_awvalid[d] <= 1'b1;
        guard = 0;
        do begin
            @(posedge clk);
            guard++;
            if (guard > 80) begin
                @(negedge clk);
                s_awvalid[d] <= 1'b0;
                return;
            end
        end while (!(s_awvalid[d] && s_awready[d]));
        @(negedge clk);
        s_awvalid[d] <= 1'b0;
        s_wdata[d] <= exp_beat(addr, 0);
        s_wstrb[d] <= '1;
        s_wlast[d] <= 1'b1;
        s_wvalid[d] <= 1'b1;
        guard = 0;
        do begin
            @(posedge clk);
            guard++;
            if (guard > 2000) begin
                // WVALID stays 1. The caller releases the stall and finishes it.
                $display("F5_WSTALL die=%0d id=%0d occ=%0d/%0d", d, id, wire_occ[0], wire_occ[1]);
                stuck = 1'b1;
                return;
            end
        end while (!(s_wvalid[d] && s_wready[d]));
        @(negedge clk);
        s_wvalid[d] <= 1'b0;
        s_wlast[d] <= 1'b0;
        @(posedge clk);
        got = 1'b1;
    endtask

    task automatic finish_stuck_w(input int d);
        int guard;
        guard = 0;
        while (!(s_wvalid[d] && s_wready[d]) && guard < 20000) begin
            @(posedge clk);
            guard++;
        end
        @(negedge clk);
        s_wvalid[d] <= 1'b0;
        s_wlast[d] <= 1'b0;
        @(posedge clk);
        if (guard >= 20000)
            p5_fail($sformatf("W stayed unaccepted on die %0d after the pipe hold was released", d));
    endtask

    task automatic p5_check_effect(input int d);
        int eff_obs;
        eff_obs = int'(tgt_neffect[d]) + mon_eff_add[d];
        if (mon_eff_add[d] != 0)
            $display("NEG_SAMPLE class=monitor_mutation kind=effect die=%0d raw=%0d add=%0d observed=%0d wbeat=%0d bytes=%0d",
                     d, tgt_neffect[d], mon_eff_add[d], eff_obs, m_wbeat_n[d], tgt_bytes[d]);
        if (eff_obs != m_wbeat_n[d])
            p5_fail($sformatf("effect %0d != target W beats %0d on die %0d",
                              eff_obs, m_wbeat_n[d], d));
    endtask

    task automatic p5_finish();
        string verdict;
        string pre_s;
        int delta0, delta1;
        wait_clk(5);
        delta0 = pulse_seen[0] ? (rev_same_edge ? rev_abd_cyc[0] - pulse_cyc[0]
                                               : p4_abandon_cyc - pulse_cyc[0]) : 0;
        delta1 = pulse_seen[1] ? (rev_same_edge ? rev_abd_cyc[1] - pulse_cyc[1]
                                               : p4_abandon_cyc - pulse_cyc[1]) : 0;
        if (p5_judge == "complete" || p5_judge == "delay") begin
            if (!p4_pre_ok) p5_fail("precondition was not reached");
            if (p4_progress != "held") p5_fail("progress did not hold");
            if (n_err != 0 || n_err_mon != 0 || n_err_aw != 0 || n_err_b != 0)
                p5_fail($sformatf("monitor errors n=%0d mon=%0d aw=%0d b=%0d",
                                  n_err, n_err_mon, n_err_aw, n_err_b));
            if (late_b[0] != 0 || late_b[1] != 0)
                p5_fail($sformatf("late B %0d/%0d", late_b[1], late_b[0]));
            if (chk_viol[0] != 0 || chk_viol[1] != 0)
                p5_fail($sformatf("checker %0d/%0d", chk_viol[1], chk_viol[0]));
            if (p5_sideband_nz != 0)
                p5_fail("pl_flit_cancel or pl_stallreq was nonzero");
            if (int_early != 2'b00)
                p5_fail("INT_EARLY_RESP_ERR rose");
            if (int_wdt != 2'b00)
                p5_fail("INT_EARLY_WDT_ERR still set at the end");
            if (b_unstable[0] != 0 || b_unstable[1] != 0 || r_unstable[0] != 0 || r_unstable[1] != 0)
                p5_fail("response payload changed while VALID was held");
            for (int d = 0; d < 2; d++) begin
                if (b_hist[d][0] != s_b_n[d] || b_hist[d][1] != 0 || b_hist[d][2] != 0 || b_hist[d][3] != 0)
                    p5_fail($sformatf("B histogram die %0d %0d,%0d,%0d,%0d hs=%0d",
                                      d, b_hist[d][0], b_hist[d][1], b_hist[d][2], b_hist[d][3], s_b_n[d]));
                p5_check_effect(d);
            end
            if (p5_use_exp) begin
                if (s_b_n[0] != p5_exp_b[0] || s_b_n[1] != p5_exp_b[1])
                    p5_fail($sformatf("B count %0d/%0d want %0d/%0d",
                                      s_b_n[1], s_b_n[0], p5_exp_b[1], p5_exp_b[0]));
                if (int'(tgt_neffect[0]) != p5_exp_eff[0] || int'(tgt_neffect[1]) != p5_exp_eff[1])
                    p5_fail($sformatf("effect %0d/%0d want %0d/%0d",
                                      tgt_neffect[1], tgt_neffect[0], p5_exp_eff[1], p5_exp_eff[0]));
            end
            if (p5_check_early != 0 && p4_pre_ok) begin
                for (int d = 0; d < 2; d++) begin
                    if (corr_n[d] < 1 || !corr_b_done[d][0] || !corr_mw_done[d][0] || corr_effect[d][0] < 0)
                        p5_fail($sformatf("slot0 correlation missing die %0d", d));
                    else if (p5_check_early == 1 && !(corr_b[d][0] < corr_effect[d][0]))
                        p5_fail($sformatf("local B is not before the target effect die %0d", d));
                    else if (p5_check_early == 2 && !(corr_b[d][0] > corr_effect[d][0]))
                        p5_fail($sformatf("local B is not after the target effect die %0d", d));
                end
            end
            if (p5_need_delta0) begin
                if (!pulse_seen[0] || rev_abd_cyc[0] != pulse_cyc[0] ||
                    !pulse_seen[1] || rev_abd_cyc[1] != pulse_cyc[1])
                    p5_fail($sformatf("same-edge delta %0d/%0d", delta1, delta0));
            end
            if (p5_need_delta_pos && !(delta0 > 0))
                p5_fail($sformatf("delayed abandon delta die0 %0d", delta0));
            if (p5_expect_old >= 0 && (old_resp_after[0] != p5_expect_old || old_resp_after[1] != p5_expect_old))
                p5_fail($sformatf("old_b %0d/%0d want %0d", old_resp_after[1], old_resp_after[0], p5_expect_old));
            if (p5_expect_new_min >= 0 && (new_resp_after[0] < p5_expect_new_min || new_resp_after[1] < p5_expect_new_min))
                p5_fail($sformatf("new_b %0d/%0d want >= %0d", new_resp_after[1], new_resp_after[0], p5_expect_new_min));
        end else if (p5_judge == "uni") begin
            if (!p4_pre_ok) p5_fail("precondition was not reached");
            if (p4_progress != "fail")
                p5_fail("unilateral recovery completed the bounded write");
            if (int'(tgt_neffect[0]) != p5_eff_mark[0] || int'(tgt_neffect[1]) != p5_eff_mark[1])
                p5_fail("target effect changed on the unilateral run");
            if (!pulse_seen[0] || rev_abd_cyc[0] != pulse_cyc[0])
                p5_fail("die 0 abandon was not the software-reset edge");
            if (pulse_seen[1])
                p5_fail("die 1 observed a software reset");
        end else begin
            p5_fail($sformatf("unknown judge %s", p5_judge));
        end

        if (p5_early_word[0] && p5_early_word[15] && p5_judge == "complete" && !p5_did_reset) begin
            for (int d = 0; d < 2; d++) begin
                for (int k = 0; k < corr_n[d]; k++) begin
                    if (corr_b_done[d][k] && corr_mw_done[d][k] && corr_effect[d][k] >= 0 &&
                        !(corr_b[d][k] < corr_effect[d][k]))
                        p5_fail($sformatf("early order die %0d slot %0d", d, k));
                end
            end
        end

        if ((p5_judge == "uni" || p5_judge == "delay") && p5_bad == 0 && p4_pre_ok)
            verdict = "RECORDED";
        else if (p5_bad == 0 && p4_pre_ok && (p5_judge == "complete" || p5_judge == "delay"))
            verdict = "HELD";
        else
            verdict = "DISCREPANCY";
        if (p5_judge == "delay" && p5_bad == 0 && p4_pre_ok)
            verdict = "RECORDED";
        if (p4_pre_ok) pre_s = "ok";
        else pre_s = "fail";

        $display("F5_SLVERR b=%0d/%0d r=%0d/%0d exemption=unresolved",
                 slverr_b[0], slverr_b[1], slverr_r[0], slverr_r[1]);
        $display("F5_SPLIT local_b=%0d/%0d effect=%0d/%0d bytes=%0d/%0d observer_b=%0d/%0d observer_eff=%0d/%0d",
                 s_b_n[0], s_b_n[1], tgt_neffect[0], tgt_neffect[1],
                 tgt_bytes[0], tgt_bytes[1],
                 corr_n[0] > 0 ? corr_b[0][0] : -1, corr_n[1] > 0 ? corr_b[1][0] : -1,
                 corr_n[0] > 0 ? corr_effect[0][0] : -1, corr_n[1] > 0 ? corr_effect[1][0] : -1);
        $display("F5_PINS cancel=%b/%b stallreq=%b/%b sideband_nz=%0d occ_max=%0d chk=%0d/%0d",
                 pl_cancel[0], pl_cancel[1], pl_stallreq[0], pl_stallreq[1],
                 p5_sideband_nz, max_occ, chk_viol[0], chk_viol[1]);
        $display("F5_SUM scn=%s judge=%s contract=%s timing=%s pre=%s progress=%s verdict=%s bad=%0d delta=%0d/%0d old_b=%0d/%0d new_b=%0d/%0d late=%0d/%0d effect=%0d/%0d wbeat=%0d/%0d b_hs=%0d/%0d int_wdt=%b/%b int_early=%b/%b slverr_b=%0d/%0d slverr_r=%0d/%0d chk=%0d/%0d sideband_nz=%0d",
                 scn, p5_judge, p4_contract, p5_timing,
                 pre_s, p4_progress, verdict, p5_bad,
                 delta0, delta1, old_resp_after[0], old_resp_after[1],
                 new_resp_after[0], new_resp_after[1], late_b[0], late_b[1],
                 tgt_neffect[0], tgt_neffect[1], m_wbeat_n[0], m_wbeat_n[1],
                 s_b_n[0], s_b_n[1], int_wdt[0], int_wdt[1], int_early[0], int_early[1],
                 slverr_b[0], slverr_b[1], slverr_r[0], slverr_r[1],
                 chk_viol[0], chk_viol[1], p5_sideband_nz);
        if (p5_did_reset) finish_rst();
        else begin
            $display("F5_DONE");
            $finish;
        end
    endtask

    task automatic p5_post(input logic [9:0] id, input logic [63:0] a0, input logic [63:0] a1);
        int b0, b1, w0, w1, guard;
        b0 = s_b_n[0];
        b1 = s_b_n[1];
        w0 = tgt_wlast[0];
        w1 = tgt_wlast[1];
        s_write(0, id, a0, 8'd0);
        s_write(1, id, a1, 8'd0);
        p5_wait_b(0, b0 + 1);
        p5_wait_b(1, b1 + 1);
        guard = 0;
        while ((tgt_wlast[0] < w0 + 1 || tgt_wlast[1] < w1 + 1) && guard < 20000) begin
            @(posedge clk);
            guard++;
        end
        if (tgt_wlast[0] < w0 + 1 || tgt_wlast[1] < w1 + 1)
            p5_fail("post-recovery write did not reach both targets");
        else
            p5_rd(id, a0, a1, 8'd0);
        if ((s_b_n[0] - b0) < 1 || (s_b_n[1] - b1) < 1)
            p4_progress = "fail";
        $display("F5_POST b_delta=%0d/%0d wlast=%0d/%0d effect=%0d/%0d",
                 s_b_n[1] - b1, s_b_n[0] - b0, tgt_wlast[1], tgt_wlast[0],
                 tgt_neffect[1], tgt_neffect[0]);
    endtask

    task automatic p5_expect_complete(input int b0, input int b1, input int e0, input int e1);
        p5_use_exp = 1'b1;
        p5_exp_b[0] = b0;
        p5_exp_b[1] = b1;
        p5_exp_eff[0] = e0;
        p5_exp_eff[1] = e1;
    endtask

    task automatic p5_one(input logic [9:0] id, input logic [7:0] len, input int early_sel);
        int beats;
        beats = int'(len) + 1;
        p5_wr(id, 64'h1000, 64'h8000, len);
        p5_wait_b(0, 1);
        p5_wait_b(1, 1);
        begin
            int guard;
            guard = 0;
            while ((tgt_wlast[0] < 1 || tgt_wlast[1] < 1) && guard < 20000) begin
                @(posedge clk);
                guard++;
            end
            if (tgt_wlast[0] < 1 || tgt_wlast[1] < 1)
                p5_fail("target WLAST did not complete the issued burst");
        end
        p5_rd(id, 64'h1000, 64'h8000, len);
        p5_check_early = early_sel;
        p5_expect_complete(1, 1, beats, beats);
    endtask

    task automatic p5_ids();
        int nb;
        s_bready[0] <= 1'b0;
        s_write(0, 10'd7, 64'h1000, 8'd0);
        s_write(0, 10'd7, 64'h1400, 8'd0);
        s_write(0, 10'd1, 64'h1800, 8'd0);
        s_write(0, 10'd3, 64'h1C00, 8'd0);
        nb = s_b_n[0];
        @(negedge clk);
        s_bready[0] <= 1'b1;
        while (s_b_n[0] < nb + 4) begin
            @(posedge clk);
            if (s_bvalid[0] && s_bready[0])
                $display("F5_BORD die=0 id=%0h resp=%0h cyc=%0d", s_bid[0], s_bresp[0], cyc);
        end
        s_write(1, 10'd2, 64'h8000, 8'd0);
        p5_wait_b(1, 1);
        s_read(0, 10'd7, 64'h1000, 8'd0);
        s_read(0, 10'd7, 64'h1400, 8'd0);
        s_read(0, 10'd1, 64'h1800, 8'd0);
        s_read(0, 10'd3, 64'h1C00, 8'd0);
        s_read(1, 10'd2, 64'h8000, 8'd0);
        p5_wait_r(0, 4);
        p5_wait_r(1, 1);
        if (corr_n[0] < 4 || corr_id[0][0] != 10'd7 || corr_id[0][1] != 10'd7 ||
            corr_id[0][2] != 10'd1 || corr_id[0][3] != 10'd3)
            p5_fail("die 0 accept order was not ID 7, 7, 1, 3");
        else if (!(corr_b_done[0][0] && corr_b_done[0][1] && corr_b[0][0] < corr_b[0][1] &&
                   corr_effect[0][0] >= 0 && corr_effect[0][1] >= 0 &&
                   corr_effect[0][0] < corr_effect[0][1]))
            p5_fail("same-ID local completions or target effects are not in accept order");
        else
            p5_pass("same-ID order held and the two other IDs completed");
        // Die 0 issued 4 writes, so die 1's memory counts 4. Die 1 issued 1.
        p5_expect_complete(4, 1, 1, 4);
    endtask

    task automatic p5_buf_full();
        int n0, n1;
        bit got, stuck, hit_ready, hit_pipe;
        string wall;
        n0 = 0;
        n1 = 0;
        hit_ready = 1'b0;
        hit_pipe = 1'b0;
        hold_deliver = 1'b1;
        for (int i = 0; i < 32; i++) begin
            try_aw_w(0, i[9:0], 64'h1000 + i*64'h40, got, stuck);
            if (stuck) begin
                hit_ready = 1'b1;
                hold_deliver = 1'b0;
                finish_stuck_w(0);
            end else if (got) n0++;
            else hit_ready = 1'b1;
            if (!stuck) begin
                try_aw_w(1, i[9:0], 64'h8000 + i*64'h40, got, stuck);
                if (stuck) begin
                    hit_ready = 1'b1;
                    hold_deliver = 1'b0;
                    finish_stuck_w(1);
                end else if (got) n1++;
                else hit_ready = 1'b1;
            end
            if (wire_occ[0] >= 16 || wire_occ[1] >= 16) hit_pipe = 1'b1;
            $display("F5_FILL i=%0d n=%0d/%0d occ=%0d/%0d ost=%0d",
                     i, n0, n1, wire_occ[0], wire_occ[1], max_ost);
            if (hit_ready || hit_pipe) break;
        end
        hold_deliver = 1'b0;
        if (max_occ >= 16) wall = "pipe";
        else if (hit_ready) wall = "ready";
        else wall = "none";
        $display("F5_FULL wall=%s occ_max=%0d n=%0d/%0d aw=%0d/%0d",
                 wall, max_occ, n0, n1, s_aw_n[0], s_aw_n[1]);
        if (wall == "none")
            p5_fail("neither pipe occupancy nor a refused AW or W showed a full buffer");
        else if (wall == "pipe")
            p5_pass("pipe occupancy reached the profile depth of 16");
        else
            p5_pass("AW or W was refused while delivery was held");
        p5_wait_b(0, s_aw_n[0]);
        p5_wait_b(1, s_aw_n[1]);
        if (s_wlast_n[0] != s_aw_n[0] || s_wlast_n[1] != s_aw_n[1])
            p5_fail("an accepted AW did not reach WLAST after the hold was released");
        p5_use_exp = 1'b1;
        p5_exp_b[0] = s_aw_n[0];
        p5_exp_b[1] = s_aw_n[1];
        p5_exp_eff[0] = m_wbeat_n[0];
        p5_exp_eff[1] = m_wbeat_n[1];
    endtask

    task automatic p5_random();
        int seed, nops, cut, nwr, nrd;
        int unsigned state;
        int kind, id, slot, stall;
        bit written [0:3];
        seed = 1;
        nops = 6;
        cut = 6;
        void'($value$plusargs("p5_seed=%d", seed));
        void'($value$plusargs("p5_n=%d", nops));
        void'($value$plusargs("p5_cut=%d", cut));
        if ($test$plusargs("p5_early")) p5_early_word = 32'h0000_8001;
        state = seed;
        nwr = 0;
        nrd = 0;
        for (int s = 0; s < 4; s++) written[s] = 1'b0;
        $display("F5_RAND seed=%0d n=%0d cut=%0d early=%h", seed, nops, cut, p5_early_word);
        $display("F5_RAND_NOTE count is the length of this seeded sequence, not a reliability estimate");
        p5_bringup();
        if (p5_bad != 0) return;
        for (int i = 0; i < nops && i < cut; i++) begin
            state = state * 32'h41C64E6D + 32'h3039;
            kind = int'((state >> 16) % 3);
            state = state * 32'h41C64E6D + 32'h3039;
            id = int'((state >> 16) % 4);
            state = state * 32'h41C64E6D + 32'h3039;
            slot = int'((state >> 16) % 4);
            state = state * 32'h41C64E6D + 32'h3039;
            stall = int'((state >> 16) % 5);
            if (kind == 2 && !written[slot]) kind = 0;
            $display("F5_OP i=%0d kind=%0d id=%0d slot=%0d stall=%0d", i, kind, id, slot, stall);
            if (stall != 0) begin
                s_bready[0] <= 1'b0;
                s_bready[1] <= 1'b0;
                repeat (stall) @(posedge clk);
                @(negedge clk);
                s_bready[0] <= 1'b1;
                s_bready[1] <= 1'b1;
            end
            if (kind == 0) begin
                p5_wr(id[9:0], 64'h1000 + slot*64'h400, 64'h8000 + slot*64'h400, 8'd0);
                written[slot] = 1'b1;
                nwr++;
            end else if (kind == 1) begin
                p5_wr(id[9:0], 64'h1000 + slot*64'h400, 64'h8000 + slot*64'h400, 8'd3);
                written[slot] = 1'b1;
                nwr++;
            end else begin
                s_read(0, id[9:0], 64'h1000 + slot*64'h400, 8'd0);
                s_read(1, id[9:0], 64'h8000 + slot*64'h400, 8'd0);
                nrd++;
            end
        end
        p5_wait_b(0, s_wlast_n[0]);
        p5_wait_b(1, s_wlast_n[1]);
        if (nrd != 0) begin
            p5_wait_r(0, nrd);
            p5_wait_r(1, nrd);
        end
        p5_use_exp = 1'b1;
        p5_exp_b[0] = s_wlast_n[0];
        p5_exp_b[1] = s_wlast_n[1];
        p5_exp_eff[0] = m_wbeat_n[0];
        p5_exp_eff[1] = m_wbeat_n[1];
    endtask

    task automatic run_phase5();
        int spins;
        p5_bad = 0;
        p5_judge = "complete";
        p5_timing = "none";
        p5_did_reset = 1'b0;
        p5_need_delta0 = 1'b0;
        p5_need_delta_pos = 1'b0;
        p5_expect_old = -1;
        p5_expect_new_min = -1;
        p5_check_early = 0;
        p5_use_exp = 1'b0;
        p5_early_word = 32'h0;
        p5_arm_wdt = 1'b0;
        p5_wdt_thr = 32'd64;
        $display("F5_FAIR ready returns, the link is Active, a compliant reset abandons both agents on the software-reset edge, and the wait bound is 20000 core cycles. A ready that stays low is a stall, not a progress proof.");
        $display("F5_ABSENT crc=1 replay=1 flit_cancel=1 stallreq=1");
        if (scn == "f_early1" || scn == "f_early_before" || scn == "f_early_after" || scn == "f_wdt_early")
            p5_early_word = 32'h0000_8001;
        if (scn == "f_wdt_before" || scn == "f_wdt_after")
            p5_early_word = 32'h0001_0000;
        if (scn == "f_wdt_early")
            p5_early_word = 32'h0001_8001;
        if (scn == "f_wdt_before" || scn == "f_wdt_after" || scn == "f_wdt_early")
            p5_arm_wdt = 1'b1;
        if (scn == "f_viol_uni") p5_judge = "uni";
        if (scn == "f_viol_delay") p5_judge = "delay";
        if (scn == "f_random") begin
            p5_random();
            p5_finish();
        end
        p5_bringup();
        if (p5_bad != 0) begin
            p5_finish();
        end else if (scn == "f_early0") begin
            p5_one(10'd0, 8'd0, 2);
        end else if (scn == "f_early1") begin
            p5_one(10'd0, 8'd0, 1);
        end else if (scn == "f_multi") begin
            p5_one(10'd1, 8'd3, 2);
        end else if (scn == "f_ids") begin
            p5_ids();
        end else if (scn == "f_reissue") begin
            p5_wr(10'd1, 64'h1000, 64'h8000, 8'd0);
            p5_wait_b(0, 1);
            p5_wait_b(1, 1);
            p5_wr(10'd1, 64'h1000, 64'h8000, 8'd0);
            p5_wait_b(0, 2);
            p5_wait_b(1, 2);
            p5_rd(10'd1, 64'h1000, 64'h8000, 8'd0);
            if (peek_byte(1, 16'h1000) !== exp_byte(64'h1000, 0, 0) ||
                peek_byte(0, 16'h8000) !== exp_byte(64'h8000, 0, 0))
                p5_fail("idempotent image is not the stored beat");
            else
                p5_pass("byte image matches one store; the counter counts both writes");
            $display("F5_RETRY kind=software_reissue link_replay=absent");
            p5_expect_complete(2, 2, 2, 2);
        end else if (scn == "f_buf_near") begin
            p5_one(10'd0, 8'd0, 2);
            $display("F5_OCC max=%0d now=%0d/%0d", max_occ, wire_occ[1], wire_occ[0]);
        end else if (scn == "f_buf_full") begin
            p5_buf_full();
        end else if (scn == "f_bp_local") begin
            s_bready[0] <= 1'b0;
            s_bready[1] <= 1'b0;
            fork
                p5_wr(10'd4, 64'h1000, 64'h8000, 8'd0);
                begin
                    int guard;
                    logic [9:0] id0, id1;
                    logic [1:0] rsp0, rsp1;
                    guard = 0;
                    while (!(s_bvalid[0] === 1'b1 && s_bvalid[1] === 1'b1) && guard < 20000) begin
                        @(posedge clk);
                        guard++;
                    end
                    if (!(s_bvalid[0] === 1'b1 && s_bvalid[1] === 1'b1))
                        p5_fail("local B was not offered on both dies");
                    else begin
                        id0 = s_bid[0];
                        id1 = s_bid[1];
                        rsp0 = s_bresp[0];
                        rsp1 = s_bresp[1];
                        for (int i = 0; i < 40; i++) begin
                            @(posedge clk);
                            if (!s_bvalid[0] || !s_bvalid[1] || s_bid[0] !== id0 || s_bid[1] !== id1 ||
                                s_bresp[0] !== rsp0 || s_bresp[1] !== rsp1)
                                p5_fail("local B payload changed or fell during the ready-low hold");
                        end
                        @(negedge clk);
                        s_bready[0] <= 1'b1;
                        s_bready[1] <= 1'b1;
                    end
                end
            join
            p5_wait_b(0, 1);
            p5_wait_b(1, 1);
            p5_rd(10'd4, 64'h1000, 64'h8000, 8'd0);
            p5_expect_complete(1, 1, 1, 1);
        end else if (scn == "f_bp_remote") begin
            mem_stall_arm = 1'b1;
            mem_w_stall_n = 16'd40;
            p5_one(10'd8, 8'd0, 2);
        end else if (scn == "f_bp_trdy") begin
            force_trdy_low = 1'b1;
            fork
                p5_wr(10'd6, 64'h1000, 64'h8000, 8'd0);
                begin
                    repeat (40) @(posedge clk);
                    force_trdy_low = 1'b0;
                end
            join
            if (n_trdy_block[0] == 0 && n_trdy_block[1] == 0)
                p5_fail("pl_trdy low produced no blocked presentation");
            p5_wait_b(0, 1);
            p5_wait_b(1, 1);
            p5_rd(10'd6, 64'h1000, 64'h8000, 8'd0);
            p5_expect_complete(1, 1, 1, 1);
        end else if (scn == "f_delay_ret") begin
            mem_hold_b[0] = 1'b1;
            mem_hold_b[1] = 1'b1;
            p5_wr(10'd5, 64'h1000, 64'h8000, 8'd0);
            spins = 0;
            while (!(tgt_wlast[0] >= 1 && tgt_wlast[1] >= 1 && tgt_bq[0] >= 1 && tgt_bq[1] >= 1 &&
                     s_b_n[0] == 0 && s_b_n[1] == 0) && spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(tgt_wlast[0] >= 1 && tgt_bq[0] >= 1 && s_b_n[0] == 0 &&
                     int'(tgt_neffect[0]) == 1 && int'(tgt_neffect[1]) == 1,
                     "target executed and B is still queued");
            if (p4_pre_ok) begin
                mem_hold_b[0] = 1'b0;
                mem_hold_b[1] = 1'b0;
                p5_wait_b(0, 1);
                p5_wait_b(1, 1);
                p5_rd(10'd5, 64'h1000, 64'h8000, 8'd0);
                p5_expect_complete(1, 1, 1, 1);
            end
        end else if (scn == "f_lost_before" || scn == "f_linkerror") begin
            hold_deliver = 1'b1;
            p5_wr(10'd4, 64'h1000, 64'h8000, 8'd0);
            spins = 0;
            while (!((wire_occ[0] != 0 || wire_occ[1] != 0) && m_aw_n[0] == 0 && m_aw_n[1] == 0) && spins < 5000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(wire_occ[0] != 0 && wire_occ[1] != 0 && m_aw_n[0] == 0 && m_aw_n[1] == 0 &&
                     int'(tgt_neffect[0]) == 0 && int'(tgt_neffect[1]) == 0,
                     "beat held in the pipe before the target accepts AW");
            if (p4_pre_ok) begin
                p5_recover_same(scn == "f_linkerror");
                hold_deliver = 1'b0;
                post_traffic(10'd4, 64'h1800, 64'h8800);
                if (peek_byte(1, 16'h1000) !== 8'h00 || peek_byte(0, 16'h8000) !== 8'h00)
                    p5_fail("a write discarded before the target still changed a byte");
                p5_expect_old = 0;
                p5_expect_new_min = 1;
                p5_expect_complete(1, 1, 1, 1);
            end
        end else if (scn == "f_lost_after" || scn == "f_viol_delay") begin
            mem_hold_b[0] = 1'b1;
            mem_hold_b[1] = 1'b1;
            p5_wr(10'd5, 64'h1000, 64'h8000, 8'd0);
            spins = 0;
            while (!(tgt_wlast[0] >= 1 && tgt_wlast[1] >= 1 && tgt_bq[0] >= 1 && tgt_bq[1] >= 1 &&
                     s_b_n[0] == 0) && spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(int'(tgt_neffect[0]) == 1 && int'(tgt_neffect[1]) == 1 && s_b_n[0] == 0 && tgt_bq[0] >= 1,
                     "target executed, local B not yet accepted");
            if (p4_pre_ok) begin
                if (scn == "f_viol_delay") begin
                    p5_did_reset = 1'b1;
                    p5_need_delta_pos = 1'b1;
                    p5_timing = "delayed";
                    p4_class = "B";
                    p4_contract = "violates";
                    p5_eff_mark[0] = tgt_neffect[0];
                    p5_eff_mark[1] = tgt_neffect[1];
                    recover_link(1'b0, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b0);
                end else begin
                    p5_recover_same(1'b0);
                end
                mem_hold_b[0] = 1'b0;
                mem_hold_b[1] = 1'b0;
                post_traffic(10'd5, 64'h1400, 64'h8400);
                if (peek_byte(1, 16'h1000) !== exp_byte(64'h1000, 0, 0))
                    p5_fail("bytes written before the reset did not remain");
                p5_expect_old = 0;
                p5_expect_new_min = 1;
                p5_expect_complete(1, 1, 2, 2);
            end
        end else if (scn == "f_early_before") begin
            force_trdy_low = 1'b1;
            p5_wr(10'd9, 64'h1000, 64'h8000, 8'd0);
            p5_wait_b(0, 1);
            p5_wait_b(1, 1);
            note_pre(s_b_n[0] >= 1 && int'(tgt_neffect[0]) == 0 && int'(tgt_neffect[1]) == 0 &&
                     corr_b_done[0][0] && !corr_mw_done[0][0],
                     "local B accepted, target effect has not happened");
            if (p4_pre_ok) begin
                p5_recover_same(1'b0);
                force_trdy_low = 1'b0;
                p5_post(10'd9, 64'h1400, 64'h8400);
                if (peek_byte(1, 16'h1000) !== 8'h00 || peek_byte(0, 16'h8000) !== 8'h00)
                    p5_fail("early local B was followed by a target write that the reset was supposed to precede");
                p5_expect_old = 0;
                p5_expect_new_min = 1;
                p5_expect_complete(2, 2, 1, 1);
            end
        end else if (scn == "f_early_after") begin
            p5_wr(10'd3, 64'h1000, 64'h8000, 8'd0);
            p5_wait_b(0, 1);
            p5_wait_b(1, 1);
            spins = 0;
            while (!(tgt_wlast[0] >= 1 && tgt_wlast[1] >= 1) && spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(corr_b_done[0][0] && corr_mw_done[0][0] && corr_b[0][0] < corr_effect[0][0] &&
                     int'(tgt_neffect[0]) == 1 && int'(tgt_neffect[1]) == 1,
                     "early local B and the target effect have both happened");
            if (p4_pre_ok) begin
                p5_recover_same(1'b0);
                p5_post(10'd3, 64'h1000, 64'h8000);
                $display("F5_RETRY kind=software_reissue_after_reset link_replay=absent");
                p5_expect_old = 0;
                p5_expect_new_min = 1;
                p5_expect_complete(2, 2, 2, 2);
            end
        end else if (scn == "f_mid") begin
            s_write_partial(0, 10'd2, 64'h1000, 8'd3, 1);
            s_write_partial(1, 10'd2, 64'h8000, 8'd3, 1);
            note_pre(s_wlast_n[0] == 0 && s_aw_n[0] >= 1 && int'(tgt_neffect[0]) == 0 &&
                     int'(tgt_neffect[1]) == 0,
                     "one data beat accepted locally, no target effect");
            if (p4_pre_ok) begin
                p5_recover_same(1'b0);
                post_traffic(10'd2, 64'h1800, 64'h8800);
                if (peek_byte(1, 16'h1000) !== 8'h00 || peek_byte(0, 16'h8000) !== 8'h00)
                    p5_fail("partial burst wrote a target byte");
                p5_expect_old = 0;
                p5_expect_new_min = 1;
                p5_expect_complete(1, 1, 1, 1);
            end
        end else if (scn == "f_retrain") begin
            hold_deliver = 1'b1;
            p5_wr(10'd6, 64'h1000, 64'h8000, 8'd0);
            spins = 0;
            while (!(wire_occ[0] != 0 && wire_occ[1] != 0) && spins < 5000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(wire_occ[0] != 0 && wire_occ[1] != 0 && int'(tgt_neffect[0]) == 0,
                     "pipe holding the beat, target has not executed");
            if (p4_pre_ok) begin
                p5_did_reset = 1'b1;
                p5_timing = "retrain";
                recover_retrain();
                hold_deliver = 1'b0;
                p5_wait_b(0, 1);
                p5_wait_b(1, 1);
                p5_rd(10'd6, 64'h1000, 64'h8000, 8'd0);
                $display("F5_RETRY kind=profile_pipe_retain link_replay=absent");
                p5_expect_old = 1;
                p5_expect_new_min = 0;
                p5_expect_complete(1, 1, 1, 1);
            end
        end else if (scn == "f_core") begin
            s_bready[0] <= 1'b0;
            s_bready[1] <= 1'b0;
            p5_wr(10'd7, 64'h1000, 64'h8000, 8'd0);
            spins = 0;
            while (!(s_bvalid[0] && s_bvalid[1] && tgt_wlast[0] >= 1 && tgt_wlast[1] >= 1) && spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(s_bvalid[0] && s_bvalid[1] && !s_bready[0] && int'(tgt_neffect[0]) == 1,
                     "B held at the S port after the target write");
            if (p4_pre_ok) begin
                p5_did_reset = 1'b1;
                p5_timing = "core";
                p5_eff_mark[0] = tgt_neffect[0];
                p5_eff_mark[1] = tgt_neffect[1];
                recover_core();
                s_bready[0] <= 1'b1;
                s_bready[1] <= 1'b1;
                @(negedge clk);
                post_traffic(10'd7, 64'h1400, 64'h8400);
                p5_expect_old = 0;
                p5_expect_new_min = 1;
                p5_expect_complete(1, 1, 2, 2);
            end
        end else if (scn == "f_wdt_before") begin
            force_trdy_low = 1'b1;
            p5_wr(10'd1, 64'h1000, 64'h8000, 8'd0);
            note_pre(s_wlast_n[0] >= 1 && s_b_n[0] == 0 && int'(tgt_neffect[0]) == 0,
                     "local write accepted, no B and no target effect");
            if (p4_pre_ok) begin
                p5_wdt_idle(120, 0, 0, 0);
                p5_recover_same(1'b0);
                post_traffic(10'd1, 64'h1400, 64'h8400);
                p5_expect_old = 0;
                p5_expect_new_min = 1;
                p5_expect_complete(1, 1, 1, 1);
            end
        end else if (scn == "f_wdt_after") begin
            mem_hold_b[0] = 1'b1;
            mem_hold_b[1] = 1'b1;
            p5_wr(10'd1, 64'h1000, 64'h8000, 8'd0);
            spins = 0;
            while (!(tgt_wlast[0] >= 1 && tgt_bq[0] >= 1 && s_b_n[0] == 0 &&
                     int'(tgt_neffect[0]) == 1) && spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(int'(tgt_neffect[0]) == 1 && s_b_n[0] == 0 && tgt_bq[0] >= 1,
                     "target executed, local B not accepted");
            if (p4_pre_ok) begin
                p5_wdt_idle(120, 0, 1, 1);
                p5_recover_same(1'b0);
                mem_hold_b[0] = 1'b0;
                mem_hold_b[1] = 1'b0;
                post_traffic(10'd1, 64'h1400, 64'h8400);
                if (peek_byte(1, 16'h1000) !== exp_byte(64'h1000, 0, 0))
                    p5_fail("watchdog recovery removed a byte the target had stored");
                p5_expect_old = 0;
                p5_expect_new_min = 1;
                p5_expect_complete(1, 1, 2, 2);
            end
        end else if (scn == "f_wdt_early") begin
            force_trdy_low = 1'b1;
            p5_wr(10'd1, 64'h1000, 64'h8000, 8'd0);
            p5_wait_b(0, 1);
            p5_wait_b(1, 1);
            note_pre(s_b_n[0] == 1 && int'(tgt_neffect[0]) == 0 && int'(tgt_neffect[1]) == 0,
                     "early local B accepted, target effect has not happened");
            if (p4_pre_ok) begin
                p5_wdt_idle(120, 1, 0, 0);
                p5_recover_same(1'b0);
                p5_post(10'd1, 64'h1400, 64'h8400);
                if (peek_byte(1, 16'h1000) !== 8'h00)
                    p5_fail("early-acked address changed");
                p5_expect_old = 0;
                p5_expect_new_min = 1;
                p5_expect_complete(2, 2, 1, 1);
            end
        end else if (scn == "f_viol_uni") begin
            mem_hold_b[0] = 1'b1;
            mem_hold_b[1] = 1'b1;
            p5_wr(10'd3, 64'h1000, 64'h8000, 8'd0);
            spins = 0;
            while (!(tgt_wlast[0] >= 1 && tgt_wlast[1] >= 1 && tgt_bq[0] >= 1 && tgt_bq[1] >= 1) &&
                   spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(int'(tgt_neffect[0]) == 1 && int'(tgt_neffect[1]) == 1 && tgt_bq[0] >= 1,
                     "both targets executed and are holding B");
            if (p4_pre_ok) begin
                p5_did_reset = 1'b1;
                p5_timing = "same_edge";
                p4_class = "B";
                p4_contract = "violates";
                p5_eff_mark[0] = tgt_neffect[0];
                p5_eff_mark[1] = tgt_neffect[1];
                arm_edge(1'b1, 1'b0, 1'b1, 1'b0);
                recover_link(1'b0, 1'b1, 1'b0, 1'b1, 1'b0, 1'b1, 1'b0, 1'b1, 1'b0);
                mem_hold_b[0] = 1'b0;
                mem_hold_b[1] = 1'b0;
                post_traffic(10'd3, 64'h1400, 64'h8400);
            end
        end else begin
            p5_fail($sformatf("unknown scenario %s", scn));
        end
        p5_finish();
    endtask
