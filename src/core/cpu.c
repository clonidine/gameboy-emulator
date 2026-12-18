#include "gb.h"

static uint16_t get_bc(const GbCpu *c) { return (uint16_t)(((uint16_t)c->b << 8) | c->c); }
static uint16_t get_de(const GbCpu *c) { return (uint16_t)(((uint16_t)c->d << 8) | c->e); }
static uint16_t get_hl(const GbCpu *c) { return (uint16_t)(((uint16_t)c->h << 8) | c->l); }
static uint16_t get_af(const GbCpu *c) { return (uint16_t)(((uint16_t)c->a << 8) | c->f); }

static void set_bc(GbCpu *c, uint16_t v) { c->b = (uint8_t)(v >> 8); c->c = (uint8_t)v; }
static void set_de(GbCpu *c, uint16_t v) { c->d = (uint8_t)(v >> 8); c->e = (uint8_t)v; }
static void set_hl(GbCpu *c, uint16_t v) { c->h = (uint8_t)(v >> 8); c->l = (uint8_t)v; }
static void set_af(GbCpu *c, uint16_t v) { c->a = (uint8_t)(v >> 8); c->f = (uint8_t)(v & 0xF0u); }

static uint8_t fetch_u8(Gb *gb) {
    uint8_t val = gb_bus_read(gb, gb->cpu.pc);
    if (gb->cpu.halt_bug) {
        gb->cpu.halt_bug = false;
    } else {
        gb->cpu.pc = (uint16_t)(gb->cpu.pc + 1u);
    }
    return val;
}

static uint16_t fetch_u16(Gb *gb) {
    uint8_t lo = fetch_u8(gb);
    uint8_t hi = fetch_u8(gb);
    return (uint16_t)((uint16_t)lo | ((uint16_t)hi << 8));
}

static void push_u16(Gb *gb, uint16_t val) {
    gb->cpu.sp = (uint16_t)(gb->cpu.sp - 1u);
    gb_bus_write(gb, gb->cpu.sp, (uint8_t)(val >> 8));
    gb->cpu.sp = (uint16_t)(gb->cpu.sp - 1u);
    gb_bus_write(gb, gb->cpu.sp, (uint8_t)(val & 0xFFu));
}

static uint16_t pop_u16(Gb *gb) {
    uint8_t lo = gb_bus_read(gb, gb->cpu.sp);
    gb->cpu.sp = (uint16_t)(gb->cpu.sp + 1u);
    uint8_t hi = gb_bus_read(gb, gb->cpu.sp);
    gb->cpu.sp = (uint16_t)(gb->cpu.sp + 1u);
    return (uint16_t)((uint16_t)lo | ((uint16_t)hi << 8));
}

static uint8_t read_r8(Gb *gb, uint8_t idx) {
    GbCpu *c = &gb->cpu;
    switch (idx & 7u) {
    case 0: return c->b;
    case 1: return c->c;
    case 2: return c->d;
    case 3: return c->e;
    case 4: return c->h;
    case 5: return c->l;
    case 6: return gb_bus_read(gb, get_hl(c));
    case 7: return c->a;
    default: return 0xFFu;
    }
}

static void write_r8(Gb *gb, uint8_t idx, uint8_t val) {
    GbCpu *c = &gb->cpu;
    switch (idx & 7u) {
    case 0: c->b = val; break;
    case 1: c->c = val; break;
    case 2: c->d = val; break;
    case 3: c->e = val; break;
    case 4: c->h = val; break;
    case 5: c->l = val; break;
    case 6: gb_bus_write(gb, get_hl(c), val); break;
    case 7: c->a = val; break;
    default: break;
    }
}

static uint16_t read_r16_sp(const GbCpu *c, uint8_t idx) {
    switch (idx & 3u) {
    case 0: return get_bc(c);
    case 1: return get_de(c);
    case 2: return get_hl(c);
    case 3: return c->sp;
    default: return 0u;
    }
}

static void write_r16_sp(GbCpu *c, uint8_t idx, uint16_t val) {
    switch (idx & 3u) {
    case 0: set_bc(c, val); break;
    case 1: set_de(c, val); break;
    case 2: set_hl(c, val); break;
    case 3: c->sp = val; break;
    default: break;
    }
}

