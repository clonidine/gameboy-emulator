#include "crc32.h"
#include "gb.h"

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#include <psapi.h>
static double now_seconds(void) {
    static LARGE_INTEGER freq = {0};
    LARGE_INTEGER counter;
    if (freq.QuadPart == 0) {
        QueryPerformanceFrequency(&freq);
    }
    QueryPerformanceCounter(&counter);
    return (double)counter.QuadPart / (double)freq.QuadPart;
}
static size_t peak_rss_bytes(void) {
    PROCESS_MEMORY_COUNTERS pmc;
    if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) {
        return (size_t)pmc.PeakWorkingSetSize;
    }
    return 0u;
}
#else
#include <time.h>
static double now_seconds(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}
static size_t peak_rss_bytes(void) { return 0u; }
#endif

typedef struct HeadlessState {
    char *serial_buf;
    size_t serial_len;
    size_t serial_cap;
    bool print_serial;
    bool mooneye_mode;
    bool mooneye_done;
    bool mooneye_pass;
    bool stop_requested;
} HeadlessState;

static void on_serial(void *ud, uint8_t byte) {
    HeadlessState *st = (HeadlessState *)ud;
    if (st->serial_len + 2u > st->serial_cap) {
        size_t next_cap = st->serial_cap ? st->serial_cap * 2u : 1024u;
        char *next = (char *)realloc(st->serial_buf, next_cap);
        if (!next) {
            return;
        }
        st->serial_buf = next;
        st->serial_cap = next_cap;
    }
    st->serial_buf[st->serial_len++] = (char)byte;
    st->serial_buf[st->serial_len] = '\0';
    if (st->print_serial) {
        putchar((int)byte);
        fflush(stdout);
    }
}

static void on_breakpoint(void *ud, Gb *gb, uint8_t opcode) {
    (void)opcode;
    HeadlessState *st = (HeadlessState *)ud;
    if (!st->mooneye_mode) {
        return;
    }
    const GbCpu *c = &gb->cpu;
    if (c->b == 3u && c->c == 5u && c->d == 8u && c->e == 13u && c->h == 21u && c->l == 34u) {
        st->mooneye_done = true;
        st->mooneye_pass = true;
        st->stop_requested = true;
    } else if (c->b == 0x42u && c->c == 0x42u && c->d == 0x42u && c->e == 0x42u &&
               c->h == 0x42u && c->l == 0x42u) {
        st->mooneye_done = true;
        st->mooneye_pass = false;
        st->stop_requested = true;
    }
}

static bool check_blargg_ram(const Gb *gb, uint8_t *out_status, char *out_text, size_t max_text) {
    if (!gb->cart.ram || gb->cart.ram_size < 16u) {
        return false;
    }
    const uint8_t *r = gb->cart.ram;
    if (r[1] != 0xDEu || r[2] != 0xB0u || r[3] != 0x61u) {
        return false;
    }
    if (r[0] == 0x80u) {
        return false; /* Still running */
    }
    *out_status = r[0];
    size_t i = 0u;
    while (i + 1u < max_text && (4u + i) < gb->cart.ram_size && r[4u + i] != 0u) {
        out_text[i] = (char)r[4u + i];
        i++;
    }
    out_text[i] = '\0';
    return true;
}

