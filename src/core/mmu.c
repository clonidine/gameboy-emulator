#include "gb.h"

#include <string.h>

static uint8_t dma_read_source(Gb *gb, uint16_t addr) {
    /* On DMG, source >= 0xE000 mirrors WRAM (0xC000..0xDDFF) */
    if (addr >= 0xE000u) {
        addr = (uint16_t)(addr - 0x2000u);
    }
    if (addr < 0x8000u) {
        return gb_mbc_read_rom(&gb->cart, addr);
    }
    if (addr < 0xA000u) {
        return gb->mmu.vram[addr - 0x8000u];
    }
    if (addr < 0xC000u) {
        return gb_mbc_read_ram(&gb->cart, addr);
    }
    if (addr < 0xE000u) {
        return gb->mmu.wram[addr - 0xC000u];
    }
    return 0xFFu;
}

void gb_mmu_init(GbMmu *m, bool skip_boot_rom) {
    bool keep_boot = m->has_boot_rom;
    uint8_t saved_boot[0x0100];
    if (keep_boot) {
        memcpy(saved_boot, m->boot_rom, sizeof(saved_boot));
    }

    memset(m, 0, sizeof(*m));

    if (keep_boot) {
        memcpy(m->boot_rom, saved_boot, sizeof(saved_boot));
        m->has_boot_rom = true;
    }
    m->boot_rom_enabled = !skip_boot_rom && m->has_boot_rom;
    m->if_reg = skip_boot_rom ? 0x01u : 0x00u;
    m->ie_reg = 0x00u;
}

void gb_mmu_tick_dma_mcycle(Gb *gb) {
    GbDma *d = &gb->mmu.dma;

    if (d->restart_pending) {
        if (d->restart_delay > 0u) {
            d->restart_delay--;
            /* Existing active DMA keeps running during restart delay */
        } else {
            d->restart_pending = false;
            d->active = true;
            d->pending = false;
            d->src_high = d->restart_src_high;
            d->index = 0u;
            d->bus_locked = true;
        }
    } else if (d->pending) {
        if (d->delay > 0u) {
            d->delay--;
            return;
        }
        d->pending = false;
        d->active = true;
        d->index = 0u;
        d->bus_locked = true;
    }

    if (d->active) {
        if (d->index >= 160u) {
            d->active = false;
            d->bus_locked = false;
            d->index = 0u;
            return;
        }
        uint16_t src = (uint16_t)(((uint16_t)d->src_high << 8) | d->index);
        gb->mmu.oam[d->index] = dma_read_source(gb, src);
        d->index++;
    }
}

uint8_t gb_mem_read_raw(Gb *gb, uint16_t addr) {
    GbMmu *m = &gb->mmu;

    /* Boot ROM overlay at 0x0000..0x00FF */
    if (addr < 0x0100u && m->boot_rom_enabled) {
        return m->boot_rom[addr];
    }

    if (addr < 0x8000u) {
        return gb_mbc_read_rom(&gb->cart, addr);
    }
    if (addr < 0xA000u) {
        if (!gb_ppu_vram_accessible(&gb->ppu)) {
            return 0xFFu;
        }
        return m->vram[addr - 0x8000u];
    }
    if (addr < 0xC000u) {
        return gb_mbc_read_ram(&gb->cart, addr);
    }
    if (addr < 0xE000u) {
        return m->wram[addr - 0xC000u];
    }
    if (addr < 0xFE00u) {
        return m->wram[addr - 0xE000u];
    }
    if (addr < 0xFEA0u) {
        if (m->dma.bus_locked || !gb_ppu_oam_accessible(&gb->ppu)) {
            return 0xFFu;
        }
        return m->oam[addr - 0xFE00u];
    }
    if (addr < 0xFF00u) {
        /* Prohibited range on DMG */
        if (m->dma.bus_locked || !gb_ppu_oam_accessible(&gb->ppu)) {
            return 0xFFu;
        }
        return 0x00u;
    }
    if (addr < 0xFF80u) {
        switch (addr) {
        case 0xFF00u: return gb_joypad_read(&gb->joypad);
        case 0xFF01u:
        case 0xFF02u: return gb_serial_read(&gb->serial, addr);
        case 0xFF04u:
        case 0xFF05u:
        case 0xFF06u:
        case 0xFF07u: return gb_timer_read(&gb->timer, addr);
        case 0xFF0Fu: return (uint8_t)(0xE0u | (m->if_reg & 0x1Fu));
        case 0xFF46u: return m->dma.src_high;
        case 0xFF50u: return m->boot_rom_enabled ? 0xFEu : 0xFFu;
        default:
            if (addr >= 0xFF10u && addr <= 0xFF3Fu) {
                return gb_apu_read(&gb->apu, addr);
            }
            if (addr >= 0xFF40u && addr <= 0xFF4Bu) {
                return gb_ppu_read(&gb->ppu, addr);
            }
            return 0xFFu;
        }
    }
    if (addr < 0xFFFFu) {
        return m->hram[addr - 0xFF80u];
    }
    return m->ie_reg;
}

