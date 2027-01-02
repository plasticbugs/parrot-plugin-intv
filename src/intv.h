// license:BSD-3-Clause
// copyright-holders:Nathan Woods, Frank Palazzolo
//
// intv.h -- the Intellivision as MAME 0.288's intv driver runs it
// (src/mame/mattel/intv*.cpp, stic.cpp, src/devices/bus/intv): the CP1610
// at 894,886 Hz, the STIC's picture, collisions and bus timing, the
// AY-3-8914's registers and hand controllers, the EXEC and GROM, the cart
// and its memory map. The timing is lib/sched, MAME's scheduler, so the
// CPU runs the cycles MAME's does and a run matches MAME frame by frame.
#pragma once
#include <stdbool.h>
#include <stdint.h>

// ---- the picture -------------------------------------------------------------------------
// MAME draws 189 x 240: borders of 13 pixels left, 17 right and 24 lines
// top and bottom around the STIC's 160 x 96 cards, each card row two
// lines. Everything outside x 13-171, lines 24-215 is border colour, so
// the board keeps only that part: INTV_W x INTV_H at (INTV_X0, INTV_Y0).
// A pixel is the colour (0-15) with 0x10 for a card's foreground (the
// bit collisions use).
#define INTV_X0 13
#define INTV_Y0 24
#define INTV_W 160              // x 13-172 (172 is the right border's first column)
#define INTV_H 192
#define INTV_FG 0x10

typedef struct {
    uint8_t px[INTV_H][INTV_W];
    uint8_t border;             // the border's colour
    uint8_t col_delay, row_delay, left_inhibit, top_inhibit;   // the borders' size
} intv_picture_t;

// ---- the MOBs, for a caller that shows them itself -----------------------------------------
// With intv_mob_hook set, the MOBs aren't in intv_pic unless it says so.
// Each frame, with the cards drawn and the collisions done, intv_mob has
// what each MOB shows of itself: the pixels under the border or behind a
// card's foreground are cleared. The hook returns the MOBs to draw into
// the picture after all (bit n for MOB n). MOB 0 is in front.
#define INTV_MOBS 8
typedef struct {
    bool shown;
    uint8_t colour, lines;      // 8 to 128 lines
    int16_t x, y;               // of its first pixel in intv_pic.px (it can be off the edges)
    uint16_t *rows;             // bit 0 the left pixel, 16 at most
} intv_mob_t;
extern intv_mob_t intv_mob[INTV_MOBS];
extern uint8_t (*intv_mob_hook)(void);

// ---- the cart ----------------------------------------------------------------------------
// The cart's ROM in 256-word pages: page[p] is the 256 words at p << 8, or
// NULL for none (0xFFFF there, as MAME's empty cart region). Only pages
// MAME gives the cart are used: $04, $20-$2F, $40-$FF.
enum { INTV_STD, INTV_RAM, INTV_GFACT, INTV_WSMLB, INTV_ECS };

// What a large or a homebrew cart has besides flat ROM (not in MAME, so
// nothing here comes from it): a .rom file's tables or a .cfg file's
// sections (cart.c), from the public documents README.md lists.
//   the cart's memory  64K words in 256-word pages, image[]. The bus's page
//       p shows page p, or for a banked one (IA_B) the page its 2K window's
//       bank register picks: a write of b to $40+n (window $n000-$n7FF) or
//       $50+n ($n800-$nFFF) shows page b + (p & 7) at p. IA_W: writes go
//       there too, IA_N: 8 bits of them.
//   paged ROM  as the ECS flips pages: a write of $sA5y to $sFFF picks page
//       y of 16 for the 4K at $s000. A piece shows while its page is on.
//   JLP  8,000 words of RAM at $8040, a multiplier, a divider, a CRC and
//       random numbers at $9F80-$9FFF, and its flash's registers at $8023-
//       $802F. Writes to $8033 and $8034 turn it on and off.
enum { IA_R = 1, IA_W = 2, IA_N = 4, IA_B = 8 };
enum { JLP_NONE, JLP_ON, JLP_OFF,       // none; on, or off, at the reset
       JLP_ASK };                       // on when the game first writes to its RAM (a .rom file can't say)
#define JLP_ROW 96                      // a flash row's words; 8 rows are a sector, which erases at once
typedef struct {
    const uint16_t *src;
    uint8_t first, n;                   // its bus pages: first to first + n - 1, in one 4K
    uint8_t page;                       // the page it's on (0-15)
    uint8_t own;                        // (cart.c's: a page made from parts)
} intv_piece_t;
typedef struct {
    uint16_t *image[256];               // NULL: nothing there
    uint8_t attr[256];                  // IA_R ..., by bus page
    uint8_t lo[256], hi[256];           // with IA_W: the words that can be written
    bool banked;
    const intv_piece_t *piece;          // in order of their 4K; seg[s] to seg[s + 1] are $s000's
    uint16_t seg[17];
    bool paged;
    uint8_t jlp;                        // JLP_NONE ...
    uint16_t *jram;                     // 8K words: $8000-$9FFF
    uint16_t *flash;                    // flash_rows x JLP_ROW words, or NULL
    uint16_t flash_rows;
    // as it runs (intv_power sets them)
    uint8_t bank[32], page[16];
    bool jlp_on;
    uint16_t crc, seed;
    uint16_t dirty_lo, dirty_hi;        // the flash's rows changed since the caller last looked (lo > hi: none)
} intv_ext_t;

