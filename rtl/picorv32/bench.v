`timescale 1ns/1ps
module bench;
    reg clk = 0, resetn = 0;
    always #5 clk = !clk;
    wire valid, fetch, retired, trapped, halt;
    wire [31:0] addr, wdata, pc, insn, npc, result, ma, mr, mw;
    wire [4:0] rd;
    wire [3:0] strobes, rm, wm;
    reg [31:0] rom [0:1023];
    reg [31:0] ram [0:1023];
    wire [31:0] rdata = fetch ? rom[addr[11:2]] : ram[addr[11:2]];

    picorv32 #(.REGS_INIT_ZERO(1), .ENABLE_COUNTERS(0)) dut (
        .clk(clk), .resetn(resetn), .trap(halt), .irq(32'b0),
        .mem_valid(valid), .mem_ready(valid), .mem_instr(fetch),
        .mem_addr(addr), .mem_wdata(wdata), .mem_wstrb(strobes), .mem_rdata(rdata),
        .rvfi_valid(retired), .rvfi_trap(trapped), .rvfi_insn(insn),
        .rvfi_pc_rdata(pc), .rvfi_pc_wdata(npc), .rvfi_rd_addr(rd), .rvfi_rd_wdata(result),
        .rvfi_mem_addr(ma), .rvfi_mem_rmask(rm), .rvfi_mem_wmask(wm),
        .rvfi_mem_rdata(mr), .rvfi_mem_wdata(mw)
    );
    integer i;
    initial begin
        for (i = 0; i < 1024; i = i+1) ram[i] = 0;
        $readmemh("program.hex", rom);
        repeat (4) @(negedge clk);
        resetn = 1;
        repeat (10000) @(negedge clk);
        $fatal(1, "timeout");
    end
    integer lane;
    always @(posedge clk) if (resetn && valid) begin
        if (addr >= 4096) $fatal(1, "address outside fixture");
        for (lane = 0; lane < 4; lane = lane+1)
            if (strobes[lane]) ram[addr[11:2]][8*lane+:8] <= wdata[8*lane+:8];
    end
    always @(negedge clk) if (resetn && retired) begin
        $display("RVFI %d %d %d %d %d %d %d %d %d %d %d", pc,insn,npc,rd,result,ma,rm,wm,mr,mw,trapped);
        if (trapped) $finish;
    end
endmodule
