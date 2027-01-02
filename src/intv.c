// license:BSD-3-Clause
// copyright-holders:Nathan Woods, Frank Palazzolo, Fabio Priuli
//
// intv.c -- the Intellivision board (intv.h): MAME 0.288's intv driver
// (intv.cpp, intv_m.cpp), its STIC (stic.cpp), the AY-3-8914's registers
// (ay8910.cpp's ay8914 part), the hand controllers (bus/intv_ctrl) and the
// ECS (bus/intv/ecs.cpp, its keyboard from bus/intv_ctrl/ecs_ctrl.cpp), in C.
// The STIC's drawing, collisions and register masks are MAME's, line for
// line where it matters; the comments say where this differs in form.
#include "intv.h"

#include <string.h>

#include "sched/sched.h"
#include "sp0256/sp0256.c"              // lib/sp0256: the Intellivoice's SP0256 (MAME's sp0256.cpp)

#if defined(PICO_ON_DEVICE) && PICO_ON_DEVICE
#define INTV_HOT __attribute__((section(".time_critical.intv")))
#else
#define INTV_HOT
#endif

intv_t intv;
intv_picture_t intv_pic;
void (*intv_frame_hook)(void);

static uint16_t exec_rom[0x1000];       // $1000-$1FFF
static const uint8_t *grom;             // $3000-$37FF, 2K bytes
static const intv_cart_t *cart;
static uint16_t ffff_page[256];         // an empty cart page reads 0xFFFF
static const uint16_t zero_page[256];   // unmapped: 0 (MAME's unmap value)
static const uint16_t *rd[256];         // reads: the page's words, or NULL for a handler

// ---- the STIC (stic.cpp) -------------------------------------------------------------------
enum { MOBS = 8, CARD_WIDTH = 8, CARD_HEIGHT = 8, X_SCALE = 1, Y_SCALE = 2 };
enum { OVERSCAN_LEFT_WIDTH = 13, OVERSCAN_RIGHT_WIDTH = 17, OVERSCAN_TOP_HEIGHT = 12, OVERSCAN_BOTTOM_HEIGHT = 12 };
enum { CYCLES_PER_SCANLINE = 57, ROW_BUSRQ = 110, FRAME_BUSRQ = 42, VBLANK_END = 3790, FIRST_FETCH = 3933 };
enum { BACKTAB_WIDTH = 20, BACKTAB_HEIGHT = 12, STIC_REGISTERS = 0x33, CSRS = 4 };
#define STIC_MXR 0x0000
#define STIC_MXR_XSIZE 0x0400
#define STIC_MXR_VIS 0x0200
#define STIC_MXR_COL 0x0100
#define STIC_MXR_X 0x00FF
#define STIC_MYR 0x0008
#define STIC_MYR_YFLIP 0x0800
#define STIC_MYR_XFLIP 0x0400
#define STIC_MYR_YSIZE 0x0200
#define STIC_MYR_YFULL 0x0100
#define STIC_MYR_YRES 0x0080
#define STIC_MYR_Y 0x007F
#define STIC_MAR 0x0010
#define STIC_MAR_PRI 0x2000
#define STIC_MAR_FG3 0x1000
#define STIC_MAR_SEL 0x0800
#define STIC_MAR_C 0x07F8
#define STIC_MAR_FG20 0x0007
#define STIC_MCR 0x0018
#define STIC_MCR_BRDR 0x0200
#define STIC_MCR_BKGD 0x0100
#define STIC_DER 0x0020
#define STIC_GMR 0x0021
#define STIC_CSR 0x0028
#define STIC_CSR_BG 0x000F
#define STIC_BCR 0x002C
#define STIC_BCR_BC 0x000F
#define STIC_HDR 0x0030
#define STIC_HDR_DEL 0x0007
#define STIC_VDR 0x0031
#define STIC_VDR_DEL 0x0007
#define STIC_CBR 0x0032
#define STIC_CBR_ROW 0x0002
#define STIC_CBR_COL 0x0001
#define STIC_FBM_BG2 0x2000
#define STIC_FBM_BG310 0x1600
#define STIC_FBM_SEL 0x0800
#define STIC_FBM_C 0x01F8
#define STIC_FBM_FG 0x0007
#define STIC_CSTM_ADV 0x2000
#define STIC_CSTM_FG3 0x1000
#define STIC_CSTM_SEL 0x0800
#define STIC_CSTM_C50 0x01F8
#define STIC_CSTM_FG20 0x0007
#define STIC_CSTM_C 0x07F8
#define STIC_CSQM_D2 0x2000
#define STIC_CSQM_D10 0x0600
#define STIC_CSQM_C 0x01C0
#define STIC_CSQM_B 0x0038
#define STIC_CSQM_A 0x0007
#define FOREGROUND_BIT 0x0010

typedef struct {
    int visible, xpos, ypos, coll, collision, doublex, doubley, quady, xflip, yflip;
    int behind_foreground, grom, card, color, doubleyres;
} sprite_t;

static struct {
    int regs[STIC_REGISTERS];
    uint8_t gram[512];
    int color_stack_mode, handshake, border_color, col_delay, row_delay, left_edge_inhibit, top_edge_inhibit;
    uint16_t backtab[BACKTAB_HEIGHT][BACKTAB_WIDTH];
    sprite_t sprite[MOBS];
    // m_sprite_buffers[i][x][y] as bits: rows[i][y] bit x (x 0-15, y 0-127)
    uint16_t rows[MOBS][128];
} stic;

// MAME's bitmap is 189 x 240; the board keeps x 13-172, lines 24-215.
// Only the background's cards can land outside it (they're under the
// borders there), and those writes are dropped.
static inline void set_px(int x, int y, int color) {
    x -= INTV_X0;
    y -= INTV_Y0;
    if ((unsigned)x < INTV_W && (unsigned)y < INTV_H) intv_pic.px[y][x] = (uint8_t)color;
}
static inline int get_px(int x, int y) { return intv_pic.px[y - INTV_Y0][x - INTV_X0]; }

static void stic_reset(void) {
    memset(stic.sprite, 0, sizeof stic.sprite);
    memset(stic.rows, 0, sizeof stic.rows);
    memset(stic.regs, 0, sizeof stic.regs);
    for (int i = 0; i < 64; i++) stic.gram[i] = 0;      // (MAME clears only the first 64 bytes)
    stic.color_stack_mode = 0;
    stic.handshake = 0;
    stic.border_color = 0;
    stic.col_delay = stic.row_delay = 0;
    stic.left_edge_inhibit = stic.top_edge_inhibit = 0;
}

