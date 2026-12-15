#include "hil/rv32.hpp"

#include <utility>

namespace hil::rv32 {
namespace {
Word extend(Word value, unsigned bits) {
    const Word sign = 1u << (bits - 1);
    return (value ^ sign) - sign;
}

bool less_signed(Word a, Word b) {
    return (a ^ 0x80000000u) < (b ^ 0x80000000u);
}

Word arithmetic_right(Word a, unsigned shift) {
    return (a >> 31) ? ~(~a >> shift) : a >> shift;
}
}  // namespace

Core::Core(std::vector<Word> program) : program_(std::move(program)) {}

void Core::reset() {
    pc_ = 0;
    registers_.fill(0);
    ram_.fill(0);
}

Commit Core::step() {
    Commit e;
    e.pc = pc_;
    e.next_pc = pc_ + 4;
    auto trap = [&](const char* cause) {
        Commit fault;
        fault.pc = fault.next_pc = pc_;
        fault.instruction = e.instruction;
        fault.trap = cause;
        return fault;
    };
    if (pc_ / 4 >= program_.size()) return trap("fetch-access");
    const Word ins = e.instruction = program_[pc_ / 4];
    const Word op = ins & 127;
    const Word f = (ins >> 12) & 7;
    const Word high = ins >> 25;
    const Word a = registers_[(ins >> 15) & 31];
    const Word b = registers_[(ins >> 20) & 31];
    const Word imm = extend(ins >> 20, 12);
    e.rd = (ins >> 7) & 31;

    switch (op) {
    case 0x37: e.result = ins & 0xfffff000u; break; // LUI
    case 0x17: e.result = pc_ + (ins & 0xfffff000u); break; // AUIPC
    case 0x33: // register ALU
    case 0x13: { // immediate ALU
        const bool reg = op == 0x33;
        const Word rhs = reg ? b : imm;
        const unsigned shift = rhs & 31;
        if (reg && high && !(high == 32 && (f == 0 || f == 5))) return trap("illegal");
        switch (f) {
        case 0: e.result = reg && high ? a - b : a + rhs; break;
        case 1:
            if (high) return trap("illegal");
            e.result = a << shift;
            break;
        case 2: e.result = less_signed(a, rhs); break;
        case 3: e.result = a < rhs; break;
        case 4: e.result = a ^ rhs; break;
        case 5:
            if (high != 0 && high != 32) return trap("illegal");
            e.result = high ? arithmetic_right(a, shift) : a >> shift;
            break;
        case 6: e.result = a | rhs; break;
        case 7: e.result = a & rhs; break;
        }
        break;
    }
    case 0x63: { // conditional branch
        const Word offset = extend(((ins >> 31) << 12) | ((ins & 128) << 4) |
                                   ((ins >> 20) & 0x7e0) | ((ins >> 7) & 30), 13);
        e.rd = 0;
        e.branch = true;
        switch (f) {
        case 0: e.taken = a == b; break;
        case 1: e.taken = a != b; break;
        case 4: e.taken = less_signed(a, b); break;
        case 5: e.taken = !less_signed(a, b); break;
        case 6: e.taken = a < b; break;
        case 7: e.taken = a >= b; break;
        default: return trap("illegal");
        }
        if (e.taken) e.next_pc = pc_ + offset;
        break;
    }
    case 0x6f: // JAL
        e.result = pc_ + 4;
        e.next_pc = pc_ + extend(((ins >> 31) << 20) | (ins & 0xff000) |
                                 ((ins >> 9) & 0x800) | ((ins >> 20) & 0x7fe), 21);
        break;
    case 0x67: // JALR
        if (f) return trap("illegal");
        e.result = pc_ + 4;
        e.next_pc = (a + imm) & ~1u;
        break;
    case 0x03:
    case 0x23: {
        const bool store = op == 0x23;
        if (f == 3 || f > (store ? 2u : 5u)) return trap("illegal");
        e.memory = store ? 'W' : 'R';
        e.bytes = 1u << (f & 3);
        e.address = a + (store ? extend((high << 5) | e.rd, 12) : imm);
        if (e.address % e.bytes) return trap(store ? "store-align" : "load-align");
        if (e.address > ram_.size() - e.bytes) return trap(store ? "store-access" : "load-access");
        for (unsigned i = 0; i < e.bytes; ++i) {
            auto& byte = ram_[e.address + i];
            if (store) byte = static_cast<std::uint8_t>(b >> (8 * i));
            e.data |= Word(byte) << (8 * i);
        }
        if (store) e.rd = 0;
        else e.result = f < 4 ? extend(e.data, e.bytes * 8) : e.data;
        break;
    }
    default:
        if (ins == 0x00100073) return trap("breakpoint");
        if (ins == 0x00000073) return trap("ecall");
        return trap("illegal");
    }
    if (e.next_pc & 3) return trap("instruction-align");
    if (e.rd) registers_[e.rd] = e.result;
    else e.result = 0;
    pc_ = e.next_pc;
    return e;
}

void Timing::observe(const Commit& e) {
    if (e.trap) return;
    ++retired;
    ++cycles;
    if (e.memory != '-') {
        const Word line = e.address / 16;
        auto& tag = tags_[line % tags_.size()];
        if (tag != line + 1) { // zero is invalid
            tag = line + 1;
            ++misses;
            cycles += penalty_;
        }
    }
    if (e.branch) {
        auto& prediction = predictor_[(e.pc / 4) % predictor_.size()];
        if (prediction != e.taken) {
            ++mispredictions;
            cycles += 3;
        }
        prediction = e.taken;
    }
}

}  // namespace hil::rv32
