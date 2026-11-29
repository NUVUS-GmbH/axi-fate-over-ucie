// Requirements-level ID remapper, not a complete AXI bridge.
// A request handshake represents one accepted AR or assembled AW/W transaction.
// A response handshake represents its terminal RLAST or B response.
// The caller preserves per-channel same-ID order; this module only translates IDs.
module exclusive_id_mapper #(
    parameter int SOURCE_WIDTH = 16,
    parameter int ENTRIES = 256,
    parameter int TID_WIDTH = $clog2(ENTRIES),
    parameter int COUNT_WIDTH = 8,
    parameter bit RETAIN_BINDINGS = 1
) (
    input logic clk, reset_n,
    input logic request_valid,
    output logic request_ready,
    input logic [SOURCE_WIDTH-1:0] request_source,
    output logic target_valid,
    input logic target_ready,
    output logic [TID_WIDTH-1:0] target_id,
    input logic response_valid,
    output logic response_ready,
    input logic [TID_WIDTH-1:0] response_id,
    output logic source_valid,
    input logic source_ready,
    output logic [SOURCE_WIDTH-1:0] response_source
);
    logic occupied [ENTRIES];
    logic [SOURCE_WIDTH-1:0] owner [ENTRIES];
    logic [COUNT_WIDTH-1:0] outstanding [ENTRIES];
    integer selected;
    logic offer_locked;
    logic [TID_WIDTH-1:0] offered_id;
    logic request_fire, response_fire, response_known;

    always_comb begin
        selected = -1;
        for (int i = 0; i < ENTRIES; i++)
            if (occupied[i] && owner[i] == request_source) selected = i;
        if (selected == -1)
            for (int i = ENTRIES-1; i >= 0; i--)
                if (!occupied[i]) selected = i;
        if (offer_locked) selected = int'(offered_id);
        target_id = '0;
        target_valid = 0;
        if (selected >= 0) begin
            target_id = TID_WIDTH'(selected);
            target_valid = reset_n && request_valid && !(&outstanding[selected]);
        end
        request_ready = reset_n && target_ready && selected >= 0;
        if (selected >= 0) request_ready &= !(&outstanding[selected]);
        response_known = 0;
        response_source = '0;
        if (int'(response_id) < ENTRIES) begin
            response_known = occupied[response_id] && outstanding[response_id] != 0;
            response_source = owner[response_id];
        end
        source_valid = reset_n && response_valid && response_known;
        response_ready = reset_n && source_ready && response_known;
        request_fire = target_valid && target_ready;
        response_fire = source_valid && source_ready;
    end

    always_ff @(posedge clk) begin
        if (!reset_n) begin
            offer_locked <= 0;
            offered_id <= '0;
            for (int i = 0; i < ENTRIES; i++) begin
                occupied[i] <= 0;
                owner[i] <= '0;
                outstanding[i] <= '0;
            end
        end else begin
            if (request_fire) offer_locked <= 0;
            else if (target_valid && !target_ready) begin
                offer_locked <= 1;
                offered_id <= target_id;
            end
            for (int i = 0; i < ENTRIES; i++) begin
                case ({request_fire && selected == i,
                       response_fire && int'(response_id) == i})
                    2'b10: begin
                        occupied[i] <= 1;
                        owner[i] <= request_source;
                        outstanding[i] <= outstanding[i] + 1'b1;
                    end
                    2'b01: begin
                        outstanding[i] <= outstanding[i] - 1'b1;
                        if (!RETAIN_BINDINGS && outstanding[i] == 1) occupied[i] <= 0;
                    end
                    default: ; // Simultaneous issue/retirement preserves occupancy/count.
                endcase
            end
        end
    end

`ifndef SYNTHESIS
    // Assertions check local contracts, not complete AXI protocol conformance.
    assert property (@(posedge clk) disable iff (!reset_n)
        request_fire |-> request_valid && request_ready);
    assert property (@(posedge clk) disable iff (!reset_n)
        response_valid |-> response_known);
    assert property (@(posedge clk) disable iff (!reset_n)
        source_valid && !source_ready |=> source_valid && $stable(response_source));
    assert property (@(posedge clk) disable iff (!reset_n)
        target_valid && !target_ready |=> target_valid && $stable(target_id));
    assert property (@(posedge clk) disable iff (!reset_n)
        request_valid && !request_ready |=> request_valid && $stable(request_source));
    generate for (genvar g = 0; g < ENTRIES; g++) begin : binding_checks
        assert property (@(posedge clk) disable iff (!reset_n)
            outstanding[g] != 0 |-> occupied[g]);
        if (RETAIN_BINDINGS) begin : retained
            assert property (@(posedge clk) disable iff (!reset_n)
                occupied[g] |=> occupied[g] && $stable(owner[g]));
        end
    end endgenerate
`endif
endmodule