static bool sprites_collide(int n1, int n2) {
    int16_t x0, y0, w0, h0, x1, y1, w1, h1, x2, y2, w2, h2;
    const sprite_t *s1 = &stic.sprite[n1], *s2 = &stic.sprite[n2];
    x0 = OVERSCAN_LEFT_WIDTH + stic.col_delay - CARD_WIDTH;
    y0 = OVERSCAN_TOP_HEIGHT + stic.row_delay - CARD_HEIGHT;
    x1 = (s1->xpos + x0) * X_SCALE;
    y1 = (s1->ypos + y0) * Y_SCALE;
    x2 = (s2->xpos + x0) * X_SCALE;
    y2 = (s2->ypos + y0) * Y_SCALE;
    w1 = (s1->doublex ? 2 : 1) * CARD_WIDTH;
    w2 = (s2->doublex ? 2 : 1) * CARD_WIDTH;
    h1 = (s1->quady ? 4 : 1) * (s1->doubley ? 2 : 1) * (s1->doubleyres ? 2 : 1) * CARD_HEIGHT;
    h2 = (s2->quady ? 4 : 1) * (s2->doubley ? 2 : 1) * (s2->doubleyres ? 2 : 1) * CARD_HEIGHT;
    if ((x1 >= x2 + w2) || (y1 >= y2 + h2) || (x2 >= x1 + w1) || (y2 >= y1 + h1)) return false;
    x0 = x1 > x2 ? x1 : x2;
    y0 = y1 > y2 ? y1 : y2;
    w0 = (x1 + w1 < x2 + w2 ? x1 + w1 : x2 + w2) - x0;
    h0 = (y1 + h1 < y2 + h2 ? y1 + h1 : y2 + h2) - y0;
    x1 = x0 - x1;
    y1 = y0 - y1;
    x2 = x0 - x2;
    y2 = y0 - y2;
    const uint32_t wmask = (1u << w0) - 1;
    for (int y = 0; y < h0; y++)
        if (((uint32_t)stic.rows[n1][y + y1] >> x1) & ((uint32_t)stic.rows[n2][y + y2] >> x2) & wmask) return true;
    return false;
}

static void determine_sprite_collisions(void) {
    for (int i = 0; i < MOBS - 1; i++) {
        sprite_t *s1 = &stic.sprite[i];
        if (s1->xpos == 0 || !s1->coll) continue;
        for (int j = i + 1; j < MOBS; j++) {
            sprite_t *s2 = &stic.sprite[j];
            if (s2->xpos == 0 || !s2->coll) continue;
            if (sprites_collide(i, j)) {
                s1->collision |= (1 << j);
                s2->collision |= (1 << i);
            }
        }
    }
}

static void render_sprites(void) {
    for (int i = 0; i < MOBS; i++) {
        const sprite_t *s = &stic.sprite[i];
        const int32_t card_loc = s->grom ? s->card * CARD_HEIGHT : (s->card & 0x003F) * CARD_HEIGHT;
        const int32_t pixel_size = (s->quady ? 4 : 1) * (s->doubley ? 2 : 1);
        const int32_t height = pixel_size * (s->doubleyres ? 2 : 1) * CARD_HEIGHT;
        const int width = CARD_WIDTH * (1 + s->doublex);
        for (int j = 0; j < height; j++) {
            const int32_t loc = card_loc + j / pixel_size;
            int32_t data;
            if (s->grom)
                data = grom[loc & 0x7FF];   // (MAME reads past the GROM for card 255's second half)
            else if (loc < 0x200)
                data = stic.gram[loc];
            else
                data = 0xFFFF;
            const int next_y = s->yflip ? (height - j - 1) : j;
            // the row's bits: k-th pixel from the left is bit (7 - k / (1 + doublex)) of data;
            // with xflip it goes to x = width - 1 - k
            uint16_t row = 0;
            for (int k = 0; k < width; k++) {
                const int x = s->xflip ? width - 1 - k : k;
                if (data & (1 << ((CARD_WIDTH - 1) - k / (1 + s->doublex)))) row |= (uint16_t)(1u << x);
            }
            // MAME keeps the buffer's other columns as they were; only x < width is ever read
            stic.rows[i][next_y] = (uint16_t)((stic.rows[i][next_y] & ~((1u << width) - 1)) | row);
        }
    }
}

static INTV_HOT void render_line(uint8_t bits, int x, int y, int fg, int bg) {
    for (int i = 0; i < CARD_WIDTH; i++) {
        const int c = bits & (1 << ((CARD_WIDTH - 1) - i)) ? fg : bg;
        set_px(x + i, y, c);
        set_px(x + i, y + 1, c);
    }
}

// a box (intv_plot_box), clipped to the kept part
static void plot_box(int x, int y, int w, int h, int color) {
    for (int yy = y; yy < y + h; yy++)
        for (int xx = x; xx < x + w; xx++) set_px(xx, yy, color);
}

// MAME stores SET_COLOR(c) (2c + 1) and reads back GET_COLOR: c, whatever
// its size. The board keeps c's low 5 bits: the colour and the foreground bit.
static inline int pen(int c) { return c & 0x1F; }

static INTV_HOT void render_color_stack_mode(void) {
    uint8_t cs = 0;
    int ny = (OVERSCAN_TOP_HEIGHT + stic.row_delay) * Y_SCALE;
    for (int h = 0; h < BACKTAB_HEIGHT; h++, ny += CARD_HEIGHT * Y_SCALE) {
        int nx = (OVERSCAN_LEFT_WIDTH + stic.col_delay) * X_SCALE;
        for (int w = 0; w < BACKTAB_WIDTH; w++, nx += CARD_WIDTH * X_SCALE) {
            const uint16_t card = stic.backtab[h][w];
            if ((card & (STIC_CSTM_FG3 | STIC_CSTM_SEL)) == STIC_CSTM_FG3) {
                const int cs_color = stic.regs[STIC_CSR + cs];
                const int c0 = card & STIC_CSQM_A;
                const int c1 = (card & STIC_CSQM_B) >> 3;
                const int c2 = (card & STIC_CSQM_C) >> 6;
                const int c3 = ((card & STIC_CSQM_D2) >> 11) | ((card & STIC_CSQM_D10) >> 9);
                plot_box(nx, ny, 4, 8, pen(c0 == 7 ? cs_color : (c0 | FOREGROUND_BIT)));
                plot_box(nx + 4, ny, 4, 8, pen(c1 == 7 ? cs_color : (c1 | FOREGROUND_BIT)));
                plot_box(nx, ny + 8, 4, 8, pen(c2 == 7 ? cs_color : (c2 | FOREGROUND_BIT)));
                plot_box(nx + 4, ny + 8, 4, 8, pen(c3 == 7 ? cs_color : (c3 | FOREGROUND_BIT)));
            } else {
                if (card & STIC_CSTM_ADV) cs = (cs + 1) & (CSRS - 1);
                const int fg = ((card & STIC_CSTM_FG3) >> 9) | (card & STIC_CSTM_FG20) | FOREGROUND_BIT;
                const int bg = stic.regs[STIC_CSR + cs] & STIC_CSR_BG;
                const uint8_t *mem = (card & STIC_CSTM_SEL) ? stic.gram + (card & STIC_CSTM_C50) : grom + (card & STIC_CSTM_C);
                for (int j = 0; j < CARD_HEIGHT; j++) render_line(mem[j], nx, ny + j * Y_SCALE, fg, bg);
            }
        }
    }
}