typedef struct {
    const uint16_t *page[256];
    const uint16_t *page_f0_1[16];   // WSMLB's second ROM page at $F000 (ECS bank switching)
    int type;                   // INTV_STD ...: the cart's RAM, as MAME's slot types
    // The ECS (MAME's intvecs): its ROM's 12K words (the file's three 4K
    // parts, for $2000, $7000 and $E000), or NULL for an Intellivision
    // without it. With the ECS the board is MAME's intvecs, the cart in the
    // ECS's slot.
    const uint16_t *ecs;
    // The Intellivoice: its SP0256-012's 2K ROM, or NULL for none. With it,
    // $0080-$0081 are its SPB640 (MAME's intvoice, or intvecs's speech),
    // whatever the game, as a real Intellivoice passes every cart through.
    // Without it, a game finds no Intellivoice there and talks to nobody,
    // but for the ECS, whose status port reads as ready (as now: speech
    // goes nowhere).
    const uint8_t *voice;
    // A cart with more than flat ROM, or NULL: then the map is ext's, and
    // page[], page_f0_1[] and type aren't used.
    intv_ext_t *ext;
} intv_cart_t;

// ---- the board ---------------------------------------------------------------------------
typedef struct {
    uint8_t ram8[256];          // $0100-$01EF, 8 bits wide
    uint16_t ram16[0x200];      // $0200-$035F, and 0 to $03FF (unmapped, read as 0)
    uint16_t cart_ram[0x800];   // a cart's RAM ($D000 or $8800), 8 bits wide
    uint8_t ay[16];             // the AY-3-8914's registers, in the AY-3-8910's order
    uint32_t env_restarts;      // writes to its envelope shape (register 13)
    uint8_t ay_latch;           // the register the last access picked
    bool ay_active;
    uint8_t ctrl[2];            // what the hand controllers read: [0] port A (right), [1] port B (left); 0xFF none pressed
    bool bus_copy_mode;
    uint8_t backtab_row;
    bool reset_vector;          // m_maincpu_reset: the next IAB read is the reset vector
    uint32_t frames;            // VBLANKs so far
    // the ECS
    uint16_t ecs_ram[0x800];    // $4000-$47FF, 8 bits wide
    uint8_t ay2[16];            // its AY-3-8914, as ay[]
    uint32_t env2_restarts;
    uint8_t ay2_porta;          // port A's output: the keyboard's columns (0xFF none)
    uint8_t ay2_enable;         // register 7 as last acted on
    uint8_t ecs_bank[16];       // the pages at $2000, $7000, $E000, $F000 (MAME's m_bank_base)
    uint8_t keys[8];            // the ECS keyboard's rows (MAME's ROW.0-6), bits low = pressed
} intv_t;

extern intv_t intv;
extern intv_picture_t intv_pic;        // the picture the last VBLANK drew

// power on: the EXEC (4K words, big-endian in the file) and GROM (2K)
// images, and the cart (its pages must stay)
void intv_power(const uint8_t *exec, const uint8_t *grom, const intv_cart_t *cart);
// Runs to the next VBLANK's start, then through its interrupt: the STIC
// has drawn intv_pic. Before the interrupt, hook() (if set) sees the board
// as MAME's frame_done does, with intv_pic still the last frame's.
void intv_frame(void);
extern void (*intv_frame_hook)(void);

// the STIC's state, for a compare with MAME
typedef struct {
    int regs[0x33];
    uint8_t gram[512];
    int handshake, color_stack_mode;
} intv_stic_dump_t;
void intv_stic_dump(intv_stic_dump_t *d);
uint16_t intv_peek(uint16_t addr);     // a CPU read without its side effects (none here but the GMR)

// ---- the Intellivoice ----------------------------------------------------------------------
// Its SP0256 makes INTV_VOICE_RATE samples a second (MAME's 3.12 MHz / 336,
// as its stream has it), made as MAME makes them: up to the CPU's time
// before each access to $0080-$0081 (lib/sp0256's README), and up to the
// board's time at intv_voice_take(). Each is MAME's int16 (put_int's, so
// x / 32768 is MAME's float before the speaker).
#define INTV_VOICE_RATE 9285
// The samples made since the last take, up to the board's time now, into
// out (up to max; any more wait for the next take). Returns how many.
int intv_voice_take(int16_t *out, int max);
// samples taken so far (from power on)
uint64_t intv_voice_taken(void);
// Runs the board (its timeslices, as intv_frame does) until the voice has
// made n samples from power on: a span of time, not a frame, for lists
// that play its samples at their own rate.
void intv_run_voice(uint64_t n);
// Writes to $0080-$0081 so far (the game talking to it)
extern uint32_t intv_voice_writes;
// The SP0256 is standing by (its SBY line): done talking, nothing waiting
bool intv_voice_idle(void);

// the hand controller's lines for its parts, as MAME's handctrl.cpp reads them
uint8_t intv_ctrl_code(uint16_t keypad, uint16_t disc);
// keypad bits: 0x8000 "1" .. 0x0080 "9", 0x0040 clear, 0x0020 "0",
// 0x0010 enter, 0x0008 top buttons, 0x0004 lower left, 0x0002 lower right
// disc bits: 16 directions, 0x8000 up, then clockwise to 0x0001 up-up-left
