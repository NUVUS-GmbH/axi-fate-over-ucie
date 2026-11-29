// Phase 6 checker probes.
// Each pulse is a scoreboard input. It is not driven onto a DUT pin.
// A catch is evidence that the checker fired. It is not a DUT failure.

    task automatic neg_pulse_b(input int d, input logic [9:0] id);
        @(negedge clk);
        mon_bid[d] = id;
        mon_b_pls[d] = 1'b1;
        @(posedge clk);
        @(negedge clk);
        mon_b_pls[d] = 1'b0;
        @(posedge clk);
    endtask

    task automatic neg_pulse_r(input int d, input logic [9:0] id);
        @(negedge clk);
        mon_rid[d] = id;
        mon_r_pls[d] = 1'b1;
        @(posedge clk);
        @(negedge clk);
        mon_r_pls[d] = 1'b0;
        @(posedge clk);
    endtask

    task automatic neg_done(input bit caught, input string kind, input string detail);
        $display("NEG_DETECT kind=%s caught=%0d %s chk=%0d/%0d",
                 kind, caught, detail, chk_viol[0], chk_viol[1]);
        $display("NEG_SUM verdict=%s kind=%s class=monitor_mutation dut_path=not_driven",
                 caught ? "CAUGHT" : "MISSED", kind);
        if (!caught)
            $fatal(1, "checker missed %s", kind);
        $finish;
    endtask

    task automatic run_phase6();
        int nerr_b0, late0, mon0, old0, bhs0, bq0, bad0;
        bit caught;
        $display("NEG_CLASS monitor_mutation dut_path=not_driven");
        $display("NEG_NOTE scoreboard inputs are substituted. DUT pins are not forced. FDI checker counts are reported separately and are not this result.");
        p5_early_word = 32'h0;
        p5_arm_wdt = 1'b0;
        p5_bad = 0;
        p4_mode = 1'b0;
        p5_bringup();
        if (p5_bad != 0)
            neg_done(1'b0, scn, "bring-up failed");

        if (scn == "n_extra_b") begin
            // No open write. The phase-3 path counts n_err_b. The phase-5
            // path, with p4_mode set, counts late_b instead.
            nerr_b0 = n_err_b;
            late0 = late_b[0] + late_b[1];
            neg_pulse_b(0, 10'h3);
            neg_pulse_b(1, 10'h3);
            caught = (n_err_b >= nerr_b0 + 2) && ((late_b[0] + late_b[1]) == late0);
            p4_mode = 1'b1;
            nerr_b0 = n_err_b;
            late0 = late_b[0] + late_b[1];
            neg_pulse_b(0, 10'h4);
            neg_pulse_b(1, 10'h4);
            caught = caught && ((late_b[0] + late_b[1]) >= late0 + 2) && (n_err_b == nerr_b0);
            neg_done(caught, "extra_b",
                     $sformatf("n_err_b=%0d late=%0d/%0d", n_err_b, late_b[0], late_b[1]));
        end else if (scn == "n_wrong_id") begin
            s_bready[0] <= 1'b0;
            s_write(0, 10'd1, 64'h1000, 8'd0);
            if (bq_n[0] < 1)
                neg_done(1'b0, "wrong_id", "write did not open a B entry");
            p4_mode = 1'b1;
            late0 = late_b[0];
            bq0 = bq_n[0];
            neg_pulse_b(0, 10'd7);
            caught = (late_b[0] == late0 + 1) && (bq_n[0] == bq0);
            s_rready[0] <= 1'b0;
            s_read(0, 10'd4, 64'h1000, 8'd0);
            if (rq_n[0] < 1)
                neg_done(1'b0, "wrong_id", "read did not open an R entry");
            mon0 = n_err_mon;
            neg_pulse_r(0, 10'd9);
            caught = caught && (n_err_mon > mon0);
            neg_done(caught, "wrong_id",
                     $sformatf("late_b0=%0d open_b=%0d n_err_mon=%0d id1_still_open=%0d",
                               late_b[0], bq_n[0], n_err_mon, bq_n[0] == bq0));
        end else if (scn == "n_extra_effect") begin
            s_write(0, 10'd0, 64'h1000, 8'd0);
            s_write(1, 10'd0, 64'h8000, 8'd0);
            wait_b(0, 1);
            wait_b(1, 1);
            begin
                int guard;
                guard = 0;
                while ((tgt_wlast[0] < 1 || tgt_wlast[1] < 1) && guard < 20000) begin
                    @(posedge clk);
                    guard++;
                end
            end
            bad0 = p5_bad;
            mon_eff_add[0] = 0;
            mon_eff_add[1] = 0;
            p5_check_effect(0);
            p5_check_effect(1);
            if (p5_bad != bad0)
                neg_done(1'b0, "extra_effect", "clean effect compare failed");
            mon_eff_add[0] = 1;
            mon_eff_add[1] = 1;
            p5_check_effect(0);
            p5_check_effect(1);
            caught = (p5_bad == bad0 + 2) &&
                     (int'(tgt_neffect[0]) == m_wbeat_n[0]) &&
                     (int'(tgt_neffect[1]) == m_wbeat_n[1]);
            neg_done(caught, "extra_effect",
                     $sformatf("raw=%0d/%0d wbeat=%0d/%0d bytes=%0d/%0d",
                               tgt_neffect[0], tgt_neffect[1], m_wbeat_n[0], m_wbeat_n[1],
                               tgt_bytes[0], tgt_bytes[1]));
        end else if (scn == "n_stale") begin
            s_bready[0] <= 1'b0;
            p4_mode = 1'b1;
            s_write(0, 10'd5, 64'h1000, 8'd0);
            if (bq_n[0] < 1 || corr_n[0] < 1)
                neg_done(1'b0, "stale_b", "slot did not open");
            @(negedge clk);
            epoch_cyc = cyc;
            @(posedge clk);
            @(negedge clk);
            old0 = old_resp_after[0];
            late0 = late_b[0];
            bhs0 = s_b_n[0];
            neg_pulse_b(0, 10'd5);
            caught = (old_resp_after[0] == old0 + 1) && (late_b[0] == late0) &&
                     (s_b_n[0] == bhs0);
            neg_done(caught, "stale_b",
                     $sformatf("old_b=%0d late=%0d pin_b_hs=%0d epoch=%0d",
                               old_resp_after[0], late_b[0], s_b_n[0], epoch_cyc));
        end else
            neg_done(1'b0, scn, "unknown scenario");
    endtask