static INTV_HOT void render_fg_bg_mode(void) {
    int ny = (OVERSCAN_TOP_HEIGHT + stic.row_delay) * Y_SCALE;
    for (int h = 0; h < BACKTAB_HEIGHT; h++, ny += CARD_HEIGHT * Y_SCALE) {
        int nx = (OVERSCAN_LEFT_WIDTH + stic.col_delay) * X_SCALE;
        for (int w = 0; w < BACKTAB_WIDTH; w++, nx += CARD_WIDTH * X_SCALE) {
            const uint16_t card = stic.backtab[h][w];
            const int fg = (card & STIC_FBM_FG) | FOREGROUND_BIT;
            const int bg = ((card & STIC_FBM_BG2) >> 11) | ((card & STIC_FBM_BG310) >> 9);
            const uint8_t *mem = (card & STIC_FBM_SEL) ? stic.gram + (card & STIC_FBM_C) : grom + (card & STIC_FBM_C);
            for (int j = 0; j < CARD_HEIGHT; j++) render_line(mem[j], nx, ny + j * Y_SCALE, fg, bg);
        }
    }
}

intv_mob_t intv_mob[INTV_MOBS];
uint8_t (*intv_mob_hook)(void);

// (with a hook, a MOB's rows end up as what it shows, and it isn't drawn)
static INTV_HOT void copy_sprites_to_background(void) {
    const bool keep = intv_mob_hook != NULL;
    for (int i = MOBS - 1; i >= 0; i--) {
        sprite_t *s = &stic.sprite[i];
        intv_mob[i].shown = false;
        if (s->xpos == 0 || (!s->coll && !s->visible)) continue;
        bool border_coll = false, fg_coll = false;
        const uint8_t height = (uint8_t)((s->quady ? 4 : 1) * (s->doubley ? 2 : 1) * (s->doubleyres ? 2 : 1) * CARD_HEIGHT);
        const uint8_t width = (uint8_t)((s->doublex ? 2 : 1) * CARD_WIDTH);
        const int16_t left_x = (int16_t)((s->xpos - CARD_WIDTH + OVERSCAN_LEFT_WIDTH + stic.col_delay) * X_SCALE);
        int16_t next_y = (int16_t)((s->ypos - CARD_HEIGHT + OVERSCAN_TOP_HEIGHT + stic.row_delay) * Y_SCALE);
        const int16_t left_border = (OVERSCAN_LEFT_WIDTH + (stic.left_edge_inhibit ? CARD_WIDTH : 0)) * X_SCALE;
        const int16_t right_border = (OVERSCAN_LEFT_WIDTH + BACKTAB_WIDTH * CARD_WIDTH - 1 - 1) * X_SCALE;
        const int16_t top_border = (int16_t)((OVERSCAN_TOP_HEIGHT + (stic.top_edge_inhibit ? CARD_HEIGHT : 0)) * Y_SCALE);
        const int16_t bottom_border = (OVERSCAN_TOP_HEIGHT + BACKTAB_HEIGHT * CARD_HEIGHT) * Y_SCALE - 1;
        if (keep && s->visible)
            intv_mob[i] = (intv_mob_t){true, (uint8_t)(s->color & 15), height, (int16_t)(left_x - INTV_X0),
                                       (int16_t)(next_y - INTV_Y0), stic.rows[i]};
        // (uint8_t y as MAME's: a sprite is 128 lines at most)
        for (uint8_t y = 0; y < height; y++) {
            const uint16_t row = stic.rows[i][y];
            uint16_t shows = 0;
            if (row) {
                for (uint8_t x = 0; x < width; x++) {
                    if (!(row & (1u << x))) continue;
                    const int32_t next_x = left_x + x;
                    if (next_x < left_border || next_x > right_border || next_y < top_border || next_y > bottom_border) {
                        border_coll = true;
                        continue;
                    }
                    const int cur = get_px(next_x, next_y);
                    if (cur & FOREGROUND_BIT) {
                        fg_coll = true;
                        if (s->behind_foreground) continue;
                    }
                    if (keep) shows |= (uint16_t)(1u << x);
                    else if (s->visible) set_px(next_x, next_y, pen(s->color | (cur & FOREGROUND_BIT)));
                }
            }
            if (keep) stic.rows[i][y] = shows;
            next_y++;
        }
        if (s->coll) {
            if (fg_coll) s->collision |= STIC_MCR_BKGD;
            if (border_coll) s->collision |= STIC_MCR_BRDR;
        }
    }
}

// The hook's MOBs: what's under the borders cleared, then the ones it asks
// for into the picture
static void hooked_mobs(void) {
    const int left = stic.left_edge_inhibit ? CARD_WIDTH : stic.col_delay;
    const int top = (stic.top_edge_inhibit ? CARD_HEIGHT : stic.row_delay) * Y_SCALE;
    for (int i = 0; i < MOBS; i++) {
        intv_mob_t *m = &intv_mob[i];
        if (!m->shown) continue;
        const int cut = left - m->x;
        if (cut > 0)
            for (int y = 0; y < m->lines; y++) m->rows[y] = cut > 15 ? 0 : (uint16_t)(m->rows[y] >> cut << cut);
        for (int y = 0; y < m->lines && m->y + y < top; y++) m->rows[y] = 0;
    }
    const uint8_t draw = intv_mob_hook();
    for (int i = MOBS - 1; i >= 0; i--) {
        const intv_mob_t *m = &intv_mob[i];
        if (!m->shown || !(draw >> i & 1)) continue;
        for (int y = 0; y < m->lines; y++)
            for (int x = 0; x < CARD_WIDTH * 2; x++)
                if (m->rows[y] >> x & 1) {
                    uint8_t *px = &intv_pic.px[m->y + y][m->x + x];
                    *px = (uint8_t)pen(m->colour | (*px & FOREGROUND_BIT));
                }
    }
}

