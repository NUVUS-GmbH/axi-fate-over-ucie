module tb_exclusive_mapping;
    parameter int ENTRIES = 4;
    parameter bit RETAIN_BINDINGS = 0;
    localparam int TID_WIDTH = $clog2(ENTRIES);
    logic clk = 0;
    always #5 clk = !clk;
    logic reset_n=0, request_valid=0, request_ready, target_valid, target_ready=1;
    logic [15:0] request_source=0, response_source;
    logic [TID_WIDTH-1:0] target_id, response_id=0;
    logic response_valid=0, response_ready, source_valid, source_ready=1;
    logic write_request=0, exclusive_request=0, support_exclusive=1, address_word=0;
    logic [31:0] write_data=0, memory_zero;
    logic [1:0] response_code;
    logic updated;
    integer effect_count, cycle=0, trace_file, a, b, c, tid, first, count=0;
    string trace_path, wave_path, case_name;
    always @(posedge clk) cycle <= cycle+1;

    exclusive_id_mapper #(.ENTRIES(ENTRIES), .RETAIN_BINDINGS(RETAIN_BINDINGS),
                         .COUNT_WIDTH(3)) dut (.*);
    exclusive_target_model #(.ENTRIES(ENTRIES)) target (
        .clk, .reset_n, .accept(target_valid && target_ready),
        .write_request, .exclusive_request, .support_exclusive, .target_id,
        .address_word, .write_data, .response_code, .updated, .memory_zero, .effect_count
    );

    task automatic check(input bit condition, input string message);
        if (!condition) $fatal(1, "%s: %s", case_name, message);
    endtask
    task automatic reset_case(input string name);
        @(negedge clk);
        reset_n=0; request_valid=0; response_valid=0;
        source_ready=1; target_ready=1; support_exclusive=1;
        repeat(2) @(negedge clk);
        reset_n=1; case_name=name;
        $display("CASE_BEGIN name=%s tick=%0d",case_name,$time);
    endtask
    task automatic issue(input int source_id, input bit wr, ex, addr,
                         input logic [31:0] data, output integer mapped);
        @(negedge clk);
        request_source=16'(source_id); write_request=wr; exclusive_request=ex;
        address_word=addr; write_data=data; request_valid=1;
        #1;
        check(request_ready && target_valid, "unexpected admission stall");
        mapped=int'(target_id);
        @(posedge clk); #1;
        $fdisplay(trace_file,"%s,%0d,request,%0d,%0d,%0d,%0d,%0d,%0d,%08x,%0d",
            case_name,cycle,source_id,mapped,wr,ex,addr,response_code,memory_zero,effect_count);
        @(negedge clk); request_valid=0;
    endtask
    task automatic retire(input int mapped, source_id, stalls=0);
        @(negedge clk); response_id=TID_WIDTH'(mapped); response_valid=1; source_ready=0;
        repeat(stalls) begin
            @(posedge clk); #1;
            check(source_valid && !response_ready && response_source==16'(source_id),
                  "stalled response lost its source identity");
        end
        @(negedge clk); source_ready=1; #1;
        check(source_valid && response_ready && response_source==16'(source_id),
              "response mapped to wrong source");
        @(posedge clk); #1;
        $fdisplay(trace_file,"%s,%0d,response,%0d,%0d,,,,,,",case_name,cycle,source_id,mapped);
        @(negedge clk); response_valid=0;
    endtask
    task automatic done_case;
        $display("CASE_END name=%s tick=%0d",case_name,$time);
        count++;
        $display("CASE_PASS name=%s entries=%0d retain=%0d",case_name,ENTRIES,RETAIN_BINDINGS);
    endtask

    initial begin
        if (!$value$plusargs("trace=%s",trace_path)) trace_path="events.csv";
        if (!$value$plusargs("wave=%s",wave_path)) wave_path="wave.vcd";
        trace_file=$fopen(trace_path,"w");
        if (trace_file == 0) $fatal(1,"cannot open trace");
        $fdisplay(trace_file,"case,cycle,event,source_id,target_id,write,exclusive,address_word,response,memory_zero,effects");
        $dumpfile(wave_path); $dumpvars(0,tb_exclusive_mapping);

        if ($test$plusargs("negative_unknown_response")) begin
            reset_case("negative_unknown_response");
            @(negedge clk); response_valid=1; response_id=0;
            repeat(3) @(posedge clk);
            $fatal(1,"NEGATIVE_CONTROL_NOT_CAUGHT");
        end
        reset_case("clean_pair");
        issue('h1001,0,1,0,0,a); check(response_code==1,"exclusive read not supported");
        retire(a,'h1001);
        issue('h1001,1,1,0,'h22222222,a);
        check(response_code==1 && updated && memory_zero=='h22222222,"clean pair failed");
        retire(a,'h1001); done_case();

        reset_case("changed_mapping");
        issue('h1001,0,1,0,0,a); retire(a,'h1001);
        issue('h1002,0,0,1,0,b); // Keep B outstanding while A returns.
        issue('h1001,1,1,0,'h22222222,c);
        if (RETAIN_BINDINGS)
            check(c==a && updated && response_code==1,"stable binding failed");
        else check(c!=a && !updated && response_code==0 && memory_zero=='h11111111,
                   "expected avoidable exclusive failure absent");
        retire(c,'h1001); retire(b,'h1002); done_case();

        reset_case("reservation_replaced");
        issue('h1001,0,1,0,0,a); retire(a,'h1001);
        issue('h1002,0,1,1,0,b); retire(b,'h1002);
        issue('h1001,1,1,0,'h22222222,c);
        check(c==a,"endpoint ID should match");
        check(updated==RETAIN_BINDINGS,"reservation ownership not distinguished");
        retire(c,'h1001); done_case();

        reset_case("false_success");
        issue('h1001,0,1,0,0,a); retire(a,'h1001);
        issue('h1003,1,0,0,'h33333333,c); retire(c,'h1003);
        issue('h1002,0,1,0,0,b); retire(b,'h1002);
        issue('h1001,1,1,0,'h44444444,a);
        check(updated==!RETAIN_BINDINGS,"unexpected old exclusive write outcome");
        check(response_code==(RETAIN_BINDINGS ? 0 : 1),"wrong exclusive response");
        check(memory_zero==(RETAIN_BINDINGS ? 'h33333333 : 'h44444444),"wrong effect");
        retire(a,'h1001); done_case();

        reset_case("interference");
        issue('h1001,0,1,0,0,a); retire(a,'h1001);
        issue('h1002,1,0,0,'h33333333,b); retire(b,'h1002);
        issue('h1001,1,1,0,'h44444444,a);
        check(!updated && response_code==0 && memory_zero=='h33333333,"interference ignored");
        retire(a,'h1001); done_case();

        reset_case("unsupported_target"); support_exclusive=0;
        issue('h1001,0,1,0,0,a); check(response_code==0,"unsupported read EXOKAY"); retire(a,'h1001);
        issue('h1001,1,1,0,'h22222222,a);
        check(updated && response_code==0,"unsupported target must perform ordinary write");
        retire(a,'h1001); done_case();

        reset_case("multiple_outstanding");
        issue('h1001,0,0,0,0,a); issue('h1001,0,0,1,0,b);
        check(a==b,"same source uses different IDs"); retire(a,'h1001,3);
        issue('h1002,0,0,1,0,c); check(c!=a,"live mapping reused");
        retire(b,'h1001); retire(c,'h1002); done_case();

        reset_case("same_edge_retirement");
        issue('h1001,0,0,0,0,a);
        @(negedge clk); request_valid=1; response_valid=1; response_id=TID_WIDTH'(a);
        #1; check(request_ready && response_ready,"simultaneous handshakes not ready");
        @(posedge clk); #1;
        @(negedge clk); request_valid=0; response_valid=0;
        retire(a,'h1001); done_case();

        reset_case("counter_saturation");
        for (int i=0;i<7;i++) issue('h1001,0,0,0,0,a);
        @(negedge clk); request_valid=1; #1;
        check(!request_ready && !target_valid,"counter overflow not blocked");
        repeat(3) @(negedge clk);
        reset_n=0; request_valid=0; // Coordinated reset abandons the blocked offer.
        done_case();

        reset_case("target_backpressure");
        @(negedge clk); target_ready=0; request_valid=1; request_source='h1001;
        repeat(3) begin @(posedge clk); #1; check(!request_ready,"request accepted while stalled"); end
        @(negedge clk); target_ready=1; #1; a=int'(target_id);
        @(posedge clk); #1;
        @(negedge clk); request_valid=0;
        retire(a,'h1001); done_case();

        reset_case("stalled_offer_survives_retirement");
        issue('h1001,0,0,0,0,a);
        @(negedge clk); request_source='h1002; request_valid=1; target_ready=0;
        #1; b=int'(target_id);
        @(posedge clk); #1;
        retire(a,'h1001);
        check(int'(target_id)==b,"stalled target ID changed when earlier slot freed");
        @(negedge clk); target_ready=1;
        @(posedge clk); #1;
        @(negedge clk); request_valid=0;
        retire(b,'h1002); done_case();

        reset_case("abandoned_sequences");
        for (int i=0;i<ENTRIES;i++) begin
            issue('h2000+i,0,1,0,0,tid); retire(tid,'h2000+i);
        end
        if (RETAIN_BINDINGS) begin
            issue('h2000,0,0,0,0,tid); retire(tid,'h2000);
        end
        @(negedge clk); request_source='h4000; request_valid=1; #1;
        check(request_ready==!RETAIN_BINDINGS,"wrong table-full behavior");
        if (RETAIN_BINDINGS) begin
            repeat(3) begin @(posedge clk); #1; check(!request_ready,"full table accepted new source"); end
            @(negedge clk); reset_n=0; request_valid=0;
        end else begin
            tid=int'(target_id); @(posedge clk); #1;
            @(negedge clk); request_valid=0; retire(tid,'h4000);
        end
        done_case();
        $fclose(trace_file);
        $display("CAMPAIGN_PASS cases=%0d entries=%0d retain=%0d",count,ENTRIES,RETAIN_BINDINGS);
        $finish;
    end
    initial begin #1000000; $fatal(1,"testbench timeout"); end
endmodule
