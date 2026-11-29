// Phase 4 recovery sequences for the pair bench.
// Included inside tb_aou_pair. The wire commands are oca_fdi_wire_v1 events,
// not a UCIe replay path. Participant abandon is a testbench recovery action.

    int unsigned p4_guard;
    string p4_pre, p4_verdict, p4_progress, p4_contract, p4_class, p4_seq;
    int p4_pre_ok;
    int p4_abandon_cyc;
    int p4_bvalid_down [1:0];
    int p4_fsm_down [1:0];
    int p4_bytes_pre [1:0];
    int p4_disc_pre [1:0];
    int p4_occ_pre [1:0];
    int p4_before_b_hs [1:0];
    int p4_before_b_offer [1:0];
    int p4_before_r_hs [1:0];
    int p4_before_r_offer [1:0];

    function automatic logic [7:0] peek_byte(input int d, input logic [15:0] addr);
        if (d == 0) peek_byte = g_die[0].u_mem.mem[addr];
        else        peek_byte = g_die[1].u_mem.mem[addr];
    endfunction

    task automatic fire_cmd(input logic [2:0] cmd, input logic [1:0] mask);
        int guard;
        @(negedge clk);
        wire_cmd <= cmd;
        wire_cmd_mask <= mask;
        wire_cmd_req <= 1'b1;
        guard = 0;
        while (wire_cmd_done !== 1'b1) begin
            @(posedge clk);
            guard++;
            if (guard > 20000) begin
                $display("OBS cmd %0d timeout wire_st %0d/%0d", cmd, wire_fsm[0], wire_fsm[1]);
                break;
            end
        end
        @(negedge clk);
        wire_cmd_req <= 1'b0;
        @(posedge clk);
    endtask

    task automatic pulse_abandon(input bit g0, input bit g1, input bit t0, input bit t1);
        @(negedge clk);
        abd_mgr[0] <= g0;
        abd_mgr[1] <= g1;
        mem_abandon[0] <= t0;
        mem_abandon[1] <= t1;
        @(posedge clk);
        p4_abandon_cyc = cyc;
        @(negedge clk);
        abd_mgr[0] <= 1'b0;
        abd_mgr[1] <= 1'b0;
        mem_abandon[0] <= 1'b0;
        mem_abandon[1] <= 1'b0;
        @(posedge clk);
    endtask

    task automatic reprogram(input bit d0, input bit d1, input bit early);
        logic [31:0] rd;
        if (d0) begin
            apb_write(0, 32'h0014, 32'h0000_3210);
            if (early) apb_write(0, 32'h0028, 32'h0000_8001);
            if (p5_cfg_on) begin
                apb_write(0, 32'h0028, p5_early_word);
                if (p5_arm_wdt) apb_write(0, 32'h0080, p5_wdt_thr);
                apb_read(0, 32'h0028, rd);
                $display("F5_CFG die=0 reg28=%h", rd);
            end
            apb_read(0, 32'h0004, rd);
            $display("RST_CFG die=0 con0=%h", rd);
        end
        if (d1) begin
            apb_write(1, 32'h0014, 32'h0000_3210);
            if (early) apb_write(1, 32'h0028, 32'h0000_8001);
            if (p5_cfg_on) begin
                apb_write(1, 32'h0028, p5_early_word);
                if (p5_arm_wdt) apb_write(1, 32'h0080, p5_wdt_thr);
                apb_read(1, 32'h0028, rd);
                $display("F5_CFG die=1 reg28=%h", rd);
            end
            apb_read(1, 32'h0004, rd);
            $display("RST_CFG die=1 con0=%h", rd);
        end
    endtask

    task automatic reactivate();
        fork
            activate_die(0, 1'b1, 1'b0);
            activate_die(1, 1'b0, 1'b0);
        join
        $display("RST_ACT en=%b%b dis=%b%b cyc=%0d/%0d",
                 act_en_pin[1], act_en_pin[0], act_dis_pin[1], act_dis_pin[0],
                 act_en_cyc[1], act_en_cyc[0]);
    endtask

    // Documented LinkReset or LinkError recovery.
    // LinkReset discards the wire pipe when the command is taken.
    // LinkError retains the pipe until ToReset, and the bring-up controller
    // stays in LinkError until AOU_SW_RESET has been seen and pl_state is Reset.
    // Abandon of managers and memories is the integrator recovery. It is applied
    // when the APB write returns, which is after the one-cycle pulse.
    task automatic recover_link(input bit is_error, input bit sw0, input bit sw1,
                               input bit g0, input bit g1, input bit t0, input bit t1,
                               input bit do_act, input bit early_cfg);
        logic [31:0] rd;
        int fsm_wait;
        epoch_cyc = cyc;
        seq_win = 1'b1;
        p4_seq = is_error ? "linkerror" : "linkreset";
        if (is_error) fire_cmd(3'd2, 2'b11);
        else          fire_cmd(3'd1, 2'b11);
        repeat (6) @(posedge clk);
        p4_fsm_down[0] = fdi_fsm[0];
        p4_fsm_down[1] = fdi_fsm[1];
        p4_bvalid_down[0] = s_bvalid[0];
        p4_bvalid_down[1] = s_bvalid[1];
        p4_occ_pre[0] = wire_occ[0];
        p4_occ_pre[1] = wire_occ[1];
        $display("RST_DOWN seq=%s fsm=%h/%h bvalid=%b%b occ=%0d/%0d discard=%0d/%0d int_down=%b%b lp_valid=%b%b pl_trdy=%b%b cyc=%0d",
                 p4_seq, fdi_fsm[1], fdi_fsm[0], s_bvalid[1], s_bvalid[0],
                 wire_occ[1], wire_occ[0], wire_discard[1], wire_discard[0],
                 int_down[1], int_down[0], lp_valid[1], lp_valid[0],
                 pl_trdy[1], pl_trdy[0], cyc);
        if (sw0) begin
            apb_read(0, 32'h0008, rd);
            $display("RST_INIT die=0 before_sw=%h", rd);
            apb_write(0, 32'h0004, 32'h0000_4010);
        end
        if (sw1) begin
            apb_read(1, 32'h0008, rd);
            $display("RST_INIT die=1 before_sw=%h", rd);
            apb_write(1, 32'h0004, 32'h0000_4010);
        end
        repeat (4) @(posedge clk);
        $display("RST_PULSE sw=%b%b cyc=%0d/%0d bvalid=%b%b bready=%b%b bresp=%0h/%0h bid=%0h/%0h rvalid=%b%b rready=%b%b rresp=%0h/%0h b_hs=%0d/%0d r_hs=%0d/%0d b_offer=%0d/%0d",
                 pulse_seen[1], pulse_seen[0], pulse_cyc[1], pulse_cyc[0],
                 pulse_bvalid[1], pulse_bvalid[0], pulse_bready[1], pulse_bready[0],
                 pulse_bresp[1], pulse_bresp[0], pulse_bid[1], pulse_bid[0],
                 pulse_rvalid[1], pulse_rvalid[0], pulse_rready[1], pulse_rready[0],
                 pulse_rresp[1], pulse_rresp[0],
                 pulse_b_hs[1], pulse_b_hs[0], pulse_r_hs[1], pulse_r_hs[0],
                 pulse_b_offer[1], pulse_b_offer[0]);
        if (is_error) begin
            $display("RST_HOLD fsm_after_sw=%h/%h occ=%0d/%0d discard=%0d/%0d",
                     fdi_fsm[1], fdi_fsm[0], wire_occ[1], wire_occ[0],
                     wire_discard[1], wire_discard[0]);
        end
        if (rev_same_edge) begin
            p4_abandon_cyc = rev_abd_cyc[0];
            $display("REV_EDGE cyc=%0d/%0d pulse=%0d/%0d delta=%0d/%0d",
                     rev_abd_cyc[1], rev_abd_cyc[0], pulse_cyc[1], pulse_cyc[0],
                     rev_abd_cyc[1] - pulse_cyc[1], rev_abd_cyc[0] - pulse_cyc[0]);
        end else begin
            pulse_abandon(g0, g1, t0, t1);
        end
        $display("RST_ABANDON cyc=%0d after_pulse=%0d mgr_b=%0d/%0d mgr_r=%0d/%0d mem_b=%0d/%0d mem_r=%0d/%0d",
                 p4_abandon_cyc, p4_abandon_cyc - pulse_cyc[0],
                 discard_mgr_b[1], discard_mgr_b[0], discard_mgr_r[1], discard_mgr_r[0],
                 tgt_disc_b[1], tgt_disc_b[0], tgt_disc_r[1], tgt_disc_r[0]);
        if (rev_watch)
            $display("REV_GAP aw=%0d/%0d w=%0d/%0d ar=%0d/%0d b_hs=%0d/%0d r_hs=%0d/%0d b_off=%0d/%0d r_off=%0d/%0d",
                     gap_aw[0], gap_aw[1], gap_w[0], gap_w[1], gap_ar[0], gap_ar[1],
                     gap_b_hs[0], gap_b_hs[1], gap_r_hs[0], gap_r_hs[1],
                     gap_b_off[0], gap_b_off[1], gap_r_off[0], gap_r_off[1]);
        fire_cmd(3'd4, 2'b11);
        fsm_wait = 0;
        while (!(fdi_fsm[0] == 4'h0 && fdi_fsm[1] == 4'h0) && fsm_wait < 40) begin
            @(posedge clk);
            fsm_wait++;
        end
        $display("RST_PLRESET fsm=%h/%h occ=%0d/%0d discard=%0d/%0d cyc=%0d",
                 fdi_fsm[1], fdi_fsm[0], wire_occ[1], wire_occ[0],
                 wire_discard[1], wire_discard[0], cyc);
        reprogram(sw0, sw1, early_cfg);
        // The stall held traffic at the injection point. Restart and
        // activation need the modeled PL to accept and deliver again.
        force_trdy_low = 1'b0;
        hold_deliver = 1'b0;
        fire_cmd(3'd6, 2'b11);
        fsm_wait = 0;
        while (!(link_up_pin[0] && link_up_pin[1]) && fsm_wait < 20000) begin
            @(posedge clk);
            fsm_wait++;
        end
        $display("RST_RESTART link=%b%b fsm=%h/%h cyc=%0d wait=%0d",
                 link_up_pin[1], link_up_pin[0], fdi_fsm[1], fdi_fsm[0], cyc, fsm_wait);
        if (do_act) reactivate();
        seq_win = 1'b0;
        if (!link_up_pin[0] || !link_up_pin[1] || (do_act && (!act_en_pin[0] || !act_en_pin[1])))
            p4_progress = "fail";
    endtask

    task automatic recover_core();
        int fsm_wait;
        epoch_cyc = cyc;
        seq_win = 1'b1;
        p4_seq = "core_reset";
        // PL Reset from Active is the bring-up transition on pl_state_sts=Reset.
        // It is not the LinkReset sequence. I_RESETN then returns the bring-up
        // controller to Reset as well. The wire's own rst_n stays released.
        fire_cmd(3'd4, 2'b11);
        repeat (4) @(posedge clk);
        $display("RST_CORE pl_reset fsm=%h/%h psel=%b%b cyc=%0d",
                 fdi_fsm[1], fdi_fsm[0], psel[1], psel[0], cyc);
        @(negedge clk);
        core_run <= 2'b00;
        repeat (20) @(posedge clk);
        pulse_abandon(1'b1, 1'b1, 1'b1, 1'b1);
        @(negedge clk);
        core_run <= 2'b11;
        repeat (5) @(posedge clk);
        $display("RST_CORE released fsm=%h/%h cyc=%0d", fdi_fsm[1], fdi_fsm[0], cyc);
        reprogram(1'b1, 1'b1, early_mode);
        force_trdy_low = 1'b0;
        hold_deliver = 1'b0;
        fire_cmd(3'd6, 2'b11);
        fsm_wait = 0;
        while (!(link_up_pin[0] && link_up_pin[1]) && fsm_wait < 20000) begin
            @(posedge clk);
            fsm_wait++;
        end
        reactivate();
        seq_win = 1'b0;
        if (!link_up_pin[0] || !link_up_pin[1] || !act_en_pin[0] || !act_en_pin[1])
            p4_progress = "fail";
    endtask

    task automatic recover_retrain();
        int occ0, occ1, d0, d1;
        epoch_cyc = cyc;
        p4_seq = "retrain";
        occ0 = wire_occ[0];
        occ1 = wire_occ[1];
        d0 = wire_discard[0];
        d1 = wire_discard[1];
        fire_cmd(3'd3, 2'b11);
        repeat (4) @(posedge clk);
        $display("RST_RETRAIN fsm=%h/%h link=%b%b act=%b%b occ=%0d/%0d discard=%0d/%0d cyc=%0d",
                 fdi_fsm[1], fdi_fsm[0], link_up_pin[1], link_up_pin[0],
                 act_en_pin[1], act_en_pin[0], wire_occ[1], wire_occ[0],
                 wire_discard[1], wire_discard[0], cyc);
        if (wire_discard[0] != d0 || wire_discard[1] != d1)
            $display("OBS retrain discard %0d/%0d to %0d/%0d", d1, d0, wire_discard[1], wire_discard[0]);
        if (wire_occ[0] < occ0 || wire_occ[1] < occ1)
            $display("OBS retrain occupancy fell %0d/%0d to %0d/%0d", occ1, occ0, wire_occ[1], wire_occ[0]);
        else
            $display("RST_RETRAIN_KEEP occ_at_cmd=%0d/%0d occ_now=%0d/%0d",
                     occ1, occ0, wire_occ[1], wire_occ[0]);
        fire_cmd(3'd5, 2'b11);
        repeat (4) @(posedge clk);
        $display("RST_RETRAIN_EXIT fsm=%h/%h link=%b%b act=%b%b occ=%0d/%0d cyc=%0d",
                 fdi_fsm[1], fdi_fsm[0], link_up_pin[1], link_up_pin[0],
                 act_en_pin[1], act_en_pin[0], wire_occ[1], wire_occ[0], cyc);
    endtask

    task automatic s_write_partial(input int d, input logic [9:0] id, input logic [63:0] addr,
                                  input logic [7:0] len, input int nbeats);
        int guard;
        int b;
        @(negedge clk);
        s_awvalid[d] <= 1'b1;
        s_awid[d] <= id;
        s_awaddr[d] <= addr;
        s_awlen[d] <= len;
        s_awsize[d] <= 3'd6;
        s_awburst[d] <= 2'b01;
        s_awcache[d] <= 4'h0;
        guard = 0;
        do begin
            @(posedge clk);
            guard++;
            if (guard > 30000) begin
                $display("OBS AW timeout die %0d", d);
                return;
            end
        end while (!(s_awvalid[d] && s_awready[d]));
        @(negedge clk);
        s_awvalid[d] <= 1'b0;
        b = 0;
        while (b < nbeats) begin
            s_wvalid[d] <= 1'b1;
            s_wlast[d] <= (b == int'(len));
            s_wstrb[d] <= '1;
            s_wdata[d] <= exp_beat(addr, b);
            guard = 0;
            do begin
                @(posedge clk);
                guard++;
                if (guard > 30000) begin
                    $display("OBS W timeout die %0d", d);
                    return;
                end
            end while (!(s_wvalid[d] && s_wready[d]));
            @(negedge clk);
            b++;
        end
        s_wvalid[d] <= 1'b0;
        s_wlast[d] <= 1'b0;
    endtask

    task automatic post_traffic(input logic [9:0] id, input logic [63:0] a0, input logic [63:0] a1);
        int b0, b1, r0, r1, em;
        b0 = s_b_n[0];
        b1 = s_b_n[1];
        r0 = s_rlast_n[0];
        r1 = s_rlast_n[1];
        em = n_err_mon;
        s_write(0, id, a0, 8'd0);
        s_write(1, id, a1, 8'd0);
        wait_b(0, b0 + 1);
        wait_b(1, b1 + 1);
        s_read(0, id, a0, 8'd0);
        s_read(1, id, a1, 8'd0);
        wait_rlast(0, r0 + 1);
        wait_rlast(1, r1 + 1);
        $display("RST_POST b_delta=%0d/%0d r_delta=%0d/%0d old_b=%0d/%0d new_b=%0d/%0d late=%0d/%0d n_err_delta=%0d m_aw=%0d/%0d m_bvalid=%b%b tgt_bq=%0d/%0d tgt_wlast=%0d/%0d",
                 s_b_n[0] - b0, s_b_n[1] - b1, s_rlast_n[0] - r0, s_rlast_n[1] - r1,
                 old_resp_after[0], old_resp_after[1], new_resp_after[0], new_resp_after[1],
                 late_b[0], late_b[1], n_err_mon - em,
                 m_aw_n[0], m_aw_n[1], m_bvalid[1], m_bvalid[0], tgt_bq[1], tgt_bq[0],
                 tgt_wlast[0], tgt_wlast[1]);
        if ((s_b_n[0] - b0) < 1 || (s_b_n[1] - b1) < 1)
            p4_progress = "fail";
        if (p4_class == "A" && (n_err_mon - em) != 0)
            p4_progress = "fail";
    endtask

    task automatic snap_before();
        p4_before_b_hs[0] = s_b_n[0];
        p4_before_b_hs[1] = s_b_n[1];
        p4_before_b_offer[0] = s_b_offer[0];
        p4_before_b_offer[1] = s_b_offer[1];
        p4_before_r_hs[0] = s_r_n[0];
        p4_before_r_hs[1] = s_r_n[1];
        p4_before_r_offer[0] = s_r_offer[0];
        p4_before_r_offer[1] = s_r_offer[1];
        p4_bytes_pre[0] = tgt_bytes[0];
        p4_bytes_pre[1] = tgt_bytes[1];
        p4_disc_pre[0] = wire_discard[0];
        p4_disc_pre[1] = wire_discard[1];
    endtask

    task automatic note_pre(input bit ok, input string why);
        p4_pre_ok = ok;
        p4_pre = why;
        if (!ok) $display("PRECONDITION FAIL %s", why);
        else $display("PRECONDITION OK %s", why);
    endtask

    task automatic finish_rst();
        string pre_s;
        if (!p4_pre_ok) p4_verdict = "PRECONDITION_FAIL";
        else if (p4_progress == "fail") p4_verdict = "PROGRESS_FAIL";
        else p4_verdict = "RECORDED";
        pre_s = p4_pre_ok ? "ok" : "fail";
        $display("RST_EFFECT bytes_pre=%0d/%0d bytes_post=%0d/%0d peek0=%h peek1=%h effect_cyc=%0d/%0d",
                 p4_bytes_pre[0], p4_bytes_pre[1], tgt_bytes[0], tgt_bytes[1],
                 peek_byte(1, 16'h1000), peek_byte(0, 16'h8000),
                 tgt_effect[0], tgt_effect[1]);
        $display("RST_RESP d0_b=%0d,%0d,%0d,%0d d1_b=%0d,%0d,%0d,%0d d0_r=%0d,%0d,%0d,%0d d1_r=%0d,%0d,%0d,%0d",
                 b_hist[0][0], b_hist[0][1], b_hist[0][2], b_hist[0][3],
                 b_hist[1][0], b_hist[1][1], b_hist[1][2], b_hist[1][3],
                 r_hist[0][0], r_hist[0][1], r_hist[0][2], r_hist[0][3],
                 r_hist[1][0], r_hist[1][1], r_hist[1][2], r_hist[1][3]);
        $display("RST_SUM scn=%s class=%s contract=%s seq=%s pre=%s progress=%s verdict=%s chk=%0d/%0d b_before=%0d/%0d b_offer_before=%0d/%0d pulse_hs=%0d/%0d seq_hs=%0d/%0d old_b=%0d/%0d new_b=%0d/%0d late=%0d/%0d discard_w=%0d/%0d mgr_b=%0d/%0d mem_b=%0d/%0d",
                 scn, p4_class, p4_contract, p4_seq, pre_s,
                 p4_progress, p4_verdict, chk_viol[0], chk_viol[1],
                 p4_before_b_hs[0], p4_before_b_hs[1],
                 p4_before_b_offer[0], p4_before_b_offer[1],
                 pulse_b_hs[0], pulse_b_hs[1], seq_b_hs[0], seq_b_hs[1],
                 old_resp_after[0], old_resp_after[1], new_resp_after[0], new_resp_after[1],
                 late_b[0], late_b[1],
                 wire_discard[0] - p4_disc_pre[0], wire_discard[1] - p4_disc_pre[1],
                 discard_mgr_b[0], discard_mgr_b[1], tgt_disc_b[0], tgt_disc_b[1]);
        $display("RST_DONE");
        $finish;
    endtask

    int rev_sb [1:0];
    int rev_sr [1:0];
    int rev_mb [1:0];
    int rev_mr [1:0];
    int rev_tb [1:0];
    int rev_tr [1:0];
    int rev_rhs [1:0];
    int rev_rlast [1:0];
    int rev_mgrb [1:0];
    int rev_mgrr [1:0];
    int fate_db [1:0];
    int fate_dr [1:0];
    int fate_mb [1:0];
    int fate_mr [1:0];
    bit rev_locked;
    string rev_probe;

    task automatic arm_edge(input bit g0, input bit g1, input bit t0, input bit t1);
        rev_same_edge = 1'b1;
        rev_mgr_en[0] = g0;
        rev_mgr_en[1] = g1;
        rev_mem_en[0] = t0;
        rev_mem_en[1] = t1;
    endtask

    task automatic disarm_edge();
        rev_same_edge = 1'b0;
        rev_mgr_en = '0;
        rev_mem_en = '0;
    endtask

    task automatic rev_snap();
        for (int d = 0; d < 2; d++) begin
            rev_sb[d] = s_bvalid[d];
            rev_sr[d] = s_rvalid[d];
            rev_mb[d] = m_bvalid[d];
            rev_mr[d] = m_rvalid[d];
            rev_tb[d] = tgt_bq[d];
            rev_tr[d] = tgt_rq[d];
            rev_rhs[d] = s_r_n[d];
            rev_rlast[d] = s_rlast_n[d];
            rev_mgrb[d] = bq_n[d];
            rev_mgrr[d] = rq_n[d];
        end
    endtask

    task automatic rev_lock();
        for (int d = 0; d < 2; d++) begin
            fate_db[d] = tgt_disc_b[d];
            fate_dr[d] = tgt_disc_r[d];
            fate_mb[d] = discard_mgr_b[d];
            fate_mr[d] = discard_mgr_r[d];
        end
        rev_locked = 1'b1;
    endtask

    task automatic rev_fate();
        for (int d = 0; d < 2; d++) begin
            string last_b, act_b, last_r, act_r;
            if (rev_sb[d]) last_b = "s_port";
            else if (rev_mb[d]) last_b = "m_port";
            else if (rev_tb[d] != 0) last_b = "target_queue";
            else if (rev_mgrb[d] != 0) last_b = "manager";
            else last_b = "none";
            if (old_resp_after[d] != 0) act_b = "delivered";
            else if (last_b == "s_port" && !pulse_bvalid[d] && pulse_b_hs[d] == 0)
                act_b = "withdrawn";
            else if (last_b == "s_port" && pulse_bvalid[d] && pulse_b_hs[d] == 0)
                act_b = "blocked";
            else if (last_b == "target_queue" && (rev_locked ? fate_db[d] : tgt_disc_b[d]) == 0)
                act_b = "retained";
            else if (last_b == "target_queue") act_b = "flushed";
            else if (last_b == "m_port" && m_bvalid[d]) act_b = "blocked";
            else if (last_b == "manager" && (rev_locked ? fate_mb[d] : discard_mgr_b[d]) != 0)
                act_b = "flushed";
            else if ((rev_locked ? fate_db[d] : tgt_disc_b[d]) != 0 ||
                     (rev_locked ? fate_mb[d] : discard_mgr_b[d]) != 0) act_b = "flushed";
            else act_b = "absent";
            if (rev_sr[d]) last_r = "s_port";
            else if (rev_mr[d]) last_r = "m_port";
            else if (rev_tr[d] != 0) last_r = "target_queue";
            else if (rev_mgrr[d] != 0) last_r = "manager";
            else last_r = "none";
            if (seq_r_hs[d] != 0) act_r = "delivered";
            else if (last_r == "s_port" && !pulse_rvalid[d] && pulse_r_hs[d] == 0)
                act_r = "withdrawn";
            else if (last_r == "s_port" && pulse_rvalid[d] && pulse_r_hs[d] == 0)
                act_r = "blocked";
            else if (last_r == "target_queue" && (rev_locked ? fate_dr[d] : tgt_disc_r[d]) == 0)
                act_r = "retained";
            else if (last_r == "target_queue") act_r = "flushed";
            else if (last_r == "m_port" && m_rvalid[d]) act_r = "blocked";
            else if (last_r == "manager" && (rev_locked ? fate_mr[d] : discard_mgr_r[d]) != 0)
                act_r = "flushed";
            else if ((rev_locked ? fate_dr[d] : tgt_disc_r[d]) != 0 ||
                     (rev_locked ? fate_mr[d] : discard_mgr_r[d]) != 0) act_r = "flushed";
            else act_r = "absent";
            $display("REV_FATE die=%0d B last=%s action=%s delivered=%0d mgr_b=%0d mem_b=%0d R last=%s action=%s seq_r_hs=%0d mgr_r=%0d mem_r=%0d r_before=%0d rlast_before=%0d",
                     d, last_b, act_b, old_resp_after[d],
                     rev_locked ? fate_mb[d] : discard_mgr_b[d],
                     rev_locked ? fate_db[d] : tgt_disc_b[d],
                     last_r, act_r, seq_r_hs[d],
                     rev_locked ? fate_mr[d] : discard_mgr_r[d],
                     rev_locked ? fate_dr[d] : tgt_disc_r[d],
                     rev_rhs[d], rev_rlast[d]);
        end
        $display("REV_SLVERR b=%0d/%0d r=%0d/%0d", slverr_b[0], slverr_b[1], slverr_r[0], slverr_r[1]);
        $display("REV_PULSE_R valid=%b%b ready=%b%b rid=%0h/%0h rresp=%0h/%0h rlast=%b%b hs=%0d/%0d",
                 pulse_rvalid[1], pulse_rvalid[0], pulse_rready[1], pulse_rready[0],
                 pulse_rid[1], pulse_rid[0], pulse_rresp[1], pulse_rresp[0],
                 pulse_rlast[1], pulse_rlast[0], pulse_r_hs[1], pulse_r_hs[0]);
    endtask

    task automatic rev_seed();
        int b0, b1;
        b0 = s_b_n[0];
        b1 = s_b_n[1];
        s_write(0, 10'd4, 64'h1000, 8'd0);
        s_write(1, 10'd4, 64'h8000, 8'd0);
        wait_b(0, b0 + 1);
        wait_b(1, b1 + 1);
    endtask

    task automatic review_campaign();
        int spins;
        int stable;
        rev_watch = 1'b1;
        rev_probe = "na";
        p4_class = (scn == "r_keep" || scn == "r_uni") ? "B" : "A";
        if (scn == "r_delay") p4_contract = "delayed";
        else if (p4_class == "B") p4_contract = "violates";
        else p4_contract = "same_event";
        if (scn == "r_edge" || scn == "r_delay") begin
            s_bready[0] <= 1'b0;
            s_bready[1] <= 1'b0;
            s_write(0, 10'd7, 64'h1000, 8'd0);
            s_write(1, 10'd7, 64'h8000, 8'd0);
            spins = 0;
            while (!(s_bvalid[0] && s_bvalid[1] && tgt_wlast[0] >= 1 && tgt_wlast[1] >= 1) && spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            stable = 1;
            for (int i = 0; i < 4; i++) begin
                @(posedge clk);
                if (!s_bvalid[0] || !s_bvalid[1] || s_bready[0] || s_bready[1] || s_bid[0] != 10'd7)
                    stable = 0;
            end
            note_pre(s_bvalid == 2'b11 && s_bready == '0 && stable && tgt_wlast[0] >= 1,
                     "BVALID held, BREADY low, BID 7, target already wrote");
            $display("REV_HELD_B id=%0h/%0h resp=%0h/%0h", s_bid[1], s_bid[0], s_bresp[1], s_bresp[0]);
            rev_snap();
            if (p4_pre_ok) begin
                if (scn == "r_edge") arm_edge(1'b1, 1'b1, 1'b1, 1'b1);
                recover_link(1'b0, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b0);
                disarm_edge();
                rev_lock();
                s_bready[0] <= 1'b1;
                s_bready[1] <= 1'b1;
                @(negedge clk);
                post_traffic(10'd7, 64'h1400, 64'h8400);
            end
        end else if (scn == "r_ar" || scn == "r_rheld" || scn == "r_rpart") begin
            rev_seed();
            if (scn == "r_ar") begin
                mem_hold_r[0] = 1'b1;
                mem_hold_r[1] = 1'b1;
                s_read(0, 10'd4, 64'h1000, 8'd0);
                s_read(1, 10'd4, 64'h8000, 8'd0);
                spins = 0;
                while (!(s_ar_n[0] >= 1 && s_ar_n[1] >= 1 && tgt_rq[0] >= 1 && tgt_rq[1] >= 1 &&
                         s_rvalid == '0 && m_rvalid == '0 && s_r_n[0] == 0 && s_r_n[1] == 0) &&
                       spins < 20000) begin
                    @(posedge clk);
                    spins++;
                end
                note_pre(s_ar_n[0] >= 1 && s_ar_n[1] >= 1 && tgt_rq[0] >= 1 && tgt_rq[1] >= 1 &&
                         s_rvalid == '0 && s_r_n[0] == 0,
                         "AR accepted, R not offered, target queue holds the read");
                $display("REV_AR ar=%0d/%0d rq=%0d/%0d rvalid=%b%b",
                         s_ar_n[0], s_ar_n[1], tgt_rq[0], tgt_rq[1], s_rvalid[1], s_rvalid[0]);
            end else if (scn == "r_rheld") begin
                s_rready[0] <= 1'b0;
                s_rready[1] <= 1'b0;
                s_read(0, 10'd5, 64'h1000, 8'd0);
                s_read(1, 10'd5, 64'h8000, 8'd0);
                spins = 0;
                while (!(s_rvalid[0] && s_rvalid[1]) && spins < 20000) begin
                    @(posedge clk);
                    spins++;
                end
                stable = 1;
                begin
                    logic [9:0] id0, id1;
                    logic [1:0] rp0, rp1;
                    logic l0, l1;
                    id0 = s_rid[0]; id1 = s_rid[1];
                    rp0 = s_rresp[0]; rp1 = s_rresp[1];
                    l0 = s_rlast[0]; l1 = s_rlast[1];
                    for (int i = 0; i < 4; i++) begin
                        @(posedge clk);
                        if (!s_rvalid[0] || !s_rvalid[1] || s_rready[0] || s_rready[1] ||
                            s_rid[0] !== id0 || s_rresp[0] !== rp0 || s_rlast[0] !== l0)
                            stable = 0;
                    end
                    note_pre(s_rvalid == 2'b11 && s_rready == '0 && stable && s_r_n[0] == 0,
                             "RVALID held, RREADY low, no beat accepted yet");
                    $display("REV_HELD_R id=%0h/%0h resp=%0h/%0h last=%b%b stable=%0d",
                             id1, id0, rp1, rp0, l1, l0, stable);
                end
            end else begin
                s_read(0, 10'd6, 64'h1000, 8'd3);
                s_read(1, 10'd6, 64'h8000, 8'd3);
                spins = 0;
                while (!(s_r_n[0] >= 1 && s_r_n[1] >= 1 && s_rlast_n[0] == 0 && s_rlast_n[1] == 0) &&
                       spins < 20000) begin
                    @(posedge clk);
                    spins++;
                end
                @(negedge clk);
                s_rready[0] <= 1'b0;
                s_rready[1] <= 1'b0;
                spins = 0;
                while (!(s_rvalid[0] && s_rvalid[1] && !s_rlast[0] && !s_rlast[1] &&
                         s_rready == '0) && spins < 20000) begin
                    @(posedge clk);
                    spins++;
                end
                stable = 1;
                for (int i = 0; i < 4; i++) begin
                    @(posedge clk);
                    if (!s_rvalid[0] || s_rready[0] || s_rlast[0]) stable = 0;
                end
                note_pre(s_r_n[0] >= 1 && s_rlast_n[0] == 0 && s_rvalid[0] && !s_rlast[0] &&
                         s_rready == '0 && stable,
                         "one or more R beats accepted, RLAST not accepted, next beat held");
                $display("REV_RPART hs=%0d/%0d rlast_n=%0d/%0d rid=%0h/%0h resp=%0h/%0h last=%b%b",
                         s_r_n[0], s_r_n[1], s_rlast_n[0], s_rlast_n[1],
                         s_rid[1], s_rid[0], s_rresp[1], s_rresp[0], s_rlast[1], s_rlast[0]);
            end
            rev_snap();
            if (p4_pre_ok) begin
                arm_edge(1'b1, 1'b1, 1'b1, 1'b1);
                recover_link(1'b0, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b0);
                disarm_edge();
                rev_lock();
                mem_hold_r[0] = 1'b0;
                mem_hold_r[1] = 1'b0;
                s_rready[0] <= 1'b1;
                s_rready[1] <= 1'b1;
                @(negedge clk);
                post_traffic(10'd8, 64'h1800, 64'h8800);
            end
        end else if (scn == "r_keep") begin
            mem_hold_b[0] = 1'b1;
            mem_hold_b[1] = 1'b1;
            s_write(0, 10'd3, 64'h1000, 8'd0);
            s_write(1, 10'd3, 64'h8000, 8'd0);
            spins = 0;
            while (!(tgt_wlast[0] >= 1 && tgt_wlast[1] >= 1 && tgt_bq[0] >= 1 && tgt_bq[1] >= 1 &&
                     s_bvalid == '0) && spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(tgt_bq[0] >= 1 && tgt_bq[1] >= 1 && s_bvalid == '0 && tgt_bytes[0] != 0,
                     "target executed, B queued, local B not offered");
            rev_snap();
            if (p4_pre_ok) begin
                arm_edge(1'b1, 1'b1, 1'b0, 1'b0);
                recover_link(1'b0, 1'b1, 1'b1, 1'b1, 1'b1, 1'b0, 1'b0, 1'b1, 1'b0);
                disarm_edge();
                rev_lock();
                mem_hold_b[0] = 1'b0;
                mem_hold_b[1] = 1'b0;
                spins = 0;
                while (m_bvalid != 2'b11 && spins < 2000) begin
                    @(posedge clk);
                    spins++;
                end
                $display("REV_BLOCK spins=%0d m_bvalid=%b%b m_bready=%b%b m_awvalid=%b%b m_aw=%0d/%0d s_aw=%0d/%0d s_bvalid=%b%b mb_hs=%0d/%0d lpv=%b%b trdy=%b%b",
                         spins, m_bvalid[1], m_bvalid[0], m_bready[1], m_bready[0],
                         m_awvalid[1], m_awvalid[0], m_aw_n[0], m_aw_n[1],
                         s_aw_n[0], s_aw_n[1], s_bvalid[1], s_bvalid[0],
                         mb_hist[0][0] + mb_hist[0][1] + mb_hist[0][2] + mb_hist[0][3],
                         mb_hist[1][0] + mb_hist[1][1] + mb_hist[1][2] + mb_hist[1][3],
                         lp_valid[1], lp_valid[0], pl_trdy[1], pl_trdy[0]);
                post_traffic(10'd3, 64'h1400, 64'h8400);
                $display("REV_PROBE_BEFORE progress=%s m_bvalid=%b%b m_bready=%b%b m_aw=%0d/%0d s_aw=%0d/%0d mb_hs=%0d/%0d",
                         p4_progress, m_bvalid[1], m_bvalid[0], m_bready[1], m_bready[0],
                         m_aw_n[0], m_aw_n[1], s_aw_n[0], s_aw_n[1],
                         mb_hist[0][0] + mb_hist[0][1] + mb_hist[0][2] + mb_hist[0][3],
                         mb_hist[1][0] + mb_hist[1][1] + mb_hist[1][2] + mb_hist[1][3]);
                pulse_abandon(1'b0, 1'b0, 1'b1, 1'b1);
                spins = 0;
                while (m_bvalid != '0 && spins < 2000) begin
                    @(posedge clk);
                    spins++;
                end
                p4_progress = "held";
                post_traffic(10'd3, 64'h1c00, 64'h8c00);
                rev_probe = (p4_progress == "fail") ? "still_blocked" : "returned";
                $display("REV_PROBE result=%s m_bvalid=%b%b m_bready=%b%b m_aw=%0d/%0d s_aw=%0d/%0d mb_hs=%0d/%0d",
                         rev_probe, m_bvalid[1], m_bvalid[0], m_bready[1], m_bready[0],
                         m_aw_n[0], m_aw_n[1], s_aw_n[0], s_aw_n[1],
                         mb_hist[0][0] + mb_hist[0][1] + mb_hist[0][2] + mb_hist[0][3],
                         mb_hist[1][0] + mb_hist[1][1] + mb_hist[1][2] + mb_hist[1][3]);
                if (rev_probe != "returned") p4_progress = "fail";
            end
        end else if (scn == "r_uni") begin
            mem_hold_b[0] = 1'b1;
            mem_hold_b[1] = 1'b1;
            s_write(0, 10'd3, 64'h1000, 8'd0);
            s_write(1, 10'd3, 64'h8000, 8'd0);
            spins = 0;
            while (!(tgt_wlast[0] >= 1 && tgt_wlast[1] >= 1 && tgt_bq[0] >= 1 && tgt_bq[1] >= 1) &&
                   spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(tgt_bq[0] >= 1 && tgt_bq[1] >= 1 && tgt_bytes[0] != 0,
                     "both targets executed and are holding B");
            rev_snap();
            if (p4_pre_ok) begin
                arm_edge(1'b1, 1'b0, 1'b1, 1'b0);
                recover_link(1'b0, 1'b1, 1'b0, 1'b1, 1'b0, 1'b1, 1'b0, 1'b1, 1'b0);
                disarm_edge();
                rev_lock();
                mem_hold_b[1] = 1'b0;
                spins = 0;
                while (spins < 200 && m_bvalid[1] == 1'b0 &&
                       (mb_hist[1][0] + mb_hist[1][1] + mb_hist[1][2] + mb_hist[1][3]) == 0) begin
                    @(posedge clk);
                    spins++;
                end
                $display("REV_BLOCK en=%b%b dis=%b%b fsm=%h/%h m_bvalid=%b%b m_bready=%b%b mb_hs=%0d/%0d tgt_bq=%0d/%0d spins=%0d",
                         act_en_pin[1], act_en_pin[0], act_dis_pin[1], act_dis_pin[0],
                         fdi_fsm[1], fdi_fsm[0], m_bvalid[1], m_bvalid[0],
                         m_bready[1], m_bready[0],
                         mb_hist[0][0] + mb_hist[0][1] + mb_hist[0][2] + mb_hist[0][3],
                         mb_hist[1][0] + mb_hist[1][1] + mb_hist[1][2] + mb_hist[1][3],
                         tgt_bq[0], tgt_bq[1], spins);
                post_traffic(10'd3, 64'h1400, 64'h8400);
                $display("REV_PROBE_BEFORE progress=%s en=%b%b m_aw=%0d/%0d s_aw=%0d/%0d mb_hs=%0d/%0d",
                         p4_progress, act_en_pin[1], act_en_pin[0],
                         m_aw_n[0], m_aw_n[1], s_aw_n[0], s_aw_n[1],
                         mb_hist[0][0] + mb_hist[0][1] + mb_hist[0][2] + mb_hist[0][3],
                         mb_hist[1][0] + mb_hist[1][1] + mb_hist[1][2] + mb_hist[1][3]);
                arm_edge(1'b0, 1'b1, 1'b0, 1'b1);
                apb_write(1, 32'h0004, 32'h0000_4010);
                repeat (4) @(posedge clk);
                disarm_edge();
                reprogram(1'b0, 1'b1, 1'b0);
                reactivate();
                begin
                    int aw0, aw1, bn0, bn1;
                    logic [31:0] init0, init1;
                    aw0 = s_aw_n[0];
                    aw1 = s_aw_n[1];
                    bn0 = s_b_n[0];
                    bn1 = s_b_n[1];
                    p4_progress = "held";
                    s_write(0, 10'd9, 64'h1c00, 8'd0);
                    s_write(1, 10'd9, 64'h8c00, 8'd0);
                    wait_b(0, bn0 + 1);
                    wait_b(1, bn1 + 1);
                    if (s_b_n[0] <= bn0 || s_b_n[1] <= bn1) p4_progress = "fail";
                    apb_read(0, 32'h0008, init0);
                    apb_read(1, 32'h0008, init1);
                    rev_probe = (p4_progress == "fail" || !act_en_pin[0] || !act_en_pin[1]) ?
                                "still_blocked" : "returned";
                    $display("REV_PROBE result=%s en=%b%b dis=%b%b fsm=%h/%h init=%h/%h s_aw=%0d/%0d m_aw=%0d/%0d",
                             rev_probe, act_en_pin[1], act_en_pin[0], act_dis_pin[1], act_dis_pin[0],
                             fdi_fsm[1], fdi_fsm[0], init1, init0,
                             s_aw_n[0] - aw0, s_aw_n[1] - aw1, m_aw_n[0], m_aw_n[1]);
                end
                if (rev_probe != "returned") p4_progress = "fail";
            end
        end else begin
            note_pre(1'b0, "unknown review scenario");
        end
        rev_fate();
        begin
            string timing_s;
            string pre_s;
            if (scn == "r_delay") timing_s = "delayed";
            else timing_s = "same_edge";
            if (p4_pre_ok) pre_s = "ok";
            else pre_s = "fail";
            $display("REV_SUM scn=%s timing=%s contract=%s pre=%s progress=%s probe=%s slverr_b=%0d/%0d slverr_r=%0d/%0d",
                     scn, timing_s, p4_contract, pre_s, p4_progress, rev_probe,
                     slverr_b[0], slverr_b[1], slverr_r[0], slverr_r[1]);
        end
    endtask

    task automatic phase4_campaign();
        int spins;
        p4_class = (scn == "b_keep_b" || scn == "b_uni") ? "B" : "A";
        p4_contract = (p4_class == "B") ? "violates" : "compliant";
        p4_progress = "held";
        p4_verdict = "RECORDED";
        p4_pre_ok = 0;
        p4_pre = "unset";
        snap_before();
        if (scn.len() >= 2 && scn.substr(0, 1) == "r_") begin
            review_campaign();
        end else if (scn == "a_before_req") begin
            note_pre(s_aw_n[0] == 0 && s_aw_n[1] == 0 && s_awvalid == '0, "no AW accepted");
            if (p4_pre_ok) begin
                recover_link(1'b0, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b0);
                post_traffic(10'd1, 64'h1000, 64'h8000);
            end
        end else if (scn == "a_mid_w") begin
            s_write_partial(0, 10'd2, 64'h1000, 8'd3, 1);
            s_write_partial(1, 10'd2, 64'h8000, 8'd3, 1);
            note_pre(s_aw_n[0] >= 1 && s_wbeat_n[0] >= 1 && s_wlast_n[0] == 0, "AW accepted, WLAST not yet");
            snap_before();
            if (p4_pre_ok) begin
                recover_link(1'b0, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b0);
                post_traffic(10'd2, 64'h1800, 64'h8800);
            end
        end else if (scn == "a_queued") begin
            force_trdy_low = 1'b1;
            s_write(0, 10'd3, 64'h1000, 8'd0);
            s_write(1, 10'd3, 64'h8000, 8'd0);
            repeat (10) @(posedge clk);
            note_pre(s_wlast_n[0] >= 1 && m_aw_n[1] == 0 && s_wlast_n[1] >= 1 && m_aw_n[0] == 0,
                     "local WLAST accepted, remote AW not seen");
            $display("RST_WHERE lp_valid=%b%b pl_trdy=%b%b acc=%0d/%0d",
                     lp_valid[1], lp_valid[0], pl_trdy[1], pl_trdy[0], n_accept[0], n_accept[1]);
            snap_before();
            if (p4_pre_ok) begin
                recover_link(1'b0, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b0);
                force_trdy_low = 1'b0;
                post_traffic(10'd3, 64'h1400, 64'h8400);
            end
        end else if (scn == "a_wire" || scn == "a_linkerror") begin
            hold_deliver = 1'b1;
            s_write(0, 10'd4, 64'h1000, 8'd0);
            s_write(1, 10'd4, 64'h8000, 8'd0);
            spins = 0;
            while (!((wire_occ[0] != 0 || wire_occ[1] != 0) && m_aw_n[0] == 0 && m_aw_n[1] == 0) && spins < 5000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(wire_occ[0] != 0 && wire_occ[1] != 0 && m_aw_n[0] == 0 && m_aw_n[1] == 0,
                     "beat retained in the wire, target has not accepted AW");
            snap_before();
            if (p4_pre_ok) begin
                recover_link(scn == "a_linkerror", 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b0);
                hold_deliver = 1'b0;
                post_traffic(10'd4, 64'h1800, 64'h8800);
            end
        end else if (scn == "a_after_exec" || scn == "b_keep_b") begin
            mem_hold_b[0] = 1'b1;
            mem_hold_b[1] = 1'b1;
            s_write(0, 10'd5, 64'h1000, 8'd0);
            s_write(1, 10'd5, 64'h8000, 8'd0);
            spins = 0;
            while (!(tgt_wlast[1] >= 1 && tgt_wlast[0] >= 1 && tgt_bq[1] >= 1 && tgt_bq[0] >= 1 &&
                     s_b_n[0] == 0 && s_b_n[1] == 0) && spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(tgt_wlast[0] >= 1 && tgt_wlast[1] >= 1 && tgt_bq[0] >= 1 && s_bvalid == '0,
                     "target executed, B still queued and not offered");
            snap_before();
            if (p4_pre_ok) begin
                if (scn == "b_keep_b")
                    recover_link(1'b0, 1'b1, 1'b1, 1'b1, 1'b1, 1'b0, 1'b0, 1'b1, 1'b0);
                else
                    recover_link(1'b0, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b0);
                mem_hold_b[0] = 1'b0;
                mem_hold_b[1] = 1'b0;
                spins = 0;
                while (s_b_n[0] == p4_before_b_hs[0] && s_b_n[1] == p4_before_b_hs[1] && spins < 2000) begin
                    @(posedge clk);
                    spins++;
                end
                $display("RST_LATE_WINDOW spins=%0d b_hs=%0d/%0d bvalid=%b%b m_bvalid=%b%b tgt_bq=%0d/%0d",
                         spins, s_b_n[0], s_b_n[1], s_bvalid[1], s_bvalid[0],
                         m_bvalid[1], m_bvalid[0], tgt_bq[1], tgt_bq[0]);
                post_traffic(10'd5, 64'h1400, 64'h8400);
            end
        end else if (scn == "a_b_held" || scn == "a_stale" || scn == "a_core_rst") begin
            s_bready[0] <= 1'b0;
            s_bready[1] <= 1'b0;
            s_write(0, 10'd7, 64'h1000, 8'd0);
            s_write(1, 10'd7, 64'h8000, 8'd0);
            spins = 0;
            while (!(s_bvalid[0] && s_bvalid[1] && tgt_wlast[0] >= 1 && tgt_wlast[1] >= 1) && spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            begin
                logic [9:0] id0, id1;
                logic [1:0] rsp0, rsp1;
                int stable;
                id0 = s_bid[0]; id1 = s_bid[1]; rsp0 = s_bresp[0]; rsp1 = s_bresp[1];
                stable = 1;
                for (int i = 0; i < 4; i++) begin
                    @(posedge clk);
                    if (!s_bvalid[0] || !s_bvalid[1] || s_bready[0] || s_bready[1] ||
                        s_bid[0] !== id0 || s_bid[1] !== id1 || s_bresp[0] !== rsp0 || s_bresp[1] !== rsp1)
                        stable = 0;
                end
                note_pre(s_bvalid[0] === 1'b1 && s_bvalid[1] === 1'b1 && s_bready == '0 && stable &&
                         tgt_wlast[0] >= 1 && id0 == 10'd7,
                         "BVALID held, BREADY low, payload stable, target already wrote");
                $display("RST_HELD id=%0h/%0h resp=%0h/%0h stable=%0d", id1, id0, rsp1, rsp0, stable);
            end
            snap_before();
            if (p4_pre_ok) begin
                if (scn == "a_core_rst") recover_core();
                else recover_link(1'b0, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, early_mode);
                s_bready[0] <= 1'b1;
                s_bready[1] <= 1'b1;
                @(negedge clk);
                post_traffic(10'd7, 64'h1400, 64'h8400);
            end
        end else if (scn == "a_early") begin
            force_trdy_low = 1'b1;
            s_write(0, 10'd9, 64'h1000, 8'd0);
            s_write(1, 10'd9, 64'h8000, 8'd0);
            wait_b(0, 1);
            wait_b(1, 1);
            note_pre(s_b_n[0] >= 1 && s_b_n[1] >= 1 && tgt_wlast[0] == 0 && tgt_wlast[1] == 0 &&
                     corr_b_done[0][0] && !corr_mw_done[0][0],
                     "local B matched the accepted write, remote WLAST has not");
            $display("RST_EARLY b=%0d effect_slot=%0d tgt_wlast=%0d/%0d bytes=%0d/%0d",
                     corr_b[0][0], corr_effect[0][0], tgt_wlast[0], tgt_wlast[1],
                     tgt_bytes[0], tgt_bytes[1]);
            snap_before();
            if (p4_pre_ok) begin
                recover_link(1'b0, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1, 1'b1);
                force_trdy_low = 1'b0;
                post_traffic(10'd9, 64'h1400, 64'h8400);
            end
        end else if (scn == "a_retrain") begin
            hold_deliver = 1'b1;
            s_write(0, 10'd6, 64'h1000, 8'd0);
            s_write(1, 10'd6, 64'h8000, 8'd0);
            spins = 0;
            while (!(wire_occ[0] != 0 && wire_occ[1] != 0) && spins < 5000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(wire_occ[0] != 0 && wire_occ[1] != 0 && act_en_pin[0] && act_en_pin[1],
                     "beat in the pipe and both dies still enabled");
            snap_before();
            if (p4_pre_ok) begin
                recover_retrain();
                hold_deliver = 1'b0;
                wait_tgt_wlast(0, 1);
                wait_tgt_wlast(1, 1);
                wait_b(0, 1);
                wait_b(1, 1);
                if (tgt_wlast[0] < 1 || tgt_wlast[1] < 1) p4_progress = "fail";
            end
        end else if (scn == "b_uni") begin
            mem_hold_b[0] = 1'b1;
            mem_hold_b[1] = 1'b1;
            s_write(0, 10'd3, 64'h1000, 8'd0);
            s_write(1, 10'd3, 64'h8000, 8'd0);
            spins = 0;
            while (!(tgt_wlast[0] >= 1 && tgt_wlast[1] >= 1 && tgt_bq[0] >= 1 && tgt_bq[1] >= 1) &&
                   spins < 20000) begin
                @(posedge clk);
                spins++;
            end
            note_pre(tgt_bq[0] >= 1 && tgt_bq[1] >= 1 && tgt_bytes[0] != 0 && tgt_bytes[1] != 0,
                     "both targets executed and are holding B");
            snap_before();
            if (p4_pre_ok) begin
                // Die 0 follows 3.1.1. Die 1 does not reset and does not abandon.
                recover_link(1'b0, 1'b1, 1'b0, 1'b1, 1'b0, 1'b1, 1'b0, 1'b1, 1'b0);
                mem_hold_b[1] = 1'b0;
                spins = 0;
                while (s_bvalid[0] == 1'b0 && s_b_n[0] == p4_before_b_hs[0] && spins < 4000) begin
                    @(posedge clk);
                    spins++;
                end
                $display("RST_UNI spins=%0d die0_bvalid=%b die0_b_hs=%0d die1_act=%b fsm=%h/%h",
                         spins, s_bvalid[0], s_b_n[0], act_en_pin[1], fdi_fsm[1], fdi_fsm[0]);
                s_bready[0] <= 1'b1;
                s_bready[1] <= 1'b1;
                post_traffic(10'd3, 64'h1400, 64'h8400);
            end
        end else begin
            note_pre(1'b0, "unknown phase4 scenario");
        end
        finish_rst();
    endtask