static uint16_t read_r16_af(const GbCpu *c, uint8_t idx) {
    switch (idx & 3u) {
    case 0: return get_bc(c);
    case 1: return get_de(c);
    case 2: return get_hl(c);
    case 3: return get_af(c);
    default: return 0u;
    }
}

static void write_r16_af(GbCpu *c, uint8_t idx, uint16_t val) {
    switch (idx & 3u) {
    case 0: set_bc(c, val); break;
    case 1: set_de(c, val); break;
    case 2: set_hl(c, val); break;
    case 3: set_af(c, val); break;
    default: break;
    }
}

static bool check_cond(const GbCpu *c, uint8_t cond) {
    switch (cond & 3u) {
    case 0: return (c->f & GB_FLAG_Z) == 0u;
    case 1: return (c->f & GB_FLAG_Z) != 0u;
    case 2: return (c->f & GB_FLAG_C) == 0u;
    case 3: return (c->f & GB_FLAG_C) != 0u;
    default: return false;
    }
}

static void alu_op(GbCpu *c, uint8_t op, uint8_t val) {
    uint8_t a = c->a;
    uint8_t carry = (c->f & GB_FLAG_C) ? 1u : 0u;
    switch (op & 7u) {
    case 0: { /* ADD */
        uint16_t res = (uint16_t)a + val;
        c->f = (uint8_t)((((uint8_t)res == 0u) ? GB_FLAG_Z : 0u) |
                         ((((a & 0x0Fu) + (val & 0x0Fu)) > 0x0Fu) ? GB_FLAG_H : 0u) |
                         ((res > 0xFFu) ? GB_FLAG_C : 0u));
        c->a = (uint8_t)res;
        break;
    }
    case 1: { /* ADC */
        uint16_t res = (uint16_t)a + val + carry;
        c->f = (uint8_t)((((uint8_t)res == 0u) ? GB_FLAG_Z : 0u) |
                         ((((a & 0x0Fu) + (val & 0x0Fu) + carry) > 0x0Fu) ? GB_FLAG_H : 0u) |
                         ((res > 0xFFu) ? GB_FLAG_C : 0u));
        c->a = (uint8_t)res;
        break;
    }
    case 2: { /* SUB */
        uint16_t res = (uint16_t)a - val;
        c->f = (uint8_t)((((uint8_t)res == 0u) ? GB_FLAG_Z : 0u) | GB_FLAG_N |
                         (((a & 0x0Fu) < (val & 0x0Fu)) ? GB_FLAG_H : 0u) |
                         ((a < val) ? GB_FLAG_C : 0u));
        c->a = (uint8_t)res;
        break;
    }
    case 3: { /* SBC */
        uint16_t sub = (uint16_t)val + carry;
        uint16_t res = (uint16_t)a - sub;
        c->f = (uint8_t)((((uint8_t)res == 0u) ? GB_FLAG_Z : 0u) | GB_FLAG_N |
                         (((int)(a & 0x0Fu) < (int)(val & 0x0Fu) + (int)carry) ? GB_FLAG_H : 0u) |
                         ((a < sub) ? GB_FLAG_C : 0u));
        c->a = (uint8_t)res;
        break;
    }
    case 4: /* AND */
        c->a = (uint8_t)(a & val);
        c->f = (uint8_t)((c->a == 0u ? GB_FLAG_Z : 0u) | GB_FLAG_H);
        break;
    case 5: /* XOR */
        c->a = (uint8_t)(a ^ val);
        c->f = (c->a == 0u) ? GB_FLAG_Z : 0u;
        break;
    case 6: /* OR */
        c->a = (uint8_t)(a | val);
        c->f = (c->a == 0u) ? GB_FLAG_Z : 0u;
        break;
    case 7: { /* CP */
        uint8_t res = (uint8_t)(a - val);
        c->f = (uint8_t)(((res == 0u) ? GB_FLAG_Z : 0u) | GB_FLAG_N |
                         (((a & 0x0Fu) < (val & 0x0Fu)) ? GB_FLAG_H : 0u) |
                         ((a < val) ? GB_FLAG_C : 0u));
        break;
    }
    default: break;
    }
}

static uint8_t inc_u8(GbCpu *c, uint8_t v) {
    uint8_t res = (uint8_t)(v + 1u);
    c->f = (uint8_t)((c->f & GB_FLAG_C) |
                     ((res == 0u) ? GB_FLAG_Z : 0u) |
                     (((v & 0x0Fu) == 0x0Fu) ? GB_FLAG_H : 0u));
    return res;
}