void gb_mem_write_raw(Gb *gb, uint16_t addr, uint8_t value) {
    GbMmu *m = &gb->mmu;

    if (addr < 0x8000u) {
        gb_mbc_write_rom(&gb->cart, addr, value);
        return;
    }
    if (addr < 0xA000u) {
        if (!gb_ppu_vram_accessible(&gb->ppu)) {
            return;
        }
        m->vram[addr - 0x8000u] = value;
        return;
    }
    if (addr < 0xC000u) {
        gb_mbc_write_ram(&gb->cart, addr, value);
        return;
    }
    if (addr < 0xE000u) {
        m->wram[addr - 0xC000u] = value;
        return;
    }
    if (addr < 0xFE00u) {
        m->wram[addr - 0xE000u] = value;
        return;
    }
    if (addr < 0xFEA0u) {
        if (m->dma.bus_locked || !gb_ppu_oam_accessible(&gb->ppu)) {
            return;
        }
        m->oam[addr - 0xFE00u] = value;
        return;
    }
    if (addr < 0xFF00u) {
        /* Prohibited range ignores writes on DMG */
        return;
    }
    if (addr < 0xFF80u) {
        switch (addr) {
        case 0xFF00u: gb_joypad_write(gb, value); break;
        case 0xFF01u:
        case 0xFF02u: gb_serial_write(&gb->serial, addr, value); break;
        case 0xFF04u:
        case 0xFF05u:
        case 0xFF06u:
        case 0xFF07u: gb_timer_write(gb, addr, value); break;
        case 0xFF0Fu: m->if_reg = value & 0x1Fu; break;
        case 0xFF46u:
            if (m->dma.active) {
                m->dma.restart_pending = true;
                m->dma.restart_delay = 1u;
                m->dma.restart_src_high = value;
            } else {
                m->dma.pending = true;
                m->dma.delay = 1u;
                m->dma.src_high = value;
            }
            break;
        case 0xFF50u:
            if (value != 0u) {
                m->boot_rom_enabled = false;
            }
            break;
        default:
            if (addr >= 0xFF10u && addr <= 0xFF3Fu) {
                gb_apu_write(gb, addr, value);
            } else if (addr >= 0xFF40u && addr <= 0xFF4Bu) {
                gb_ppu_write(gb, addr, value);
            }
            break;
        }
        return;
    }
    if (addr < 0xFFFFu) {
        m->hram[addr - 0xFF80u] = value;
        return;
    }
    m->ie_reg = value;
}

uint8_t gb_bus_read(Gb *gb, uint16_t addr) {
    gb_tick_mcycle(gb);
    return gb_mem_read_raw(gb, addr);
}

void gb_bus_write(Gb *gb, uint16_t addr, uint8_t value) {
    gb_tick_mcycle(gb);
    gb_mem_write_raw(gb, addr, value);
}

void gb_oam_bug_trigger(Gb *gb, uint16_t addr, bool is_write) {
    /* DMG OAM corruption bug occurs when 16-bit inc/dec targets 0xFE00..0xFEFF in Mode 2 */
    if (addr < 0xFE00u || addr >= 0xFF00u) {
        return;
    }
    if ((gb->ppu.lcdc & 0x80u) == 0u || gb->ppu.mode != GB_PPU_MODE_OAM) {
        return;
    }
    uint8_t row = (uint8_t)(gb->ppu.dot / 4u); /* 20 rows across 80 dots */
    if (row == 0u || row >= 20u) {
        return;
    }
    uint8_t *oam = gb->mmu.oam;
    uint16_t cur = (uint16_t)(row * 8u);
    uint16_t prev = (uint16_t)((row - 1u) * 8u);
    uint16_t a = (uint16_t)oam[cur] | ((uint16_t)oam[cur + 1u] << 8);
    uint16_t b = (uint16_t)oam[prev] | ((uint16_t)oam[prev + 1u] << 8);
    uint16_t c = (uint16_t)oam[prev + 4u] | ((uint16_t)oam[prev + 5u] << 8);
    uint16_t res = is_write ? (uint16_t)(((a ^ c) & (b ^ c)) ^ c)
                            : (uint16_t)(b | (a & c));
    oam[cur] = (uint8_t)(res & 0xFFu);
    oam[cur + 1u] = (uint8_t)(res >> 8);
    for (uint16_t i = 2u; i < 8u; ++i) {
        oam[cur + i] = oam[prev + i];
    }
}