// The borders: the board keeps their size (intv_pic), and paints the parts
// that cover the kept area (the left and top boxes grow with the delays)
static void draw_borders(void) {
    const int left = (OVERSCAN_LEFT_WIDTH + (stic.left_edge_inhibit ? CARD_WIDTH : stic.col_delay)) * X_SCALE;
    const int top = (OVERSCAN_TOP_HEIGHT + (stic.top_edge_inhibit ? CARD_HEIGHT : stic.row_delay)) * Y_SCALE;
    const int bc = stic.border_color;
    plot_box(0, 0, left, INTV_Y0 + INTV_H, bc);
    plot_box((OVERSCAN_LEFT_WIDTH + BACKTAB_WIDTH * CARD_WIDTH - 1) * X_SCALE, 0, OVERSCAN_RIGHT_WIDTH, INTV_Y0 + INTV_H, bc);
    plot_box(0, 0, INTV_X0 + INTV_W, top, bc);
    intv_pic.border = (uint8_t)bc;
    intv_pic.col_delay = (uint8_t)stic.col_delay;
    intv_pic.row_delay = (uint8_t)stic.row_delay;
    intv_pic.left_inhibit = (uint8_t)stic.left_edge_inhibit;
    intv_pic.top_inhibit = (uint8_t)stic.top_edge_inhibit;
}

static void stic_screenrefresh(void) {
    if (stic.handshake != 0) {
        stic.handshake = 0;
        if (stic.color_stack_mode)
            render_color_stack_mode();
        else
            render_fg_bg_mode();
        render_sprites();
        for (int i = 0; i < MOBS; i++) stic.sprite[i].collision = 0;
        determine_sprite_collisions();
        copy_sprites_to_background();
        if (intv_mob_hook) hooked_mobs();
        for (int i = 0; i < MOBS; i++) stic.regs[STIC_MCR + i] |= stic.sprite[i].collision;
        draw_borders();
    } else {
        // STIC disabled: all border colour
        memset(intv_pic.px, stic.border_color, sizeof intv_pic.px);
        intv_pic.border = (uint8_t)stic.border_color;
        intv_pic.col_delay = intv_pic.row_delay = 0;
        intv_pic.left_inhibit = intv_pic.top_inhibit = 0;
        for (int i = 0; i < MOBS; i++) intv_mob[i].shown = false;
        if (intv_mob_hook) (void)intv_mob_hook();
    }
}

static uint16_t stic_read(unsigned offset) {
    if (offset < 0x08) return 0x3800 | (stic.regs[offset] & 0x07FF);
    if (offset < 0x10) return 0x3000 | (stic.regs[offset] & 0x0FFF);
    if (offset < 0x18) return stic.regs[offset] & 0x3FFF;
    if (offset < 0x20) return 0x3C00 | (stic.regs[offset] & 0x03FF);
    switch (offset) {
    case STIC_GMR: stic.color_stack_mode = 1; return 0x3FFF;
    case STIC_DER: return 0x3FFF;
    case STIC_CSR + 0: case STIC_CSR + 1: case STIC_CSR + 2: case STIC_CSR + 3:
    case STIC_BCR: return 0x3FF0 | (stic.regs[offset] & 0x000F);
    case STIC_HDR: case STIC_VDR: return 0x3FF8 | (stic.regs[offset] & 0x0007);
    case STIC_CBR: return 0x3FFC | (stic.regs[offset] & 0x0003);
    default: return 0x3FFF;
    }
}

static void stic_write(unsigned offset, uint16_t data) {
    sprite_t *s = &stic.sprite[offset & (MOBS - 1)];
    if (offset < 0x08) {
        s->doublex = !!(data & STIC_MXR_XSIZE);
        s->visible = !!(data & STIC_MXR_VIS);
        s->coll = !!(data & STIC_MXR_COL);
        s->xpos = data & STIC_MXR_X;
    } else if (offset < 0x10) {
        s->yflip = !!(data & STIC_MYR_YFLIP);
        s->xflip = !!(data & STIC_MYR_XFLIP);
        s->quady = !!(data & STIC_MYR_YSIZE);
        s->doubley = !!(data & STIC_MYR_YFULL);
        s->doubleyres = !!(data & STIC_MYR_YRES);
        s->ypos = data & STIC_MYR_Y;
    } else if (offset < 0x18) {
        s->behind_foreground = !!(data & STIC_MAR_PRI);
        s->grom = !(data & STIC_MAR_SEL);
        s->card = (data & STIC_MAR_C) >> 3;
        s->color = ((data & STIC_MAR_FG3) >> 9) | (data & STIC_MAR_FG20);
    } else if (offset < 0x20) {
        data &= (uint16_t)~(1 << (offset & (MOBS - 1)));
    } else {
        switch (offset) {
        case STIC_DER: stic.handshake = 1; break;
        case STIC_GMR: stic.color_stack_mode = 0; break;
        case STIC_BCR: stic.border_color = data & STIC_BCR_BC; break;
        case STIC_HDR: stic.col_delay = data & STIC_HDR_DEL; break;
        case STIC_VDR: stic.row_delay = data & STIC_VDR_DEL; break;
        case STIC_CBR:
            stic.left_edge_inhibit = data & STIC_CBR_COL;
            stic.top_edge_inhibit = (data & STIC_CBR_ROW) >> 1;
            break;
        default: break;
        }
    }
    if (offset < STIC_REGISTERS) stic.regs[offset] = data;
}

void intv_stic_dump(intv_stic_dump_t *d) {
    memcpy(d->regs, stic.regs, sizeof d->regs);
    memcpy(d->gram, stic.gram, sizeof d->gram);
    d->handshake = stic.handshake;
    d->color_stack_mode = stic.color_stack_mode;
}

// ---- the AY-3-8914 (ay8910.cpp): registers and the controllers on its ports --------------
static const uint8_t map8914[16] = {0, 2, 4, 11, 1, 3, 5, 12, 7, 6, 13, 8, 9, 10, 14, 15};
static const uint8_t mask8914[16] = {0xff, 0x0f, 0xff, 0x0f, 0xff, 0x0f, 0x1f, 0xff, 0x3f, 0x3f, 0x3f, 0xff, 0xff, 0x0f, 0xff, 0xff};

