#include "cpu_common.h"

void fetch(CPU *cpu)
{
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK) return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);
    cpu->rA = RNONE;
    cpu->rB = RNONE;
    cpu->valC = 0;

    switch (cpu->icode) {
    case I_HALT:
        cpu->valP = cpu->pc + 1;
        cpu->stat = HLT;
        return;
    case I_NOP:
    case I_RET:
        cpu->valP = cpu->pc + 1;
        return;
    case I_RRMOVQ:
    case I_ALU:
    case I_RMMOVQ:
    case I_MRMOVQ: {
        uint64_t regs = read_mem(cpu, cpu->pc + 1, 1);
        if (cpu->stat != AOK) return;
        cpu->rA = (int)(regs >> 4);
        cpu->rB = (int)(regs & 15);
        if (cpu->rA == RNONE || cpu->rB == RNONE) {
            cpu->stat = INS;
            return;
        }
        if (cpu->icode == I_RRMOVQ && cpu->ifun > 6) {
            cpu->stat = INS;
            return;
        }
        if (cpu->icode == I_ALU && cpu->ifun > 3) {
            cpu->stat = INS;
            return;
        }
        if ((cpu->icode == I_RMMOVQ || cpu->icode == I_MRMOVQ) &&
            cpu->ifun != 0) {
            cpu->stat = INS;
            return;
        }
        if (cpu->icode == I_RMMOVQ || cpu->icode == I_MRMOVQ) {
            cpu->valC = read_mem(cpu, cpu->pc + 2, 8);
            if (cpu->stat != AOK) return;
            cpu->valP = cpu->pc + 10;
        } else {
            cpu->valP = cpu->pc + 2;
        }
        return;
    }
    case I_IRMOVQ: {
        uint64_t regs = read_mem(cpu, cpu->pc + 1, 1);
        if (cpu->stat != AOK) return;
        cpu->rA = (int)(regs >> 4);
        cpu->rB = (int)(regs & 15);
        if (cpu->ifun != 0 || cpu->rB == RNONE) {
            cpu->stat = INS;
            return;
        }
        cpu->valC = read_mem(cpu, cpu->pc + 2, 8);
        if (cpu->stat != AOK) return;
        cpu->valP = cpu->pc + 10;
        return;
    }
    case I_JMP:
    case I_CALL: {
        if (cpu->icode == I_JMP && cpu->ifun > 6) {
            cpu->stat = INS;
            return;
        }
        if (cpu->icode == I_CALL && cpu->ifun != 0) {
            cpu->stat = INS;
            return;
        }
        cpu->valC = read_mem(cpu, cpu->pc + 1, 8);
        if (cpu->stat != AOK) return;
        cpu->valP = cpu->pc + 9;
        return;
    }
    case I_PUSHQ:
    case I_POPQ: {
        uint64_t regs = read_mem(cpu, cpu->pc + 1, 1);
        if (cpu->stat != AOK) return;
        cpu->rA = (int)(regs >> 4);
        cpu->rB = (int)(regs & 15);
        if (cpu->ifun != 0 || cpu->rA == RNONE) {
            cpu->stat = INS;
            return;
        }
        cpu->valP = cpu->pc + 2;
        return;
    }
    default:
        cpu->stat = INS;
        return;
    }
}

void decode(CPU *cpu)
{
    cpu->valA = 0;
    cpu->valB = 0;
    switch (cpu->icode) {
    case I_RRMOVQ:
        cpu->valA = cpu->reg[cpu->rA];
        break;
    case I_ALU:
    case I_RMMOVQ:
        cpu->valA = cpu->reg[cpu->rA];
        cpu->valB = cpu->reg[cpu->rB];
        break;
    case I_MRMOVQ:
        cpu->valB = cpu->reg[cpu->rB];
        break;
    case I_CALL:
    case I_PUSHQ:
        if (cpu->icode == I_PUSHQ)
            cpu->valA = cpu->reg[cpu->rA];
        cpu->valB = cpu->reg[RSP];
        break;
    case I_RET:
    case I_POPQ:
        cpu->valA = cpu->reg[RSP];
        cpu->valB = cpu->reg[RSP];
        break;
    default:
        break;
    }
}

void execute(CPU *cpu)
{
    cpu->valE = 0;
    cpu->cnd = 0;
    switch (cpu->icode) {
    case I_ALU: {
        uint64_t a = cpu->valA;
        uint64_t b = cpu->valB;
        uint64_t r = 0;
        int of = 0;
        switch (cpu->ifun) {
        case 0:
            r = b + a;
            of = (int)(((a ^ r) & (b ^ r)) >> 63) & 1;
            break;
        case 1:
            r = b - a;
            of = (int)(((b ^ a) & (b ^ r)) >> 63) & 1;
            break;
        case 2:
            r = b & a;
            break;
        default:
            r = b ^ a;
            break;
        }
        cpu->valE = r;
        cpu->zf = (r == 0);
        cpu->sf = (int)(r >> 63) & 1;
        cpu->of = of;
        break;
    }
    case I_RRMOVQ:
        cpu->valE = cpu->valA;
        cpu->cnd = check_cond(cpu, cpu->ifun);
        break;
    case I_IRMOVQ:
        cpu->valE = cpu->valC;
        break;
    case I_RMMOVQ:
    case I_MRMOVQ:
        cpu->valE = cpu->valB + cpu->valC;
        break;
    case I_JMP:
        cpu->cnd = check_cond(cpu, cpu->ifun);
        break;
    case I_CALL:
    case I_PUSHQ:
        cpu->valE = cpu->valB - 8;
        break;
    case I_RET:
    case I_POPQ:
        cpu->valE = cpu->valB + 8;
        break;
    default:
        break;
    }
}

void memory_stage(CPU *cpu)
{
    cpu->valM = 0;
    switch (cpu->icode) {
    case I_RMMOVQ:
        write_mem(cpu, cpu->valE, 8, cpu->valA);
        break;
    case I_MRMOVQ:
        cpu->valM = read_mem(cpu, cpu->valE, 8);
        break;
    case I_PUSHQ:
        write_mem(cpu, cpu->valE, 8, cpu->valA);
        break;
    case I_CALL:
        write_mem(cpu, cpu->valE, 8, cpu->valP);
        break;
    case I_POPQ:
    case I_RET:
        cpu->valM = read_mem(cpu, cpu->valA, 8);
        break;
    default:
        break;
    }
}

void write_back(CPU *cpu)
{
    int dstE = RNONE;
    int dstM = RNONE;
    switch (cpu->icode) {
    case I_RRMOVQ:
        if (cpu->cnd) dstE = cpu->rB;
        break;
    case I_IRMOVQ:
    case I_ALU:
        dstE = cpu->rB;
        break;
    case I_MRMOVQ:
        dstM = cpu->rA;
        break;
    case I_CALL:
    case I_RET:
    case I_PUSHQ:
        dstE = RSP;
        break;
    case I_POPQ:
        dstE = RSP;
        dstM = cpu->rA;
        break;
    default:
        break;
    }
    if (dstE != RNONE) cpu->reg[dstE] = cpu->valE;
    if (dstM != RNONE) cpu->reg[dstM] = cpu->valM;
}

void update_pc(CPU *cpu)
{
    switch (cpu->icode) {
    case I_JMP:
        cpu->pc = cpu->cnd ? cpu->valC : cpu->valP;
        break;
    case I_CALL:
        cpu->pc = cpu->valC;
        break;
    case I_RET:
        cpu->pc = cpu->valM;
        break;
    default:
        cpu->pc = cpu->valP;
        break;
    }
}
