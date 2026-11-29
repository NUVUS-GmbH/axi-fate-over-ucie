`timescale 1ns/1ps
module early_response_tb;
reg clk=0; always #5 clk=~clk;
reg rst=0, en=0, aw=0, w=0, remote_valid=0;
reg [1:0] remote_resp=0;
wire awready,wready,bvalid,remote_ready,done,err;
wire [1:0] bresp;
integer responses=0,errors=0;
always @(posedge clk) if(rst) begin
 if(bvalid) begin responses=responses+1; if(bresp!==0) $fatal(1,"unexpected local code"); end
 if(err) errors=errors+1;
end
AOU_EARLY_BRESP_CTRL_AWCACHE #(.AXI_DATA_WD(32),.AXI_ADDR_WD(32),.AXI_ID_WD(4),.WR_MO_CNT(4),.AW_W_FIFO_CNT_DEPTH(4),.PENDING_CNT_WD(4)) dut (
.I_CLK(clk),.I_RESETN(rst),
.I_AXI_S_AWID(4'd1),.I_AXI_S_AWADDR(32'd0),.I_AXI_S_AWLEN(8'd0),.I_AXI_S_AWSIZE(3'd2),.I_AXI_S_AWBURST(2'd1),.I_AXI_S_AWLOCK(1'b0),.I_AXI_S_AWCACHE(4'd1),.I_AXI_S_AWPROT(3'd0),.I_AXI_S_AWQOS(4'd0),.I_AXI_S_AWVALID(aw),.O_AXI_S_AWREADY(awready),
.I_AXI_S_WDATA(32'hA5),.I_AXI_S_WSTRB(4'hf),.I_AXI_S_WLAST(1'b1),.I_AXI_S_WVALID(w),.O_AXI_S_WREADY(wready),
.O_AXI_S_BRESP(bresp),.O_AXI_S_BVALID(bvalid),.I_AXI_S_BREADY(1'b1),
.I_AXI_M_AWREADY(1'b1),.I_AXI_M_WREADY(1'b1),.I_AXI_M_BID(4'd1),.I_AXI_M_BRESP(remote_resp),.I_AXI_M_BUSER(16'd0),.I_AXI_M_BVALID(remote_valid),.O_AXI_M_BREADY(remote_ready),
.I_EARLY_BRESP_EN(en),.I_EARLY_BRESP_ALWAYS_EN(1'b0),.O_BRESP_DONE(done),.O_BRESP_ERR(err),.I_SFR_WDT_EN(1'b0),.I_SFR_WDT_THRESHOLD(32'd10));
task cycles(input integer n); repeat(n) begin @(posedge clk); #1; end endtask
initial begin
 cycles(2); @(negedge clk); rst=1; en=1; cycles(3);
 @(negedge clk); aw=1; @(posedge clk); if(!awready) $fatal(1,"AW blocked"); @(negedge clk); aw=0; w=1;
 @(posedge clk); if(!wready) $fatal(1,"W blocked"); @(negedge clk); w=0;
 cycles(10); if(responses!=1 || done!==0) $fatal(1,"early OKAY / pending mismatch");
 $display("PASS early_OKAY_before_remote_response");
 @(negedge clk); remote_resp=2; remote_valid=1;
 @(posedge clk); if(!remote_ready) $fatal(1,"remote B blocked"); @(negedge clk); remote_valid=0;
 cycles(4); if(errors!=1 || responses!=1 || done!==1) $fatal(1,"late error handling mismatch");
 $display("PASS remote_SLVERR_signaled_without_second_local_response");
 $finish;
end
initial begin #10000; $fatal(1,"test timeout"); end
endmodule