static uint8_t ay_read(unsigned offset) {
    const uint8_t r = map8914[offset & 15];
    intv.ay_latch = r;                  // address_w: a register 0-15, so active
    intv.ay_active = true;
    if (r == 14) intv.ay[14] = intv.ctrl[0];        // port A: the right controller
    else if (r == 15) intv.ay[15] = intv.ctrl[1];   // port B: the left one
    return intv.ay[r] & mask8914[r];
}

static void ay_write(unsigned offset, uint8_t data) {
    const uint8_t r = map8914[offset & 15];
    intv.ay_latch = r;
    intv.ay_active = true;
    intv.ay[r] = data;
    if (r == 13) intv.env_restarts++;
}

uint8_t intv_ctrl_code(uint16_t keypad, uint16_t disc) {
    static const uint8_t keypad_table[] = {0xff, 0x3f, 0x9f, 0x5f, 0xd7, 0xb7, 0x77, 0xdb,
                                           0xbb, 0x7b, 0xdd, 0xbd, 0x7d, 0xde, 0xbe, 0x7e};
    static const uint8_t disc_table[] = {0xf3, 0xe3, 0xe7, 0xf7, 0xf6, 0xe6, 0xee, 0xfe,
                                         0xfc, 0xec, 0xed, 0xfd, 0xf9, 0xe9, 0xeb, 0xfb};
    uint8_t res = 0xff;
    for (int i = 0; i < 16; i++) {
        if (keypad >> i & 1) res &= keypad_table[i];
        if (disc >> i & 1) res &= disc_table[i];
    }
    return res;
}

// ---- the memory map (intv_mem) -------------------------------------------------------------
static inline bool stic_open(void) { return intv.bus_copy_mode || !stic.handshake; }

// ---- the Intellivoice (MAME's bus/intv/voice.cpp: an SP0256-012 and its SPB640) -----------
// MAME brings the SP0256's stream up to the CPU's time before each read and
// write of $0080-$0081: at time t, every sample whose index is at most
// floor(t x rate) (none at time 0). LRQ changes only as samples are made,
// so the CPU sees it change when MAME's does. The samples wait in a ring
// for intv_voice_take().
#define VOICE_RING 512                  // (a power of 2: three lists' worth and more)
static sp0256_t voice;
static int16_t voice_ring[VOICE_RING];
static uint64_t voice_made, voice_taken;   // samples made (the stream's next index), and taken
uint32_t intv_voice_writes;

static __attribute__((noinline)) void voice_update(void) {
    const sched_time_t now = sched_now();
    if (now == 0 && sched_epoch() == 0) return;
    const uint64_t upto = sched_ticks(now, INTV_VOICE_RATE);
    while (voice_made <= upto) {
        const uint32_t at = (uint32_t)(voice_made & (VOICE_RING - 1));
        uint64_t n = upto + 1 - voice_made;
        if (n > VOICE_RING - at) n = VOICE_RING - at;
        sp0256_render(&voice, voice_ring + at, (int)n);
        voice_made += n;
    }
}

#ifdef INTV_VOICE_LOG                   // (Mac tests: each access, as test/intv's MAME taps log them)
#include <stdio.h>
FILE *intv_voice_log;
static void vlog(char rw, unsigned a, uint16_t d) {
    if (!intv_voice_log) return;
    sched_time_t t = sched_now();
    uint32_t sec = sched_epoch();
    while (t >= SCHED_SEC) t -= SCHED_SEC, sec++;
    fprintf(intv_voice_log, "%u %lld %c %04x %04x\n", (unsigned)sec, (long long)t, rw, a & 1, d);
}
#else
#define vlog(rw, a, d) do { } while (0)
#endif

static __attribute__((noinline)) uint16_t voice_read(unsigned a) {
    voice_update();
    const uint16_t d = sp0256_spb640_r(&voice, a & 1);
    vlog('R', a, d);
    return d;
}

static __attribute__((noinline)) void voice_write(unsigned a, uint16_t d) {
    vlog('W', a, d);
    voice_update();
    sp0256_spb640_w(&voice, a & 1, d);
    intv_voice_writes++;
}

int intv_voice_take(int16_t *out, int max) {
    if (!cart || !cart->voice) return 0;
    voice_update();
    if (voice_made - voice_taken > VOICE_RING) voice_taken = voice_made - VOICE_RING;
    int n = 0;
    for (; voice_taken < voice_made && n < max; voice_taken++) out[n++] = voice_ring[voice_taken & (VOICE_RING - 1)];
    return n;
}

uint64_t intv_voice_taken(void) { return voice_taken; }

void intv_run_voice(uint64_t n) {
    // sample n - 1 is made at time (n - 1) / rate: run the board's timeslices to there
    if (n > voice_made) sched_run_to(n - 1, INTV_VOICE_RATE);
}

bool intv_voice_idle(void) {
    return voice.sby;                   // (a word can stay in the FIFO after: B-17 Bomber leaves one)
}

// ---- the ECS (MAME's bus/intv/ecs.cpp, intv_ctrl/ecs_ctrl.cpp) ------------------------------
// Its AY-3-8914 at $F0-$FF: port A drives the keyboard's columns, port B
// reads its rows.
static __attribute__((noinline)) uint8_t ay2_read(unsigned offset) {
    const uint8_t r = map8914[offset & 15];
    if (r == 14) {
        intv.ay2[14] = 0xff;                // the keyboard's port A reads nothing
    } else if (r == 15) {
        uint8_t v = 0xff;
        const uint8_t cols = (uint8_t)~intv.ay2_porta;
        for (int i = 0; i < 7; i++)
            if (cols >> i & 1) v &= intv.keys[i];
        intv.ay2[15] = v;
    }
    return intv.ay2[r] & mask8914[r];
}

static __attribute__((noinline)) void ay2_write(unsigned offset, uint8_t data) {
    const uint8_t r = map8914[offset & 15];
    intv.ay2[r] = data;
    if (r == 13) intv.env2_restarts++;
    if (r == 7) {
        if ((data ^ intv.ay2_enable) & 0x40) intv.ay2_porta = data & 0x40 ? intv.ay2[14] : 0xff;
        intv.ay2_enable = data;
    } else if (r == 14 && (intv.ay2[7] & 0x40)) {
        intv.ay2_porta = data;
    }
}

