// Test target contract, not production RTL. No original source ID is visible.
// Two aligned 32-bit locations; fixed one-beat INCR, non-bufferable accesses.
module exclusive_target_model #(
    parameter int ENTRIES = 256,
    parameter int TID_WIDTH = $clog2(ENTRIES)
)(
    input logic clk, reset_n, accept, write_request, exclusive_request,
    input logic support_exclusive,
    input logic [TID_WIDTH-1:0] target_id,
    input logic address_word,
    input logic [31:0] write_data,
    output logic [1:0] response_code,
    output logic updated,
    output logic [31:0] memory_zero,
    output integer effect_count
);
    logic reservation_valid [ENTRIES];
    logic reservation_address [ENTRIES];
    logic [31:0] memory [2];
    assign memory_zero = memory[0];
    always @(posedge clk) begin
        if (!reset_n) begin
            for (int i=0; i<ENTRIES; i++) begin
                reservation_valid[i] = 0;
                reservation_address[i] = 0;
            end
            memory[0] = 32'h11111111;
            memory[1] = 0;
            response_code = 0;
            updated = 0;
            effect_count = 0;
        end else if (accept) begin
            response_code = 0;
            updated = 0;
            if (!write_request) begin
                if (exclusive_request && support_exclusive) begin
                    reservation_valid[target_id] = 1;
                    reservation_address[target_id] = address_word;
                    response_code = 1; // EXOKAY
                end
            end else if (!exclusive_request || !support_exclusive ||
                         (reservation_valid[target_id] &&
                          reservation_address[target_id] == address_word)) begin
                response_code = (exclusive_request && support_exclusive) ? 2'b01 : 2'b00;
                memory[address_word] = write_data;
                effect_count++;
                updated = 1;
                for (int i=0; i<ENTRIES; i++)
                    if (reservation_address[i] == address_word) reservation_valid[i] = 0;
            end
        end
    end
endmodule
