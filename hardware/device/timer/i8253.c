#include "timer/i8253.h"
#include <string.h>

static void set_out(I8253 *p, unsigned idx, bool level) {
    I8253Channel *c = &p->ch[idx];
    if (c->out == level) return;
    c->out = level;
    if (p->out_changed) p->out_changed(p->ud, idx, level);
}

void i8253_reset(I8253 *p) {
    void (*cb)(void *, unsigned, bool) = p->out_changed;
    void *ud = p->ud;
    memset(p, 0, sizeof *p);
    p->out_changed = cb;
    p->ud = ud;
    for (int i = 0; i < 3; i++) {
        p->ch[i].rw_mode = 3;
        p->ch[i].gate = true;
        p->ch[i].out = true;
    }
}

/* Value the counting element holds for a reload, honouring mode 3's
 * halved-period counting (it decrements by two). */
static uint32_t reload_value(const I8253Channel *c) {
    return c->reload ? c->reload : 0x10000u;
}

static void count_written(I8253 *p, unsigned idx) {
    I8253Channel *c = &p->ch[idx];
    switch (c->mode) {
    case 0:                       /* restart the count, output low until TC */
        set_out(p, idx, false);
        c->load_pending = true;
        break;
    case 4:                       /* software strobe: restart */
        c->load_pending = true;
        break;
    case 2: case 3:               /* periodic: new count applies at the next
                                     reload, or now if not yet running */
        if (!c->counting) c->load_pending = true;
        break;
    default:                      /* 1, 5: wait for a gate trigger */
        break;
    }
}

void i8253_io_write(I8253 *p, uint16_t port, uint8_t val) {
    i8253_sync(p);                /* GEMU for Wii */
    if ((port & 3) == 3) {
        unsigned sel = (val >> 6) & 3;
        if (sel == 3) return;     /* read-back is an 8254 command */
        I8253Channel *c = &p->ch[sel];
        unsigned rw = (val >> 4) & 3;
        if (rw == 0) {            /* counter latch */
            if (!c->latched) {
                c->latched_value = c->count;
                c->latched = true;
            }
            return;
        }
        c->mode = (uint8_t)((val >> 1) & 7);
        if (c->mode > 5) c->mode = (uint8_t)(c->mode - 4);   /* 6,7 = 2,3 */
        c->rw_mode = (uint8_t)rw;
        c->write_msb_next = c->read_msb_next = false;
        c->latched = false;
        c->counting = c->load_pending = c->trigger = c->strobe = false;
        /* Programming a mode sets the initial output level. */
        set_out(p, sel, c->mode != 0);
        return;
    }
    unsigned idx = port & 3;
    I8253Channel *c = &p->ch[idx];
    switch (c->rw_mode) {
    case 1: c->reload = (uint16_t)((c->reload & 0xFF00) | val); break;
    case 2: c->reload = (uint16_t)((c->reload & 0x00FF) | (val << 8)); break;
    default:
        if (!c->write_msb_next) {
            c->reload = (uint16_t)((c->reload & 0xFF00) | val);
            c->write_msb_next = true;
            if (c->mode == 0) c->counting = false;   /* LSB write halts mode 0 */
            return;
        }
        c->reload = (uint16_t)((c->reload & 0x00FF) | (val << 8));
        c->write_msb_next = false;
        break;
    }
    count_written(p, idx);
}

uint8_t i8253_io_read(I8253 *p, uint16_t port) {
    i8253_sync(p);                /* GEMU for Wii */
    if ((port & 3) == 3) return 0xFF;
    I8253Channel *c = &p->ch[port & 3];
    uint16_t v = c->latched ? c->latched_value : c->count;
    uint8_t r;
    switch (c->rw_mode) {
    case 1: r = (uint8_t)v; c->latched = false; break;
    case 2: r = (uint8_t)(v >> 8); c->latched = false; break;
    default:
        if (!c->read_msb_next) {
            r = (uint8_t)v;
            c->read_msb_next = true;
        } else {
            r = (uint8_t)(v >> 8);
            c->read_msb_next = false;
            c->latched = false;
        }
        break;
    }
    return r;
}

void i8253_set_gate(I8253 *p, unsigned idx, bool level) {
    i8253_sync(p);                /* GEMU for Wii */
    I8253Channel *c = &p->ch[idx];
    if (level && !c->gate) c->trigger = true;
    c->gate = level;
    /* Modes 2 and 3 force the output high while the gate is low. */
    if (!level && (c->mode == 2 || c->mode == 3)) set_out(p, idx, true);
}

bool i8253_out(const I8253 *p, unsigned idx) {
    i8253_sync((I8253 *)p);       /* GEMU for Wii: what's owed isn't state the caller sees */
    return p->ch[idx].out;
}

/* Load the counting element from the count register; mode 3 loads an
 * even value so that it can count down by two. */
static void load(I8253Channel *c) {
    uint32_t v = reload_value(c);
    if (c->mode == 3) v &= ~1u;
    c->count = (uint16_t)v;
    c->counting = true;
}