static uint8_t dec_u8(GbCpu *c, uint8_t v) {
    uint8_t res = (uint8_t)(v - 1u);
    c->f = (uint8_t)((c->f & GB_FLAG_C) | GB_FLAG_N |
                     ((res == 0u) ? GB_FLAG_Z : 0u) |
                     (((v & 0x0Fu) == 0x00u) ? GB_FLAG_H : 0u));
    return res;
}

static void add_hl(GbCpu *c, uint16_t val) {
    uint16_t hl = get_hl(c);
    uint32_t res = (uint32_t)hl + val;
    c->f = (uint8_t)((c->f & GB_FLAG_Z) |
                     ((((hl & 0x0FFFu) + (val & 0x0FFFu)) > 0x0FFFu) ? GB_FLAG_H : 0u) |
                     ((res > 0xFFFFu) ? GB_FLAG_C : 0u));
    set_hl(c, (uint16_t)res);
}

static void exec_cb(Gb *gb) {
    GbCpu *c = &gb->cpu;
    uint8_t op = fetch_u8(gb);
    uint8_t reg = op & 7u;
    uint8_t group = op >> 6;
    uint8_t sub = (op >> 3) & 7u;
    uint8_t val = read_r8(gb, reg);

    if (group == 0u) {
        uint8_t res = val;
        uint8_t carry_out = 0u;
        uint8_t old_c = (c->f & GB_FLAG_C) ? 1u : 0u;
        switch (sub) {
        case 0: /* RLC */
            carry_out = (val >> 7) & 1u;
            res = (uint8_t)((val << 1) | carry_out);
            break;
        case 1: /* RRC */
            carry_out = val & 1u;
            res = (uint8_t)((val >> 1) | (carry_out << 7));
            break;
        case 2: /* RL */
            carry_out = (val >> 7) & 1u;
            res = (uint8_t)((val << 1) | old_c);
            break;
        case 3: /* RR */
            carry_out = val & 1u;
            res = (uint8_t)((val >> 1) | (old_c << 7));
            break;
        case 4: /* SLA */
            carry_out = (val >> 7) & 1u;
            res = (uint8_t)(val << 1);
            break;
        case 5: /* SRA */
            carry_out = val & 1u;
            res = (uint8_t)((val >> 1) | (val & 0x80u));
            break;
        case 6: /* SWAP */
            carry_out = 0u;
            res = (uint8_t)((val << 4) | (val >> 4));
            break;
        case 7: /* SRL */
            carry_out = val & 1u;
            res = (uint8_t)(val >> 1);
            break;
        default: break;
        }
        c->f = (uint8_t)((res == 0u ? GB_FLAG_Z : 0u) | (carry_out ? GB_FLAG_C : 0u));
        write_r8(gb, reg, res);
    } else if (group == 1u) {
        /* BIT */
        bool zero = ((val >> sub) & 1u) == 0u;
        c->f = (uint8_t)((c->f & GB_FLAG_C) | GB_FLAG_H | (zero ? GB_FLAG_Z : 0u));
    } else if (group == 2u) {
        /* RES */
        write_r8(gb, reg, (uint8_t)(val & ~(1u << sub)));
    } else {
        /* SET */
        write_r8(gb, reg, (uint8_t)(val | (1u << sub)));
    }
}

static void dispatch_interrupt(Gb *gb) {
    GbCpu *c = &gb->cpu;
    c->ime = false;
    c->ime_delay = 0u;
    c->halted = false;

    /* 2 internal wait M-cycles */
    gb_tick_mcycle(gb);
    gb_tick_mcycle(gb);

    /* Push PC high byte first; write to 0xFFFF (IE) here can alter/cancel dispatch! */
    c->sp = (uint16_t)(c->sp - 1u);
    gb_bus_write(gb, c->sp, (uint8_t)(c->pc >> 8));

    uint8_t pending = (uint8_t)(gb->mmu.ie_reg & gb->mmu.if_reg & 0x1Fu);

    c->sp = (uint16_t)(c->sp - 1u);
    gb_bus_write(gb, c->sp, (uint8_t)(c->pc & 0xFFu));

    if (pending == 0u) {
        c->pc = 0x0000u;
        gb_tick_mcycle(gb);
        return;
    }

    uint16_t vector = 0x0000u;
    for (uint8_t bit = 0u; bit < 5u; ++bit) {
        if (pending & (1u << bit)) {
            gb->mmu.if_reg &= (uint8_t)(~(1u << bit) & 0xFFu);
            vector = (uint16_t)(0x0040u + (uint16_t)bit * 8u);
            break;
        }
    }
    c->pc = vector;
    /* 5th M-cycle: final internal cycle of interrupt dispatch (total 20 T-cycles) */
    gb_tick_mcycle(gb);
}