// the paged ROM: $2000 (page 1 the ECS's, page 0 none), $7000 (0 the
// ECS's, 1 none), $E000 (1 the ECS's, 0 the cart's), $F000 (the cart's
// first or, WSMLB's, second)
static __attribute__((noinline)) void ecs_map(int k) {
    const uint16_t *rom = NULL;                 // the ECS's 4K words there, or
    const uint16_t *const *pages = NULL;        // the cart's pages, or (both NULL) none
    switch (k) {
    case 2: rom = intv.ecs_bank[2] ? cart->ecs : NULL; break;
    case 7: rom = intv.ecs_bank[7] ? NULL : cart->ecs + 0x1000; break;
    case 14: rom = intv.ecs_bank[14] ? cart->ecs + 0x2000 : NULL, pages = rom ? NULL : cart->page + 0xE0; break;
    default: pages = intv.ecs_bank[15] ? cart->page_f0_1 : cart->page + 0xF0; break;
    }
    for (int p = 0; p < 16; p++)
        rd[(k << 4) + p] = rom ? rom + (p << 8) : pages && pages[p] ? pages[p] : ffff_page;
}

static __attribute__((noinline)) void ecs_bank_write(uint16_t a, uint16_t d) {
    const int k = a >> 12;
    if ((k != 2 && k != 7 && k != 14 && k != 15) || (d & 0xfffe) != ((k << 12) | 0x0a50)) return;
    intv.ecs_bank[k] = d & 1;
    ecs_map(k);
}

// ---- a cart with more than flat ROM (intv_ext_t) ---------------------------------------------
// (small, not fast: a game does these things far less often than it reads)
#if defined(__GNUC__) && !defined(__clang__)
#define EXT __attribute__((noinline, optimize("Os")))
#else
#define EXT __attribute__((noinline))
#endif

// the bus's page p: what reads see there
static EXT void ext_map(int p) {
    intv_ext_t *x = cart->ext;
    if (p != 0x04 && (p < 0x20 || (p >= 0x30 && p < 0x40))) return;     // not the cart's
    if (x->jlp_on && p >= 0x80 && p < 0xA0) {
        // (its first and last pages have registers: ext_read)
        rd[p] = p == 0x80 || p == 0x9F ? NULL : x->jram + ((p - 0x80) << 8);
        return;
    }
    if (cart->ecs && p >= 0x40 && p < 0x48) return;                     // the ECS's RAM
    const int a = x->attr[p], s = p >> 4;
    const uint16_t *src = NULL;
    if ((a & (IA_R | IA_W | IA_B)) == (IA_R | IA_W)) src = x->image[p];     // RAM, before any ROM
    for (int i = x->seg[s]; !src && i < x->seg[s + 1]; i++) {
        const intv_piece_t *q = &x->piece[i];
        if (q->page == x->page[s] && p >= q->first && p < q->first + q->n) src = q->src + ((p - q->first) << 8);
    }
    if (!src && (a & IA_R)) src = x->image[a & IA_B ? (x->bank[p >> 3] + (p & 7)) & 0xFF : p];
    if (!src && cart->ecs) {            // the ECS's ROM, where the cart has none
        if (s == 2 && x->page[2] == 1) src = cart->ecs + ((p & 15) << 8);
        else if (s == 7 && x->page[7] == 0) src = cart->ecs + 0x1000 + ((p & 15) << 8);
        else if (s == 14 && x->page[14] == 1) src = cart->ecs + 0x2000 + ((p & 15) << 8);
    }
    rd[p] = src ? src : ffff_page;
}

static EXT void ext_power(void) {
    intv_ext_t *x = cart->ext;
    for (int w = 0; w < 32; w++) x->bank[w] = (uint8_t)(w << 3);   // (the real registers start with anything)
    memset(x->page, 0, sizeof x->page);
    x->jlp_on = x->jlp == JLP_ON;
    x->crc = 0;
    x->seed = 0xACE1;
    x->dirty_lo = 0xFFFF, x->dirty_hi = 0;
    for (int p = 0; p < 256; p++) ext_map(p);
}

static EXT void ext_bank(unsigned r, uint8_t b) {    // $0040 + r
    intv_ext_t *x = cart->ext;
    const unsigned w = (r & 15) << 1 | r >> 4;
    x->bank[w] = b;
    for (unsigned p = w << 3; p < (w << 3) + 8; p++) ext_map((int)p);
}

static EXT void jlp_switch(bool on) {
    cart->ext->jlp_on = on;
    for (int p = 0x80; p < 0xA0; p++) ext_map(p);
}

static EXT void flash_dirty(unsigned lo, unsigned hi) {
    intv_ext_t *x = cart->ext;
    if (lo < x->dirty_lo) x->dirty_lo = (uint16_t)lo;
    if (hi > x->dirty_hi) x->dirty_hi = (uint16_t)hi;
}

// JLP's flash commands: done at once (the real ones take up to 28 ms)
static EXT void jlp_flash(unsigned a) {
    intv_ext_t *x = cart->ext;
    const unsigned at = x->jram[0x25], row = x->jram[0x26];
    if (!x->flash || row >= x->flash_rows) return;
    uint16_t *f = x->flash + row * JLP_ROW;
    if (a == 0x802F) {
        memset(x->flash + (row & ~7u) * JLP_ROW, 0xFF, 8 * JLP_ROW * 2);
        flash_dirty(row & ~7u, row | 7);
        return;
    }
    if (at < 0x8040 || at + JLP_ROW > 0x9F80) return;
    uint16_t *m = x->jram + (at - 0x8000);
    if (a == 0x802E) {
        memcpy(m, f, JLP_ROW * 2);
        return;
    }
    for (int i = 0; i < JLP_ROW; i++)
        if (f[i] != 0xFFFF) return;     // not empty: dropped
    memcpy(f, m, JLP_ROW * 2);
    flash_dirty(row, row);
}

