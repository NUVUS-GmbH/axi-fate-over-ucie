`timescale 1ns/1ps
// Independent component probe. Not the upstream UVM qualification suite.
module watchdog_tb;
  reg clk=0, rst=0, en=0, aw=0, b=0;
  reg [31:0] threshold=3;
  reg [3:0] pending=0;
  wire timeout;
  integer pulses=0;
  always #5 clk=~clk;
  AOU_WRITE_TRANS_WDT #(.BOS_PARAM_WR_CNT_WD(4)) dut(
    .I_ACLK(clk), .I_RESETN_ACLK(rst), .I_SFR_WDT_EN(en),
    .I_SFR_WDT_THRESHOLD(threshold), .I_AXI_AW_HS(aw),
    .I_AXI_B_HS(b), .I_WR_PEND_CNT(pending),
    .O_AXI_WR_TRANS_TIMEOUT_ERR(timeout));
  always @(posedge clk) if(timeout) pulses=pulses+1;
  task step; begin @(posedge clk); #1; end endtask
  task reset; begin
    @(negedge clk); rst=0; en=0; aw=0; b=0; pending=0;
    step; @(negedge clk); rst=1; pulses=0;
  end endtask
  initial begin
    reset; en=0; pending=1; repeat(8) step;
    if(pulses!=0) $fatal(1,"disabled timer fired");
    $display("PASS disabled");
    reset; en=1; pending=0; repeat(8) step;
    if(pulses!=0) $fatal(1,"empty timer fired");
    $display("PASS no_outstanding");
    reset; en=1; pending=1; repeat(8) step;
    if(pulses!=1) $fatal(1,"idle timer did not fire once");
    $display("PASS outstanding_idle_timeout");
    @(negedge clk); en=0; step; @(negedge clk); en=1;
    repeat(8) step;
    if(pulses!=1) $fatal(1,"enable toggle rearmed sticky timer");
    $display("PASS no_rearm_by_enable_toggle");
    reset; en=1; pending=1;
    repeat(8) begin
      @(negedge clk); aw=1; step;
      @(negedge clk); aw=0; step;
    end
    if(pulses!=0) $fatal(1,"AW progress did not restart timer");
    $display("PASS AW_progress_defers_timeout");
    repeat(8) step;
    if(pulses!=1) $fatal(1,"timeout absent after AW progress stops");
    $display("PASS timeout_after_progress_stops");
    reset; en=1; pending=1;
    repeat(8) begin
      @(negedge clk); b=1; step;
      @(negedge clk); b=0; step;
    end
    if(pulses!=0) $fatal(1,"B progress did not restart timer");
    $display("PASS B_progress_defers_timeout");
    reset; en=1; pending=1; repeat(8) step;
    if(pulses!=1) $fatal(1,"reset did not rearm");
    $display("PASS reset_rearms");
    $finish;
  end
  initial begin #10000; $fatal(1,"probe deadline"); end
endmodule