void gb_cpu_init(GbCpu *cpu, bool skip_boot_rom) {
    GbBreakpointCallback saved_bp = cpu->bp_cb;
    void *saved_ud = cpu->bp_userdata;
    bool saved_ldbb = cpu->bp_on_ld_b_b;

    if (skip_boot_rom) {
        cpu->a = 0x01u; cpu->f = 0xB0u;
        cpu->b = 0x00u; cpu->c = 0x13u;
        cpu->d = 0x00u; cpu->e = 0xD8u;
        cpu->h = 0x01u; cpu->l = 0x4Du;
        cpu->sp = 0xFFFEu;
        cpu->pc = 0x0100u;
    } else {
        cpu->a = 0x00u; cpu->f = 0x00u;
        cpu->b = 0x00u; cpu->c = 0x00u;
        cpu->d = 0x00u; cpu->e = 0x00u;
        cpu->h = 0x00u; cpu->l = 0x00u;
        cpu->sp = 0x0000u;
        cpu->pc = 0x0000u;
    }
    cpu->ime = false;
    cpu->ime_delay = 0u;
    cpu->halted = false;
    cpu->halt_bug = false;
    cpu->stopped = false;
    cpu->locked = false;
    cpu->last_opcode = 0x00u;
    cpu->bp_cb = saved_bp;
    cpu->bp_userdata = saved_ud;
    cpu->bp_on_ld_b_b = saved_ldbb;
}