static inline __attribute__((always_inline)) void clock_channel(I8253 *p, unsigned idx) {
    I8253Channel *c = &p->ch[idx];
    bool trigger = c->trigger;
    c->trigger = false;

    if (c->strobe) {              /* end of a mode 4/5 one-clock pulse */
        c->strobe = false;
        set_out(p, idx, true);
    }

    switch (c->mode) {
    case 0:
    case 4:
        if (c->load_pending) {
            c->load_pending = false;
            load(c);
            return;
        }
        if (!c->counting || !c->gate) return;
        c->count--;
        if (c->count == 0) {
            if (c->mode == 0) set_out(p, idx, true);
            else { set_out(p, idx, false); c->strobe = true; }
        }
        return;

    case 1:
    case 5:
        if (trigger) {            /* gate edge (re)starts the one-shot */
            load(c);
            if (c->mode == 1) set_out(p, idx, false);
            return;
        }
        if (!c->counting) return;
        c->count--;
        if (c->count == 0) {
            if (c->mode == 1) set_out(p, idx, true);
            else { set_out(p, idx, false); c->strobe = true; }
            c->counting = false;
        }
        return;

    case 2:
        if (c->load_pending || trigger) {
            c->load_pending = false;
            load(c);
            set_out(p, idx, true);
            return;
        }
        if (!c->counting || !c->gate) return;
        c->count--;
        if (c->count == 1) {
            set_out(p, idx, false);       /* low for one clock... */
        } else if (c->count == 0) {
            load(c);                      /* ...then reload, output high */
            set_out(p, idx, true);
        }
        return;

    case 3:
        if (c->load_pending || trigger) {
            c->load_pending = false;
            load(c);
            set_out(p, idx, true);
            return;
        }
        if (!c->counting || !c->gate) return;
        c->count = (uint16_t)(c->count - 2);
        if (c->count == 0) {
            set_out(p, idx, !c->out);
            load(c);
        }
        return;
    }
}

/* GEMU for Wii: the clocks a channel can take that only count - nothing
 * pending, the output not changing - so they're done in one subtraction:
 * 0 when the next clock does more than that, UINT32_MAX when its clocks
 * change nothing at all (stopped, or its gate low). */
static uint32_t quiet_clocks(const I8253Channel *c) {
    if (c->trigger || c->strobe) return 0;
    switch (c->mode) {
    case 0: case 4:
        if (c->load_pending) return 0;
        if (!c->counting || !c->gate) return UINT32_MAX;
        return (uint16_t)(c->count - 1);              /* until it reaches 0 */
    case 1: case 5:
        if (!c->counting) return UINT32_MAX;
        return (uint16_t)(c->count - 1);
    case 2:
        if (c->load_pending) return 0;
        if (!c->counting || !c->gate) return UINT32_MAX;
        return c->count >= 2 ? c->count - 2u : c->count == 0 ? 0xFFFEu : 0;   /* until 1 */
    case 3:
        if (c->load_pending) return 0;
        if (!c->counting || !c->gate) return UINT32_MAX;
        if (c->count & 1) return 0;                   /* (loads are even) */
        return (c->count ? c->count / 2u : 0x8000u) - 1;   /* until 0, by twos */
    }
    return 0;
}

/* GEMU for Wii: n clocks of one channel, the same as n clock_channel()
 * calls: the quiet stretches in one go.  The channels don't affect each
 * other within a tick, so each can run its clocks in turn; all their
 * output callbacks still happen within the one i8253_tick() call, as
 * before. */
static void run_channel(I8253 *p, unsigned idx, uint32_t n) {
    I8253Channel *c = &p->ch[idx];
    while (n) {
        uint32_t k = quiet_clocks(c);
        if (k) {
            if (k == UINT32_MAX) return;
            if (k > n) k = n;
            c->count = (uint16_t)(c->count - (c->mode == 3 ? 2 * k : k));
            n -= k;
            if (!n) return;
        }
        clock_channel(p, idx);
        n--;
    }
}

/* GEMU for Wii: n clocks of every channel.  A channel whose quiet[] covers
 * them only counts; the others run clock by clock where they must
 * (run_channel) and work their quiet[] out again. */
static void run_all(I8253 *p, uint32_t n) {
    uint32_t room = UINT32_MAX;
    for (unsigned i = 0; i < 3; i++) {
        uint32_t q = p->quiet[i];
        if (q != UINT32_MAX) {                   /* (a stopped channel stays so) */
            if (n <= q) {
                I8253Channel *c = &p->ch[i];
                c->count = (uint16_t)(c->count - (c->mode == 3 ? 2 * n : n));
                q -= n;
            } else {
                run_channel(p, i, n);
                q = quiet_clocks(&p->ch[i]);
            }
            p->quiet[i] = q;
        }
        if (p->quiet[i] < room) room = p->quiet[i];
    }
    p->room = room;
}

/* GEMU for Wii: clocks that only count are owed instead of run (the PC
 * clocks the PIT after every instruction, a few clocks at a time); the
 * owed ones run in the call that reaches a clock doing more - an output
 * change, a reload - so every output callback happens in the same call as
 * before - or when something reads or changes the PIT (i8253_sync). */
void i8253_tick(I8253 *p, uint32_t ticks) {
    if ((uint64_t)p->lazy + ticks <= p->room) {
        p->lazy += ticks;
        return;
    }
    uint32_t n = p->lazy + ticks;
    p->lazy = 0;
    run_all(p, n);
}

void i8253_sync(I8253 *p) {
    if (p->lazy) {
        uint32_t n = p->lazy;
        p->lazy = 0;
        run_all(p, n);                           /* all quiet: just counting */
    }
    /* the caller may change a channel: work everything out again */
    p->quiet[0] = p->quiet[1] = p->quiet[2] = 0;
    p->room = 0;
}