static EXT void jlp_write(uint16_t a, uint16_t d) {
    intv_ext_t *x = cart->ext;
    uint16_t *m = x->jram - 0x8000;
    m[a] = d;
    if (a < 0x8040) {
        if (a == 0x8034 && d == 0x6A7A) jlp_switch(false);
        else if ((a == 0x802D && d == 0xC0DE) || (a == 0x802E && d == 0xDEC0) || (a == 0x802F && d == 0xBEEF)) jlp_flash(a);
    } else if (a >= 0x9F80 && a < 0x9F8C) {
        const uint16_t p = m[a & ~1], q = m[a | 1];
        const int32_t sp = (int16_t)p, sq = (int16_t)q;
        uint32_t r;
        switch (a >> 1 & 7) {
        case 0: r = (uint32_t)(sp * sq); break;
        case 1: r = (uint32_t)(sp * (int32_t)q); break;
        case 2: r = (uint32_t)((int32_t)p * sq); break;
        case 3: r = (uint32_t)p * q; break;
        // the quotient low, the remainder high (by 0: the document doesn't say; 0 here)
        case 4: r = q ? (uint32_t)(sp % sq) << 16 | (uint16_t)(sp / sq) : 0; break;
        default: r = q ? (uint32_t)(p % q) << 16 | (uint16_t)(p / q) : 0; break;
        }
        m[0x9F8E] = (uint16_t)r;
        m[0x9F8F] = (uint16_t)(r >> 16);
    } else if (a == 0x9FFC) {
        x->crc ^= d;
        for (int i = 0; i < 16; i++) x->crc = (uint16_t)(x->crc >> 1 ^ (x->crc & 1 ? 0xAD52 : 0));
    } else if (a == 0x9FFD) {
        x->crc = d;
    }
}

static EXT uint16_t ext_read(uint16_t a) {
    intv_ext_t *x = cart->ext;          // (only JLP's first and last pages have no words in rd[])
    if (a == 0x9FFD) return x->crc;
    if (a == 0x9FFE) return x->seed = (uint16_t)(x->seed >> 1 ^ (x->seed & 1 ? 0xB400 : 0));
    if (a >= 0x8040) return x->jram[a - 0x8000];
    if (a == 0x8024 && x->flash) return (uint16_t)(x->flash_rows - 1);
    return 0;                           // the first row is 0, and a command reads 0 when it's done
}

static EXT void ext_write(uint16_t a, uint16_t d) {
    intv_ext_t *x = cart->ext;
    const unsigned p = a >> 8;
    if (p >= 0x80 && p < 0xA0 && x->jlp != JLP_NONE) {
        if (x->jlp == JLP_ASK && a >= 0x8040) x->jlp = JLP_ON, jlp_switch(true);
        if (x->jlp_on) {
            jlp_write(a, d);
            return;
        }
        if (a == 0x8033 && d == 0x4A5A) {
            jlp_switch(true);
            return;
        }
    }
    const int at = x->attr[p];
    if (at & IA_W) {
        uint16_t *m = x->image[at & IA_B ? (x->bank[p >> 3] + (p & 7)) & 0xFF : p];
        const uint8_t w = (uint8_t)a;
        if (m && w >= x->lo[p] && w <= x->hi[p]) m[w] = at & IA_N ? d & 0xFF : d;
    }
    if ((x->paged || cart->ecs) && (a & 0x0FFF) == 0x0FFF && (d & 0xFFF0) == ((a & 0xF000) | 0x0A50)) {
        x->page[a >> 12] = d & 15;
        for (unsigned q = a >> 12 << 4; q <= p; q++) ext_map((int)q);
    }
}

static uint16_t read_io(uint16_t a) {
    switch (a >> 8) {
    case 0x00:
        if (a < 0x40) return stic_open() ? stic_read(a) : a;
        if ((a & 0xfffe) == 0x80 && cart->voice) return voice_read(a);
        if (cart->ecs) {
            if (a == 0x80) return 0x8000;   // the Intellivoice: ready for more (LRQ)
            if (a >= 0xF0) return 0xff00 | ay2_read(a & 15);
        }
        return 0;
    case 0x01:
        if (a < 0x1F0) return intv.ram8[a - 0x100];
        return ay_read(a & 15);
    case 0x30: case 0x31: case 0x32: case 0x33: case 0x34: case 0x35: case 0x36: case 0x37:
        return 0xff00 | grom[a - 0x3000];
    case 0x38: case 0x39: case 0x3A: case 0x3B:
        return stic_open() ? stic.gram[a & 0x1ff] : (a & 0x1ff);
    default:
        return cart->ext ? ext_read(a) : 0;
    }
}

static void write_io(uint16_t a, uint16_t d) {
    switch (a >> 8) {
    case 0x00:
        if (a < 0x40 && stic_open()) stic_write(a, d);
        else if ((a & 0xfffe) == 0x80 && cart->voice) voice_write(a, d);
        else if (a >= 0xF0 && cart->ecs) ay2_write(a & 15, (uint8_t)d);
        else if (a >= 0x40 && a < 0x60 && cart->ext && cart->ext->banked) ext_bank(a - 0x40u, (uint8_t)d);
        return;
    case 0x01:
        if (a < 0x1F0)
            intv.ram8[a - 0x100] = (uint8_t)d;
        else
            ay_write(a & 15, (uint8_t)d);
        return;
    case 0x02: case 0x03:
        if (a < 0x360) intv.ram16[a - 0x200] = d;
        return;
    case 0x38: case 0x39: case 0x3A: case 0x3B:
        if (stic_open()) stic.gram[a & 0x1ff] = (uint8_t)d;
        return;
    default:
        if (cart->ecs) {
            if (a >= 0x4000 && a <= 0x47FF) intv.ecs_ram[a & 0x7ff] = d & 0xff;
            else if ((a & 0x0fff) == 0x0fff && !cart->ext) ecs_bank_write(a, d);
        }
        if (cart->ext) {
            ext_write(a, d);
            return;
        }
        if (cart->type == INTV_RAM && a >= 0xD000 && a <= 0xD7FF) intv.cart_ram[a & 0x7ff] = d & 0xff;
        else if (cart->type == INTV_GFACT && a >= 0x8800 && a <= 0x8FFF) intv.cart_ram[a & 0x7ff] = d & 0xff;
        return;
    }
}

static INTV_HOT inline uint16_t intv_read(uint16_t a) {
    const uint16_t *p = rd[a >> 8];
    return p ? p[a & 0xff] : read_io(a);
}

uint16_t intv_peek(uint16_t a) {
    if (a == 0x21) return 0x3FFF;       // (a read of the GMR sets colour stack mode)
    return intv_read(a);
}

static uint16_t iab_r(void) {
    if (intv.reset_vector) {
        intv.reset_vector = false;
        return 0x1000;
    }
    return 0x1004;
}

#define CP1610_READ(a) intv_read((uint16_t)(a))
#define CP1610_WRITE(a, d) write_io((uint16_t)(a), (uint16_t)(d))
#define CP1610_IAB() iab_r()
#include "cp1610.inc"