static int write_bmp(const char *path, const uint32_t *argb, int w, int h) {
    FILE *fp = fopen(path, "wb");
    if (!fp) {
        return -1;
    }
    int row_stride = ((w * 3 + 3) / 4) * 4;
    uint32_t img_size = (uint32_t)(row_stride * h);
    uint32_t file_size = 54u + img_size;

    uint8_t header[54];
    memset(header, 0, sizeof(header));
    header[0] = 'B';
    header[1] = 'M';
    header[2] = (uint8_t)(file_size & 0xFFu);
    header[3] = (uint8_t)((file_size >> 8) & 0xFFu);
    header[4] = (uint8_t)((file_size >> 16) & 0xFFu);
    header[5] = (uint8_t)((file_size >> 24) & 0xFFu);
    header[10] = 54u;
    header[14] = 40u;
    header[18] = (uint8_t)(w & 0xFF);
    header[19] = (uint8_t)((w >> 8) & 0xFF);
    header[22] = (uint8_t)(h & 0xFF);
    header[23] = (uint8_t)((h >> 8) & 0xFF);
    header[26] = 1u;
    header[28] = 24u;
    header[34] = (uint8_t)(img_size & 0xFFu);
    header[35] = (uint8_t)((img_size >> 8) & 0xFFu);
    header[36] = (uint8_t)((img_size >> 16) & 0xFFu);
    header[37] = (uint8_t)((img_size >> 24) & 0xFFu);

    fwrite(header, 1, sizeof(header), fp);

    uint8_t row[GB_SCREEN_W * 3 + 4];
    for (int y = h - 1; y >= 0; --y) {
        memset(row, 0, (size_t)row_stride);
        for (int x = 0; x < w; ++x) {
            uint32_t px = argb[(size_t)y * (size_t)w + (size_t)x];
            row[x * 3 + 0] = (uint8_t)(px & 0xFFu);         /* B */
            row[x * 3 + 1] = (uint8_t)((px >> 8) & 0xFFu);  /* G */
            row[x * 3 + 2] = (uint8_t)((px >> 16) & 0xFFu); /* R */
        }
        fwrite(row, 1, (size_t)row_stride, fp);
    }

    return fclose(fp) == 0 ? 0 : -1;
}

static void print_usage(const char *exe) {
    fprintf(stderr,
            "Usage: %s --rom <file.gb> [options]\n"
            "Options:\n"
            "  --frames <N>         Number of frames to run (default: 600)\n"
            "  --serial             Stream serial output to stdout\n"
            "  --stop-on-serial     Stop when serial contains Passed/Failed\n"
            "  --blargg-ram         Check Blargg 0xA000 cart RAM result protocol\n"
            "  --mooneye            Detect Mooneye LD B,B pass/fail breakpoint\n"
            "  --bench              Print FPS, MHz, wall time, and peak RSS\n"
            "  --screenshot <bmp>   Save final framebuffer as 24-bit BMP\n"
            "  --palette <idx>      DMG palette index (0..%zu)\n"
            "  --crc                Print final framebuffer CRC32\n",
            exe, GB_PALETTE_COUNT - 1u);
}

