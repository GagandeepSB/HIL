`timescale 1ns/1ps
module bench;
    reg clk = 0, resetn = 0;
    always #5 clk = !clk;
    wire valid, tx;
    wire [31:0] addr, data;
    wire [3:0] mask;
    reg [31:0] seed;
    integer delay_cycles, waited = 0, sends = 0, reads = 0, writes = 0;
    reg done = 0, received = 0;
    wire external_io = valid && addr[31:24] == 3;
    wire ready = external_io && waited == delay_cycles;
    wire [31:0] stimulus = seed ^ ($test$plusargs("corrupt") ? 32'h100 : 0);
    picosoc #(.MEM_WORDS(1024), .PROGADDR_RESET(0), .ENABLE_COMPRESSED(0),
              .ENABLE_MUL(0), .ENABLE_DIV(0)) dut (
        .clk(clk), .resetn(resetn), .ser_rx(1'b1), .ser_tx(tx),
        .irq_5(1'b0), .irq_6(1'b0), .irq_7(1'b0),
        .iomem_valid(valid), .iomem_ready(ready), .iomem_addr(addr),
        .iomem_wstrb(mask), .iomem_wdata(data), .iomem_rdata(stimulus),
        .flash_io0_di(1'b0), .flash_io1_di(1'b0),
        .flash_io2_di(1'b0), .flash_io3_di(1'b0));

    initial begin
        if (!$value$plusargs("seed=%h",seed) || !$value$plusargs("delay=%d",delay_cycles))
            $fatal(1,"missing stimulus");
        $readmemh("firmware.hex", dut.memory.mem);
        repeat (8) @(negedge clk);
        resetn = 1;
        repeat (20000) @(negedge clk);
        $fatal(1,"timeout");
    end

    always @(posedge clk) if (resetn) begin
        if (dut.cpu.trap) $fatal(1,"CPU trap");
        if (external_io && !ready) waited <= waited + 1;
        else waited <= 0;
        if (ready) begin
            if (addr === 32'h03000000 && mask === 0 && !sends) sends <= 1;
            else if (addr === 32'h03000004 && mask === 15 && sends && !done) begin
                if (data !== (seed ^ 32'ha55a5aa5)) $fatal(1,"bad signature");
                done <= 1;
            end else $fatal(1,"bad IO ordering");
        end
        if (dut.mem_valid && dut.mem_ready && !dut.mem_instr &&
            dut.mem_addr >= 2048 && dut.mem_addr < 2176) begin
            if (dut.mem_wstrb === 15) begin
                if (dut.mem_addr !== 2048 + 4*writes || reads ||
                    dut.mem_wdata !== (seed ^ (32'h01010101*writes))) $fatal(1,"bad SRAM store");
                writes <= writes + 1;
            end else begin
                if (dut.mem_wstrb !== 0 || writes != 32 || dut.mem_addr !== 2172 - 4*reads ||
                    dut.mem_rdata !== (seed ^ (32'h01010101*(31-reads)))) $fatal(1,"bad SRAM load");
                reads <= reads + 1;
            end
        end
        if (done && received) begin
            if (writes != 32 || reads != 32) $fatal(1,"missing transfers");
            $display("PASS %08h %0d",seed,delay_cycles);
            $finish;
        end
    end
    integer bit_index, clocks;
    initial begin
        wait(resetn);
        @(negedge tx);
        clocks = 8 + (seed & 7);
        repeat (clocks/2) @(negedge clk);
        if (tx !== 0) $fatal(1,"UART start");
        for (bit_index=0; bit_index<8; bit_index=bit_index+1) begin
            repeat (clocks) @(negedge clk);
            if (tx !== seed[bit_index]) $fatal(1,"UART data");
        end
        repeat (clocks) @(negedge clk);
        if (tx !== 1) $fatal(1,"UART stop");
        received = 1;
    end
endmodule
