`timescale 1ns/1ps
// External component probe: stimuli shared with the independent SystemC profile.
module scenario_tb;
reg clk=0; always #5 clk=~clk;
reg rst=0,en=0,always_en=0,locked=0,aw=0,w=0,remote_valid=0,ready=1,wdten=0;
reg wlast=1; reg [7:0] awlen=0;
reg aw_seen=0,w_seen=0,remote_seen=0;
wire aw_valid=aw && !aw_seen, w_valid=w && !w_seen, r_valid=remote_valid && !remote_seen;
reg [3:0] awid=0,rid=0,cache=0;
reg [1:0] remote_resp=0;
reg [31:0] threshold=0;
wire awready,wready,bvalid,remote_ready,done,err,timeout;
wire [1:0] bresp;
wire [3:0] bid;
integer fd,n,c=0;
string path;
reg held=0;
reg [5:0] held_response;
AOU_EARLY_BRESP_CTRL_AWCACHE #(.AXI_DATA_WD(32),.AXI_ADDR_WD(32),.AXI_ID_WD(4),.WR_MO_CNT(4),.AW_W_FIFO_CNT_DEPTH(4),.PENDING_CNT_WD(4)) dut (
.I_CLK(clk),.I_RESETN(rst),
.I_AXI_S_AWID(awid),.I_AXI_S_AWADDR(32'd0),.I_AXI_S_AWLEN(awlen),.I_AXI_S_AWSIZE(3'd2),.I_AXI_S_AWBURST(2'd1),.I_AXI_S_AWLOCK(locked),.I_AXI_S_AWCACHE(cache),.I_AXI_S_AWPROT(3'd0),.I_AXI_S_AWQOS(4'd0),.I_AXI_S_AWVALID(aw_valid),.O_AXI_S_AWREADY(awready),
.I_AXI_S_WDATA(32'hA5),.I_AXI_S_WSTRB(4'hf),.I_AXI_S_WLAST(wlast),.I_AXI_S_WVALID(w_valid),.O_AXI_S_WREADY(wready),
.O_AXI_S_BID(bid),.O_AXI_S_BRESP(bresp),.O_AXI_S_BVALID(bvalid),.I_AXI_S_BREADY(ready),
.I_AXI_M_AWREADY(1'b1),.I_AXI_M_WREADY(1'b1),.I_AXI_M_BID(rid),.I_AXI_M_BRESP(remote_resp),.I_AXI_M_BUSER(16'd0),.I_AXI_M_BVALID(r_valid),.O_AXI_M_BREADY(remote_ready),
.I_EARLY_BRESP_EN(en),.I_EARLY_BRESP_ALWAYS_EN(always_en),.O_BRESP_DONE(done),.O_BRESP_ERR(err),.O_AXI_WR_TRANS_TIMEOUT_ERR(timeout),.I_SFR_WDT_EN(wdten),.I_SFR_WDT_THRESHOLD(threshold));

initial begin
 if(!$value$plusargs("stimulus=%s",path)) $fatal(1,"missing stimulus");
 fd=$fopen(path,"r"); if(!fd) $fatal(1,"cannot open stimulus");
 while(!$feof(fd)) begin
  @(negedge clk);
  n=$fscanf(fd,"%d %d %d %d %d %d %d %d %d %d %d %d %d %d %d %d\n",rst,en,always_en,cache,locked,awid,aw,w,remote_valid,rid,remote_resp,ready,wdten,threshold,wlast,awlen);
  if(n!=16) $fatal(1,"bad stimulus");
  if(!aw) aw_seen=0; if(!w) w_seen=0; if(!remote_valid) remote_seen=0;
  @(posedge clk);
  if(!rst) begin aw_seen=0; w_seen=0; remote_seen=0; held=0; $display("EV %0d RESET 0 0",c); end
  else begin
   if(held && (!bvalid || {bid,bresp}!==held_response)) $fatal(1,"B offer changed under backpressure");
   held=bvalid && !ready; held_response={bid,bresp};
   if(aw_valid && !awready) $display("EV %0d AW_STALL %0d 0",c,awid);
   if(w_valid && !wready) $display("EV %0d W_STALL 0 0",c);
   if(r_valid && !remote_ready) $display("EV %0d REMOTE_STALL %0d %0d",c,rid,remote_resp);
   if(aw_valid && awready) $display("EV %0d AW %0d 0",c,awid);
   if(w_valid && wready) $display("EV %0d W 0 %0d",c,wlast);
   if(bvalid) $display("EV %0d OFFER %0d %0d",c,bid,bresp);
   if(bvalid && ready) $display("EV %0d B %0d %0d",c,bid,bresp);
   if(r_valid && remote_ready) $display("EV %0d REMOTE %0d %0d",c,rid,remote_resp);
   if(err) $display("EV %0d ERROR %0d %0d",c,rid,remote_resp);
   if(timeout) $display("EV %0d TIMEOUT 0 0",c);
   aw_seen <= aw_seen || (aw_valid && awready);
   w_seen <= w_seen || (w_valid && wready);
   remote_seen <= remote_seen || (r_valid && remote_ready);
  end
  #1; $display("EV %0d DONE %0d 0",c,done); c=c+1;
 end
 $fclose(fd); $finish;
end
initial begin #100000; $fatal(1,"deadline"); end
endmodule