// ---- the timing: lib/sched -----------------------------------------------------------------
#define SCHED_CPUS 1
#define SCHED_RUN(d, n) cp1610_run(n)
#define SCHED_ABORT(d) cp1610_abort()
#define SCHED_DONE(d) cp1610_done()
#define SCHED_RESET(d) cp1610_reset()
#define SCHED_TIMERS 24
#include "sched/sched.c"

enum { LINE_INTRM = 0 };
#define CPU_CLOCK 894886                // XTAL(3'579'545) / 4, as a u32
#define ATTO_PER_CYCLE 1117460771539LL  // HZ_TO_ATTOSECONDS(894886)
static sched_screen_t screen;
static int tm_complete, tm_btb[BACKTAB_HEIGHT], tm_sound;
static bool frame_seen;

static sched_time_t cycles_to_attotime(int n) { return (sched_time_t)n * ATTO_PER_CYCLE; }

static void interrupt_complete(int param) {
    (void)param;
    sched_set_input(LINE_INTRM, SCHED_CLEAR_LINE);
    intv.bus_copy_mode = false;
}

static void btb_fill(int param) {
    (void)param;
    const uint8_t row = intv.backtab_row;
    for (int col = 0; col < BACKTAB_WIDTH; col++) stic.backtab[row][col] = intv.ram16[col + row * BACKTAB_WIDTH];
    intv.backtab_row++;
}

static void sound_update(int param) { (void)param; }   // MAME's 50 Hz stream update: it ends a timeslice

// INTERRUPT_GEN interrupt: the CPU's VBLANK callback
static void interrupt(void) {
    const int delay = stic.row_delay;
    sched_set_input(LINE_INTRM, SCHED_ASSERT_LINE);
    intv.bus_copy_mode = true;
    intv.backtab_row = 0;
    // (MAME's adjust_icount here does nothing: the CPU isn't running in a VBLANK callback)
    sched_timer_adjust(tm_complete, cycles_to_attotime(VBLANK_END), 0, SCHED_NEVER);
    for (int row = 0; row < BACKTAB_HEIGHT; row++) {
        const int row_cycles = (CYCLES_PER_SCANLINE * Y_SCALE * CARD_HEIGHT - ROW_BUSRQ) * row;
        const int total = FIRST_FETCH - FRAME_BUSRQ + CYCLES_PER_SCANLINE * Y_SCALE * delay + row_cycles;
        sched_timer_adjust(tm_btb[row], cycles_to_attotime(total), 0, SCHED_NEVER);
    }
    stic_screenrefresh();
}

static void on_frame(void) {            // frame_update: MAME's frame_done hooks run here
    if (intv_frame_hook) intv_frame_hook();
    frame_seen = true;
}

static void on_vblank(int state) {
    if (state) {
        intv.frames++;
        interrupt();
    }
}

void intv_power(const uint8_t *exec, const uint8_t *grom_bytes, const intv_cart_t *c) {
    memset(&intv, 0, sizeof intv);
    memset(&intv_pic, 0, sizeof intv_pic);
    intv.ctrl[0] = intv.ctrl[1] = 0xFF;
    for (int i = 0; i < 0x1000; i++) exec_rom[i] = (uint16_t)(exec[2 * i] << 8 | exec[2 * i + 1]);
    grom = grom_bytes;
    cart = c;
    for (int i = 0; i < 256; i++) ffff_page[i] = 0xFFFF;
    // the read map
    for (int p = 0; p < 256; p++) rd[p] = zero_page;
    rd[0x00] = rd[0x01] = NULL;
    rd[0x02] = intv.ram16;
    rd[0x03] = intv.ram16 + 0x100;
    for (int p = 0x10; p < 0x20; p++) rd[p] = exec_rom + ((p - 0x10) << 8);
    for (int p = 0x30; p < 0x3C; p++) rd[p] = NULL;
    rd[0x04] = c->page[0x04] ? c->page[0x04] : ffff_page;
    for (int p = 0x20; p < 0x30; p++) rd[p] = c->page[p] ? c->page[p] : ffff_page;
    for (int p = 0x40; p < 0x100; p++) rd[p] = c->page[p] ? c->page[p] : ffff_page;
    if (c->type == INTV_RAM)
        for (int p = 0xD0; p < 0xD8; p++) rd[p] = intv.cart_ram + ((p - 0xD0) << 8);
    if (c->type == INTV_GFACT)
        for (int p = 0x88; p < 0x90; p++) rd[p] = intv.cart_ram + ((p - 0x88) << 8);
    if (c->ecs) {
        for (int p = 0x40; p < 0x48; p++) rd[p] = intv.ecs_ram + ((p - 0x40) << 8);
        if (!c->ext) ecs_map(2), ecs_map(7), ecs_map(14), ecs_map(15);
        memset(intv.keys, 0xff, sizeof intv.keys);
        intv.ay2_porta = 0xff;                          // the reset's register 7 write: port A an input
    }

    if (c->ext) ext_power();

    // the machine: the scheduler, the CPU, the screen and the driver's timers
    sched_init();
    tm_sound = sched_timer_alloc(sound_update);         // the sound manager's, first
    sched_timer_adjust(tm_sound, SCHED_HZ(50), 0, SCHED_HZ(50));
    sched_cpu(0, CPU_CLOCK, 1, 1);
    sched_max_quantum(SCHED_HZ(60));
    sched_line(LINE_INTRM, 0, SCHED_LINE_NORMAL, 0, cp1610_set_intrm);
    cp1610_init();
    memset(&screen, 0, sizeof screen);
    screen.width = 189;
    screen.height = 240;
    screen.vis_bottom = 239;
    screen.frame = 16688918558077436LL;                 // HZ_TO_ATTOSECONDS(59.92)
    screen.scan = screen.frame / 240;
    screen.pixel = screen.frame / (240 * 189);
    screen.vblank_period = 0;                           // the whole 240 lines visible
    sched_screen_start(&screen, on_frame, on_vblank);
    tm_complete = sched_timer_alloc(interrupt_complete);
    for (int row = 0; row < BACKTAB_HEIGHT; row++) tm_btb[row] = sched_timer_alloc(btb_fill);

    // the Intellivoice: its device_start and device_reset (no stream update at time 0)
    sp0256_init(&voice, c->voice);
    voice_made = voice_taken = 0;
    intv_voice_writes = 0;

    // the reset
    stic_reset();
    memset(intv.ay, 0, 14);
    sched_reset_cpu(0);
    cp1610_reset();
    intv.reset_vector = true;
}

void intv_frame(void) {
    frame_seen = false;
    while (!frame_seen) sched_timeslice();
}