uint32_t gb_cpu_step(Gb *gb) {
    GbCpu *c = &gb->cpu;
    gb->step_tcycles = 0u;

    if (c->locked) {
        gb_tick_mcycle(gb);
        return gb->step_tcycles;
    }

    if (c->stopped) {
        gb_tick_mcycle(gb);
        return gb->step_tcycles;
    }

    uint8_t pending = (uint8_t)(gb->mmu.ie_reg & gb->mmu.if_reg & 0x1Fu);

    if (c->halted) {
        if (pending != 0u) {
            c->halted = false;
            if (c->ime) {
                dispatch_interrupt(gb);
                return gb->step_tcycles;
            }
        } else {
            gb_tick_mcycle(gb);
            return gb->step_tcycles;
        }
    } else if (c->ime && pending != 0u) {
        dispatch_interrupt(gb);
        return gb->step_tcycles;
    }

    /* Apply delayed EI right after interrupt check so IME enables after next instruction */
    if (c->ime_delay > 0u) {
        c->ime_delay--;
        if (c->ime_delay == 0u) {
            c->ime = true;
        }
    }

    uint8_t op = fetch_u8(gb);
    c->last_opcode = op;

    if (op == 0x40u && c->bp_on_ld_b_b && c->bp_cb) {
        c->bp_cb(c->bp_userdata, gb, op);
    }

    /* Uniform LD r, r' (0x40..0x7F except 0x76 HALT) */
    if (op >= 0x40u && op <= 0x7Fu && op != 0x76u) {
        uint8_t dst = (op >> 3) & 7u;
        uint8_t src = op & 7u;
        uint8_t v = read_r8(gb, src);
        write_r8(gb, dst, v);
        return gb->step_tcycles;
    }

    /* Uniform ALU A, r (0x80..0xBF) */
    if (op >= 0x80u && op <= 0xBFu) {
        uint8_t alu = (op >> 3) & 7u;
        uint8_t src = op & 7u;
        uint8_t v = read_r8(gb, src);
        alu_op(c, alu, v);
        return gb->step_tcycles;
    }

    switch (op) {
    case 0x00: break; /* NOP */

    case 0x01: case 0x11: case 0x21: case 0x31: { /* LD rr, nn */
        uint16_t nn = fetch_u16(gb);
        write_r16_sp(c, op >> 4, nn);
        break;
    }

    case 0x02: gb_bus_write(gb, get_bc(c), c->a); break;
    case 0x12: gb_bus_write(gb, get_de(c), c->a); break;
    case 0x22: {
        uint16_t hl = get_hl(c);
        gb_bus_write(gb, hl, c->a);
        set_hl(c, (uint16_t)(hl + 1u));
        break;
    }
    case 0x32: {
        uint16_t hl = get_hl(c);
        gb_bus_write(gb, hl, c->a);
        set_hl(c, (uint16_t)(hl - 1u));
        break;
    }

    case 0x0A: c->a = gb_bus_read(gb, get_bc(c)); break;
    case 0x1A: c->a = gb_bus_read(gb, get_de(c)); break;
    case 0x2A: {
        uint16_t hl = get_hl(c);
        c->a = gb_bus_read(gb, hl);
        set_hl(c, (uint16_t)(hl + 1u));
        break;
    }
    case 0x3A: {
        uint16_t hl = get_hl(c);
        c->a = gb_bus_read(gb, hl);
        set_hl(c, (uint16_t)(hl - 1u));
        break;
    }

    case 0x03: case 0x13: case 0x23: case 0x33: { /* INC rr */
        uint16_t v = read_r16_sp(c, op >> 4);
        gb_oam_bug_trigger(gb, v, true);
        write_r16_sp(c, op >> 4, (uint16_t)(v + 1u));
        gb_tick_mcycle(gb);
        break;
    }
    case 0x0B: case 0x1B: case 0x2B: case 0x3B: { /* DEC rr */
        uint16_t v = read_r16_sp(c, op >> 4);
        gb_oam_bug_trigger(gb, v, true);
        write_r16_sp(c, op >> 4, (uint16_t)(v - 1u));
        gb_tick_mcycle(gb);
        break;
    }

    case 0x04: case 0x0C: case 0x14: case 0x1C:
    case 0x24: case 0x2C: case 0x34: case 0x3C: { /* INC r */
        uint8_t r = (op >> 3) & 7u;
        write_r8(gb, r, inc_u8(c, read_r8(gb, r)));
        break;
    }
    case 0x05: case 0x0D: case 0x15: case 0x1D:
    case 0x25: case 0x2D: case 0x35: case 0x3D: { /* DEC r */
        uint8_t r = (op >> 3) & 7u;
        write_r8(gb, r, dec_u8(c, read_r8(gb, r)));
        break;
    }

    case 0x06: case 0x0E: case 0x16: case 0x1E:
    case 0x26: case 0x2E: case 0x36: case 0x3E: { /* LD r, n */
        uint8_t r = (op >> 3) & 7u;
        write_r8(gb, r, fetch_u8(gb));
        break;
    }

    case 0x07: { /* RLCA */
        uint8_t carry = (c->a >> 7) & 1u;
        c->a = (uint8_t)((c->a << 1) | carry);
        c->f = carry ? GB_FLAG_C : 0u;
        break;
    }
    case 0x0F: { /* RRCA */
        uint8_t carry = c->a & 1u;
        c->a = (uint8_t)((c->a >> 1) | (carry << 7));
        c->f = carry ? GB_FLAG_C : 0u;
        break;
    }
    case 0x17: { /* RLA */
        uint8_t old_c = (c->f & GB_FLAG_C) ? 1u : 0u;
        uint8_t carry = (c->a >> 7) & 1u;
        c->a = (uint8_t)((c->a << 1) | old_c);
        c->f = carry ? GB_FLAG_C : 0u;
        break;
    }
    case 0x1F: { /* RRA */
        uint8_t old_c = (c->f & GB_FLAG_C) ? 1u : 0u;
        uint8_t carry = c->a & 1u;
        c->a = (uint8_t)((c->a >> 1) | (old_c << 7));
        c->f = carry ? GB_FLAG_C : 0u;
        break;
    }

    case 0x08: { /* LD (nn), SP */
        uint16_t addr = fetch_u16(gb);
        gb_bus_write(gb, addr, (uint8_t)(c->sp & 0xFFu));
        gb_bus_write(gb, (uint16_t)(addr + 1u), (uint8_t)(c->sp >> 8));
        break;
    }

    case 0x09: case 0x19: case 0x29: case 0x39: { /* ADD HL, rr */
        add_hl(c, read_r16_sp(c, op >> 4));
        gb_tick_mcycle(gb);
        break;
    }

    case 0x10: { /* STOP */
        (void)fetch_u8(gb);
        /* Reset DIV on STOP as per DMG hardware */
        gb_timer_write(gb, 0xFF04u, 0u);
        if ((gb->mmu.ie_reg & gb->mmu.if_reg & 0x1Fu) == 0u) {
            c->stopped = true;
        }
        break;
    }

    case 0x18: { /* JR e */
        int8_t e = (int8_t)fetch_u8(gb);
        gb_tick_mcycle(gb);
        c->pc = (uint16_t)((int32_t)c->pc + (int32_t)e);
        break;
    }
    case 0x20: case 0x28: case 0x30: case 0x38: { /* JR cc, e */
        int8_t e = (int8_t)fetch_u8(gb);
        if (check_cond(c, (op >> 3) & 3u)) {
            gb_tick_mcycle(gb);
            c->pc = (uint16_t)((int32_t)c->pc + (int32_t)e);
        }
        break;
    }

    case 0x27: { /* DAA */
        uint8_t a = c->a;
        uint8_t adjust = 0u;
        bool set_c = (c->f & GB_FLAG_C) != 0u;
        if ((c->f & GB_FLAG_N) == 0u) {
            if ((c->f & GB_FLAG_H) != 0u || (a & 0x0Fu) > 0x09u) {
                adjust |= 0x06u;
            }
            if (set_c || a > 0x99u) {
                adjust |= 0x60u;
                set_c = true;
            }
            a = (uint8_t)(a + adjust);
        } else {
            if ((c->f & GB_FLAG_H) != 0u) {
                adjust |= 0x06u;
            }
            if (set_c) {
                adjust |= 0x60u;
            }
            a = (uint8_t)(a - adjust);
        }
        c->a = a;
        c->f = (uint8_t)((a == 0u ? GB_FLAG_Z : 0u) |
                         (c->f & GB_FLAG_N) |
                         (set_c ? GB_FLAG_C : 0u));
        break;
    }

    case 0x2F: /* CPL */
        c->a = (uint8_t)~c->a;
        c->f = (uint8_t)((c->f & (GB_FLAG_Z | GB_FLAG_C)) | GB_FLAG_N | GB_FLAG_H);
        break;
    case 0x37: /* SCF */
        c->f = (uint8_t)((c->f & GB_FLAG_Z) | GB_FLAG_C);
        break;
    case 0x3F: /* CCF */
        c->f = (uint8_t)((c->f & GB_FLAG_Z) | ((c->f & GB_FLAG_C) ? 0u : GB_FLAG_C));
        break;

    case 0x76: { /* HALT */
        uint8_t irq = (uint8_t)(gb->mmu.ie_reg & gb->mmu.if_reg & 0x1Fu);
        if (c->ime || irq == 0u) {
            c->halted = true;
        } else {
            /* DMG HALT bug: next opcode fetch fails to increment PC */
            c->halt_bug = true;
        }
        break;
    }

    case 0xC0: case 0xC8: case 0xD0: case 0xD8: { /* RET cc */
        gb_tick_mcycle(gb);
        if (check_cond(c, (op >> 3) & 3u)) {
            c->pc = pop_u16(gb);
            gb_tick_mcycle(gb);
        }
        break;
    }
    case 0xC9: /* RET */
        c->pc = pop_u16(gb);
        gb_tick_mcycle(gb);
        break;
    case 0xD9: /* RETI */
        c->pc = pop_u16(gb);
        gb_tick_mcycle(gb);
        c->ime = true;
        c->ime_delay = 0u;
        break;

    case 0xC1: case 0xD1: case 0xE1: case 0xF1: { /* POP rr */
        write_r16_af(c, (op >> 4) & 3u, pop_u16(gb));
        break;
    }
    case 0xC5: case 0xD5: case 0xE5: case 0xF5: { /* PUSH rr */
        gb_tick_mcycle(gb);
        push_u16(gb, read_r16_af(c, (op >> 4) & 3u));
        break;
    }

    case 0xC2: case 0xCA: case 0xD2: case 0xDA: { /* JP cc, nn */
        uint16_t nn = fetch_u16(gb);
        if (check_cond(c, (op >> 3) & 3u)) {
            gb_tick_mcycle(gb);
            c->pc = nn;
        }
        break;
    }
    case 0xC3: { /* JP nn */
        uint16_t nn = fetch_u16(gb);
        gb_tick_mcycle(gb);
        c->pc = nn;
        break;
    }
    case 0xE9: /* JP HL */
        c->pc = get_hl(c);
        break;

    case 0xC4: case 0xCC: case 0xD4: case 0xDC: { /* CALL cc, nn */
        uint16_t nn = fetch_u16(gb);
        if (check_cond(c, (op >> 3) & 3u)) {
            gb_tick_mcycle(gb);
            push_u16(gb, c->pc);
            c->pc = nn;
        }
        break;
    }
    case 0xCD: { /* CALL nn */
        uint16_t nn = fetch_u16(gb);
        gb_tick_mcycle(gb);
        push_u16(gb, c->pc);
        c->pc = nn;
        break;
    }

    case 0xC6: case 0xCE: case 0xD6: case 0xDE:
    case 0xE6: case 0xEE: case 0xF6: case 0xFE: { /* ALU A, n */
        alu_op(c, (op >> 3) & 7u, fetch_u8(gb));
        break;
    }

    case 0xC7: case 0xCF: case 0xD7: case 0xDF:
    case 0xE7: case 0xEF: case 0xF7: case 0xFF: { /* RST vec */
        gb_tick_mcycle(gb);
        push_u16(gb, c->pc);
        c->pc = (uint16_t)(op & 0x38u);
        break;
    }

    case 0xCB:
        exec_cb(gb);
        break;

    case 0xE0: { /* LDH (n), A */
        uint8_t n = fetch_u8(gb);
        gb_bus_write(gb, (uint16_t)(0xFF00u | n), c->a);
        break;
    }
    case 0xF0: { /* LDH A, (n) */
        uint8_t n = fetch_u8(gb);
        c->a = gb_bus_read(gb, (uint16_t)(0xFF00u | n));
        break;
    }
    case 0xE2: /* LDH (C), A */
        gb_bus_write(gb, (uint16_t)(0xFF00u | c->c), c->a);
        break;
    case 0xF2: /* LDH A, (C) */
        c->a = gb_bus_read(gb, (uint16_t)(0xFF00u | c->c));
        break;

    case 0xEA: { /* LD (nn), A */
        uint16_t addr = fetch_u16(gb);
        gb_bus_write(gb, addr, c->a);
        break;
    }
    case 0xFA: { /* LD A, (nn) */
        uint16_t addr = fetch_u16(gb);
        c->a = gb_bus_read(gb, addr);
        break;
    }

    case 0xE8: { /* ADD SP, e */
        uint8_t raw = fetch_u8(gb);
        int8_t e = (int8_t)raw;
        uint16_t sp = c->sp;
        c->f = (uint8_t)(((((sp & 0x0Fu) + (raw & 0x0Fu)) > 0x0Fu) ? GB_FLAG_H : 0u) |
                         ((((sp & 0xFFu) + raw) > 0xFFu) ? GB_FLAG_C : 0u));
        gb_tick_mcycle(gb);
        gb_tick_mcycle(gb);
        c->sp = (uint16_t)((int32_t)sp + (int32_t)e);
        break;
    }
    case 0xF8: { /* LD HL, SP+e */
        uint8_t raw = fetch_u8(gb);
        int8_t e = (int8_t)raw;
        uint16_t sp = c->sp;
        c->f = (uint8_t)(((((sp & 0x0Fu) + (raw & 0x0Fu)) > 0x0Fu) ? GB_FLAG_H : 0u) |
                         ((((sp & 0xFFu) + raw) > 0xFFu) ? GB_FLAG_C : 0u));
        gb_tick_mcycle(gb);
        set_hl(c, (uint16_t)((int32_t)sp + (int32_t)e));
        break;
    }
    case 0xF9: /* LD SP, HL */
        gb_tick_mcycle(gb);
        c->sp = get_hl(c);
        break;

    case 0xF3: /* DI */
        c->ime = false;
        c->ime_delay = 0u;
        break;
    case 0xFB: /* EI */
        if (!c->ime && c->ime_delay == 0u) {
            c->ime_delay = 1u;
        }
        break;

    /* Illegal/undefined opcodes lock the SM83 CPU */
    case 0xD3: case 0xDB: case 0xDD: case 0xE3: case 0xE4:
    case 0xEB: case 0xEC: case 0xED: case 0xF4: case 0xFC: case 0xFD:
        c->locked = true;
        break;

    default:
        c->locked = true;
        break;
    }

    return gb->step_tcycles;
}