int main(int argc, char **argv) {
    const char *rom_path = NULL;
    const char *bmp_path = NULL;
    uint64_t frames = 600u;
    bool serial = false;
    bool stop_on_serial = false;
    bool blargg_ram = false;
    bool mooneye = false;
    bool bench = false;
    bool print_crc = false;
    size_t palette = 0u;

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--rom") == 0 && i + 1 < argc) {
            rom_path = argv[++i];
        } else if (strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            frames = (uint64_t)strtoull(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--serial") == 0) {
            serial = true;
        } else if (strcmp(argv[i], "--stop-on-serial") == 0) {
            stop_on_serial = true;
        } else if (strcmp(argv[i], "--blargg-ram") == 0) {
            blargg_ram = true;
        } else if (strcmp(argv[i], "--mooneye") == 0) {
            mooneye = true;
        } else if (strcmp(argv[i], "--bench") == 0) {
            bench = true;
        } else if (strcmp(argv[i], "--screenshot") == 0 && i + 1 < argc) {
            bmp_path = argv[++i];
        } else if (strcmp(argv[i], "--palette") == 0 && i + 1 < argc) {
            palette = (size_t)strtoull(argv[++i], NULL, 10);
        } else if (strcmp(argv[i], "--crc") == 0) {
            print_crc = true;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            print_usage(argv[0]);
            return 0;
        } else {
            fprintf(stderr, "Unknown option: %s\n", argv[i]);
            print_usage(argv[0]);
            return 2;
        }
    }

    if (!rom_path) {
        print_usage(argv[0]);
        return 2;
    }

    Gb *gb = gb_create();
    if (!gb) {
        fprintf(stderr, "Failed to allocate emulator instance\n");
        return 1;
    }

    GbResult res = gb_load_rom_file(gb, rom_path);
    if (res != GB_OK) {
        fprintf(stderr, "Failed to load ROM '%s': %s\n", rom_path, gb_result_string(res));
        gb_destroy(gb);
        return 1;
    }

    if (palette < GB_PALETTE_COUNT) {
        gb_set_palette(gb, palette);
    }

    HeadlessState st;
    memset(&st, 0, sizeof(st));
    st.print_serial = serial;
    st.mooneye_mode = mooneye;

    gb_set_serial_callback(gb, on_serial, &st);
    if (mooneye) {
        gb_set_breakpoint_callback(gb, on_breakpoint, &st, true);
    }

    double t0 = now_seconds();
    uint64_t executed_frames = 0u;
    bool blargg_done = false;
    uint8_t blargg_status = 0u;
    char blargg_text[4096];
    blargg_text[0] = '\0';

    for (uint64_t f = 0; f < frames; ++f) {
        gb->ppu.frame_ready = false;
        uint32_t budget = 0u;
        while (!gb->ppu.frame_ready && budget < GB_FRAME_DOTS && !st.stop_requested) {
            uint32_t cyc = gb_cpu_step(gb);
            if (cyc == 0u || gb->cpu.locked) {
                st.stop_requested = true;
                break;
            }
            budget += cyc;
        }
        executed_frames++;

        if (blargg_ram && check_blargg_ram(gb, &blargg_status, blargg_text, sizeof(blargg_text))) {
            blargg_done = true;
            break;
        }

        if (stop_on_serial && st.serial_buf) {
            if (strstr(st.serial_buf, "Passed") || strstr(st.serial_buf, "Failed")) {
                /* Run a couple extra frames for trailing output */
                for (int extra = 0; extra < 2; ++extra) {
                    gb_run_frame(gb);
                }
                break;
            }
        }
        if (st.stop_requested) {
            break;
        }
    }

    double elapsed = now_seconds() - t0;

    if (blargg_done) {
        printf("%s\n", blargg_text);
    }

    if (bmp_path) {
        if (write_bmp(bmp_path, gb_get_framebuffer(gb), GB_SCREEN_W, GB_SCREEN_H) != 0) {
            fprintf(stderr, "Failed to write screenshot '%s'\n", bmp_path);
        }
    }

    if (print_crc) {
        uint32_t crc = gb_crc32(gb->ppu.shade_fb, sizeof(gb->ppu.shade_fb));
        printf("FB_CRC32=0x%08X\n", crc);
    }

    if (bench) {
        double fps = elapsed > 0.0 ? (double)executed_frames / elapsed : 0.0;
        double mhz = elapsed > 0.0 ? ((double)gb->total_tcycles / 1e6) / elapsed : 0.0;
        double speed = elapsed > 0.0 ? ((double)gb->total_tcycles / (double)GB_CLOCK_HZ) / elapsed : 0.0;
        size_t rss = peak_rss_bytes();
        printf("BENCH frames=%llu cycles=%llu time=%.4fs fps=%.2f mhz=%.2f speed=%.2fx peak_rss_kb=%zu core_bytes=%zu\n",
               (unsigned long long)executed_frames,
               (unsigned long long)gb->total_tcycles,
               elapsed, fps, mhz, speed,
               rss / 1024u,
               sizeof(Gb));
    }

    int exit_code = 0;
    if (mooneye) {
        if (st.mooneye_done && st.mooneye_pass) {
            printf("MOONEYE=PASS\n");
            exit_code = 0;
        } else if (st.mooneye_done && !st.mooneye_pass) {
            printf("MOONEYE=FAIL\n");
            exit_code = 1;
        } else {
            printf("MOONEYE=TIMEOUT\n");
            exit_code = 2;
        }
    } else if (blargg_done) {
        exit_code = (blargg_status == 0u) ? 0 : 1;
    } else if (blargg_ram && !blargg_done) {
        exit_code = 2;
    } else if (stop_on_serial && st.serial_buf) {
        if (strstr(st.serial_buf, "Passed")) {
            exit_code = 0;
        } else if (strstr(st.serial_buf, "Failed")) {
            exit_code = 1;
        } else {
            exit_code = 2;
        }
    } else if (stop_on_serial) {
        exit_code = 2;
    }

    free(st.serial_buf);
    gb_destroy(gb);
    return exit_code;
}
