/* FDVRX.BIN: FreeDV 700D / 700E / 1600 receiver and transmitter for the BI1BIF
 * IC-705 DV module slot. Loaded by the FD8+ firmware for DV modes 4..
 * (4,5,6 = 700D,700E,1600, then cycling). The image starts with the word
 * "AFDV", which the firmware checks before running it.
 *
 * Same ABI as DMRRX.BIN (entry stubs in entry.S):
 *   switch(mode)       mode change requested from the UI (worker thread)
 *   input(pcm,gen,tag) 36 samples of 48 kHz receive audio (recorder slot, DMA IRQ)
 *   work()             worker thread: all DSP
 *   status(&st)        fill the UI status block
 *   pull6(out)         speaker DMA: up to six 8 kHz speech samples
 * Firmware-owned words at fixed image offsets (see link.ld):
 *   fdv_mode      +0x293C0  written by the station before the worker starts
 *   frequency     +0x2C6A8  tune generation of the latest decoded input
 *   produced      +0x2EED8  speech samples published (playback gate)
 *
 * Transmit needs no code in the firmware: on its first work() call the module
 * redirects four pointers of the running J140 FD firmware to itself
 * (hooks_install) and puts them back when the station frees the module
 * (fdv_unload). On any other firmware the pointers do not match and the module
 * stays a receiver.
 */
#include <stdint.h>
#include <string.h>
#include <stdlib.h>
#include <math.h>
#include "freedv_api.h"
#include "reliable_text.h"

void fdv_heap_init(void);
unsigned fdv_heap_peak(void);

/* ---- firmware-visible words ---- */
__attribute__((section(".v_mode"))) volatile unsigned fdv_mode;
__attribute__((section(".v_tune"))) volatile unsigned frequency;
__attribute__((section(".v_prod"))) volatile uint32_t produced;

struct ui_status {
    uint32_t enabled, phase, color_code, source_id, talkgroup;
    uint32_t sample_blocks, varying_blocks;
    uint32_t decoded_samples, playback_samples;
    char row[48];
};
enum { ST_SEARCH, ST_SYNC, ST_GROUP, ST_END, ST_SD_ERROR, ST_RESOURCE_ERROR };

/* ---- the radio (J140 AL6-based FD firmware) ---- */
#if defined(FDV_HOSTTEST) || defined(FDV_SIM32)
/* test bench: the radio is a handful of variables */
uint8_t t_keyed, t_dsp_tx, t_slot_idx, t_ui_flags;
unsigned fdv_test_mic;          /* bench: 1..3 = take the microphone from stream A,B,C */
int16_t t_mod[36], t_tap_a[36], t_tap_b[36], t_tap_c[36];
char t_mycall[8] = {'T','E','S','T','1','A',' ',' '};
uint32_t t_ticks;
#define KEYED()     (t_keyed)
#define DSP_TX()    (t_dsp_tx)
#define SLOT_IDX()  (t_slot_idx)
#define MODBUF      (t_mod)
#define TAP_A       (t_tap_a)
#define TAP_B       (t_tap_b)
#define TAP_C       (t_tap_c)
#define MYCALL      (t_mycall)
#define TICKS       (t_ticks)
#else
#define U8(a)  (*(volatile uint8_t *)(a))
#define U32(a) (*(volatile uint32_t *)(a))
/* any transmit request or transmission (the flags the DV station checks, plus MIC PTT) */
#define KEYED()     (U8(0x203e1e6b) || U32(0x203809ac) || U32(0x203809b0) || (U8(0x203806f4) & 0xa0) || (U8(0x203809a1) & 0x10))
#define DSP_TX()    (U8(0x203809a1) & 0x10)
#define SLOT_IDX()  (U8(0x204016e2))                            /* write index of the stream-A queue */
#define MODBUF      ((int16_t *)0x20401c14)                     /* 36 samples of modulation, 48 kHz */
/* The three audio streams the DSP sends to the CPU, 36 samples at 48 kHz each,
   refreshed once per block by the receive DMA handlers (0x200ffc70, 0x200fff4c):
   A = first stream left (what the station feeds us in receive), B = first stream
   right (QSO recorder and its level meter), C = second stream left (audio scope). */
#define TAP_A       ((const int16_t *)0x20401b6c)
#define TAP_B       ((const int16_t *)0x20401bb4)
#define TAP_C       ((const int16_t *)0x20401d34)
#define MYCALL      ((const volatile char *)0x203e2499)         /* D-STAR MY CALL SIGN, 8 characters */
#define TICKS       U32(0x20381e08)                             /* 1 ms */
#endif

/* Shared vocoder / FDMDV scratch (see codec2.c, fdmdv.c, quantise.c): one codec at a time. */
unsigned char fdv_scratch[11344] __attribute__((aligned(8)));
int fdv_tx_role;                 /* read by codec2_create(): build the encoder parts */

/* ---- input FIFO (interrupt producers, worker consumer) ---- */
enum { BLOCKS = 128, SAMPLES = 36, MIC_TAG = 0xffffffffu };
static struct block { unsigned hz, seq; int16_t pcm[SAMPLES]; } fifo[BLOCKS];
static unsigned written, read_count, expected;

/* ---- 8 kHz queue: decoded speech in receive, modem samples in transmit ---- */
enum { PCM_CAPACITY = 2048, TX_LEAD = 720 };
static int16_t queue[PCM_CAPACITY];
static uint32_t consumed;
static uint32_t tx_put, tx_got;  /* transmit use of the same queue */

/* ---- codec state ---- */
enum { ROLE_RX, ROLE_TX, ROLE_NONE };
static struct freedv *fdv;
static reliable_text_t rtext;
static unsigned open_mode, open_failed, open_want = ROLE_NONE;
static volatile unsigned open_role = ROLE_NONE;   /* read by the interrupt handlers */
static int sync_now, snr_db;
static unsigned frames_ok;
static char callsign[16], text_line[24];
static unsigned text_len;

/* 48 kHz -> 8 kHz: 6:1 FIR, 72 taps, passband 0..3.2 kHz. Integer, and the
   history is kept twice so the 72 products run over one straight array. */
enum { TAPS = 72, DECIM = 6 };
static int16_t hist[2 * TAPS];
static unsigned hist_pos, phase6;
#include "fdv_fir_q15.h"   /* static const int16_t fir_q15[TAPS] */

static float level_acc;          /* input level meter (8 kHz, dBFS) */
static unsigned level_n;
static int level_db = -99;
static int16_t *demod;           /* RX: modem input.  TX: modem output of one frame */
static int16_t *speech;          /* RX: decoded speech. TX: microphone speech of one frame */
static int demod_have, demod_max;

/* ---- transmit ---- */
static unsigned hooks_tried;
static volatile unsigned hooks_live, foreign_tx;
static unsigned tx_hold, tx_have, tx_frames;
static int n_speech, n_modem;
static char my_call[9];
static unsigned my_len, txt_pos;
/* interrupt side */
static volatile unsigned tx_irq_tick, tx_underruns, fifo_drops;
static volatile unsigned mic_sel;       /* 0 nothing yet, 1..3 = stream A,B,C, 4 = silence */
static volatile unsigned mod_calls;
static int16_t up_hist[24];             /* kept twice: 12 straight samples for every tap set */
static unsigned up_pos;
static const int16_t silence[SAMPLES];
/* Third transmit build: one experiment per transmission, to learn how the DSP
   can be made to hand the microphone to the CPU. The firmware's routing function
   (0x20060c74) turns the modulation setting into a bit mask of inputs (1 = MIC,
   2 = CPU 8 kHz, 4 = USB, 8 = CPU 48 kHz) through a table lookup that our source
   hook sits on, so the hook can ask for any mask by pointing the lookup at a
   byte of ours. Two instructions of that function can be changed for a test. */
/* Fifth series (Q1, Q2): quiet microphone. The microphone and our input are mixed
   for the transmitter and the CPU gets the mix (streams A, B). If the microphone is
   made much quieter than our signal, it disappears in our signal on the air, and
   the module can subtract its own, exactly known, signal from the mix to get the
   voice back. These tests transmit a known noise signal instead of the modem
   (pn_next(), reproducible offline) so that the QSO recorder's file shows how
   well that subtraction can work.
   Q1: MIC + CPU, input gain = the radio's MIC GAIN (the CPU branch no longer forces 255)
   Q2: MIC + CPU, stock (gain 255), as T2 before */
struct test { uint8_t mask, keep_mic_gain; };
static const struct test tests[2] = {
    { 0x09, 1 },
    { 0x09, 0 },
};
static uint32_t pn_state;
static int16_t pn_next(void) {                  /* 16-bit Galois LFSR, taps 0xB400 */
    unsigned x = pn_state;
    x = (x >> 1) ^ (-(x & 1u) & 0xB400u);
    pn_state = x;
    return (int16_t)(((int)((x >> 4) & 0xfff) - 2048) * 4);
}
static int cur_db[3], max_db[3], min_db[3];
static unsigned test_n, test_done, test_skip, patched;
uint8_t fdv_src_mask = 0x09;                    /* = tests[test_n].mask; read by the routing function */
static volatile unsigned modem_on;              /* 0 for the first 3 s of a transmission */
static int quiet_db[3], mod_db[3];              /* loudest while silent, quietest with the modem on */
static unsigned lvl_acc[3], lvl_n, tx_started, tx_t0, tx_el;
static unsigned tx_opens, enc_max, gap_max, last_work, diag_valid, diag_tick;
static unsigned busy_ms, busy_since, cpu_pct, row_tick, name_word, name_pokes, name_poke_tick, name_for;
static int n_codec, spf;                        /* OFDM modes: codec frames per modem frame, samples each */
static char row_cache[48];
#include "fdv_fir_q14.h"   /* static const int16_t fir_q14[72]: the decimation filter, x6, Q14 */

void fdv_work(void);
static void test_begin(void);
static void test_restore(void);
/* freedv_api.c, FDVRX additions: freedv_tx() for the OFDM modes in pieces */
int fdv_tx_codec_frames(struct freedv *f);
void fdv_tx_codec_frame(struct freedv *f, int j, short speech_in[]);
void fdv_tx_modem(struct freedv *f, short mod_out[]);
static void queue_reset(void) {
    __atomic_store_n(&consumed, __atomic_load_n(&produced, __ATOMIC_RELAXED), __ATOMIC_RELEASE);
}
static void publish(const int16_t *pcm, int n) {
    uint32_t start = __atomic_load_n(&produced, __ATOMIC_RELAXED);
    if (start - __atomic_load_n(&consumed, __ATOMIC_ACQUIRE) > (uint32_t)(PCM_CAPACITY - n)) return;
    for (int i = 0; i < n; ++i) queue[(start + i) & (PCM_CAPACITY - 1)] = pcm[i];
    __atomic_store_n(&produced, start + n, __ATOMIC_RELEASE);
}
static unsigned tx_room(void) {
    return PCM_CAPACITY - (tx_put - __atomic_load_n(&tx_got, __ATOMIC_ACQUIRE));
}
static void tx_publish(const int16_t *pcm, int n, int gain_q4) {
    uint32_t start = tx_put;
    for (int i = 0; i < n; ++i) {
        int v = pcm ? pcm[i] * gain_q4 / 16 : 0;
        /* 13000 is the peak the firmware's own FT8 sends; FreeDV 1600 has rare higher peaks */
        queue[(start + i) & (PCM_CAPACITY - 1)] = (int16_t)(v > 13000 ? 13000 : v < -13000 ? -13000 : v);
    }
    __atomic_store_n(&tx_put, start + n, __ATOMIC_RELEASE);
}

/* Interrupt context: integer only. */
__attribute__((noinline)) static void fifo_push(const int16_t *pcm, unsigned hz, unsigned seq) {
    unsigned w = __atomic_load_n(&written, __ATOMIC_RELAXED);
    if (w - __atomic_load_n(&read_count, __ATOMIC_ACQUIRE) >= BLOCKS) { ++fifo_drops; return; }
    struct block *b = &fifo[w & (BLOCKS - 1)];
    for (unsigned i = 0; i < SAMPLES; ++i) b->pcm[i] = pcm[i];
    b->hz = hz; b->seq = seq;
    __atomic_store_n(&written, w + 1, __ATOMIC_RELEASE);
}

/* ---- received text ---- */
static void on_txt(void *state, char c) {
    (void)state;
    /* FreeDV 1600 plain varicode text: keep the last line, CR ends it. */
    if (c == '\r' || c == '\n') {
        if (text_len) { memcpy(callsign, text_line, text_len < 15 ? text_len : 15); callsign[text_len < 15 ? text_len : 15] = 0; }
        text_len = 0;
        return;
    }
    if (c < 32 || c > 126) return;
    if (text_len < sizeof text_line - 1) text_line[text_len++] = c;
    else { memmove(text_line, text_line + 1, sizeof text_line - 2); text_line[sizeof text_line - 2] = c; }
}
static void on_rtext(reliable_text_t rt, const char *txt, int len, void *state) {
    (void)state;
    unsigned n = len < 15 ? (unsigned)len : 15u, k = 0;
    for (unsigned i = 0; i < n; ++i) if (txt[i] >= 32 && txt[i] <= 126) callsign[k++] = txt[i];
    callsign[k] = 0;
    reliable_text_reset(rt);
}
/* ---- transmitted text ---- */
/* FreeDV 1600: plain text, the callsign and a carriage return, repeated. */
static char tx_txt(void *state) {
    (void)state;
    if (txt_pos >= my_len) { txt_pos = 0; return '\r'; }
    return my_call[txt_pos++];
}
/* MY CALL SIGN of the radio's D-STAR settings, up to the first blank. */
static void read_my_call(void) {
    my_len = 0;
    for (unsigned i = 0; i < 8; ++i) {
        char c = MYCALL[i];
        if (c >= 'a' && c <= 'z') c -= 32;
        if (c == ' ' || !c) break;
        if (!((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '/')) { my_len = 0; break; }
        my_call[my_len++] = c;
    }
    my_call[my_len] = 0;
}
/* FreeDV 700D/700E "reliable text" carries letters and digits only (its code
   for '/' reads back as '0' in every receiver), so W1ABC/P is sent as W1ABC
   and DL/W1ABC as W1ABC: the longest part between the strokes. */
static unsigned rt_start, rt_len;
static void pick_reliable_call(void) {
    unsigned start = 0;
    rt_start = rt_len = 0;
    for (unsigned i = 0; i <= my_len; ++i)
        if (i == my_len || my_call[i] == '/') {
            if (i - start > rt_len) { rt_start = start; rt_len = i - start; }
            start = i + 1;
        }
}

/* The DV key keeps counting up while FreeDV runs: 4,5,6 = 700D,700E,1600, 7 = 700D ... */
static unsigned fdv_sub(unsigned m) { return m >= 4 ? (m - 4) % 3 : 0; }
static int fdv_mode_id(unsigned m) {
    static const int ids[3] = { FREEDV_MODE_700D, FREEDV_MODE_700E, FREEDV_MODE_1600 };
    return ids[fdv_sub(m)];
}

static void close_codec(void) {
    /* Everything lives in our private arena: dropping the arena frees it all. */
    fdv = 0; rtext = 0; demod = speech = 0;
    fdv_heap_init();
}

/* One codec at a time: the receiver and the transmitter do not fit together. */
static void open_codec(unsigned m, unsigned role) {
    __atomic_store_n(&open_role, (unsigned)ROLE_NONE, __ATOMIC_RELEASE);   /* park both interrupt paths */
    queue_reset();
    __atomic_store_n(&tx_got, tx_put, __ATOMIC_RELEASE);
    close_codec();
    open_mode = m; open_want = role; open_failed = 0;
    demod_have = 0; sync_now = 0; snr_db = 0; frames_ok = 0;
    text_len = 0; tx_have = 0; tx_frames = 0; txt_pos = 0;
    level_acc = 0; level_n = 0; level_db = -99;
    if (role == ROLE_RX) callsign[0] = 0;
    memset(hist, 0, sizeof hist); hist_pos = phase6 = 0;
    if (role == ROLE_TX) {
        ++tx_opens;
        pn_state = 0xACE1u;
        for (unsigned k = 0; k < 3; ++k) { cur_db[k] = -99; max_db[k] = -99; min_db[k] = 99; }
        mic_sel = 0; modem_on = 0; mod_calls = 0; tx_underruns = 0; fifo_drops = 0;
        enc_max = gap_max = 0; last_work = 0; tx_started = 0; tx_t0 = tx_el = 0; lvl_n = 0;
        for (unsigned k = 0; k < 3; ++k) { quiet_db[k] = -99; mod_db[k] = 99; lvl_acc[k] = 0; }
        diag_valid = 1;
        test_begin();
    }
    fdv_tx_role = role == ROLE_TX;
    int id = fdv_mode_id(m);
    fdv = freedv_open(id);
    if (!fdv) { open_failed = 1; return; }
#ifdef FDV_HOSTTEST
    { extern int fdv_test_frames; if (fdv_test_frames) freedv_set_test_frames(fdv, 1); }
#endif
    if (role == ROLE_TX) { read_my_call(); txt_pos = my_len; }   /* 1600: start with a line end */
    if (id == FREEDV_MODE_1600) freedv_set_callback_txt(fdv, on_txt, role == ROLE_TX ? tx_txt : 0, 0);
    else {
        if (role == ROLE_TX) pick_reliable_call();
        if (role == ROLE_RX || rt_len) {     /* a transmitter without a callsign sends no text */
            rtext = reliable_text_create();
            if (rtext && role == ROLE_TX) reliable_text_set_string(rtext, my_call + rt_start, (int)rt_len);
            if (rtext) reliable_text_use_with_freedv(rtext, fdv, on_rtext, 0);
        }
    }
    if (role == ROLE_RX) freedv_set_squelch_en(fdv, 1);
    else if (id != FREEDV_MODE_1600) {
        /* Clipper on, its band-pass filter off: the filter is a fifth of the encoder's
           work and the radio's own SSB filter limits the band anyway. */
        freedv_set_clip(fdv, 1); freedv_set_tx_bpf(fdv, 0);
    }
    n_codec = role == ROLE_TX ? fdv_tx_codec_frames(fdv) : 0;
    n_speech = freedv_get_n_speech_samples(fdv);
    spf = n_codec ? n_speech / n_codec : 0;
    n_modem = freedv_get_n_nom_modem_samples(fdv);
    demod_max = freedv_get_n_max_modem_samples(fdv);
    demod = malloc(sizeof(int16_t) * demod_max);
    speech = malloc(sizeof(int16_t) * freedv_get_n_max_speech_samples(fdv));
    if (!demod || !speech || n_modem > demod_max || n_modem + TX_LEAD > PCM_CAPACITY) { fdv = 0; open_failed = 1; return; }
    __atomic_store_n(&open_role, role, __ATOMIC_RELEASE);
}

void fdv_switch(unsigned mode) {
    __atomic_store_n(&read_count, __atomic_load_n(&written, __ATOMIC_ACQUIRE), __ATOMIC_RELEASE);
    queue_reset();
    expected = frequency = 0;
    fdv_mode = mode;
    open_mode = 0;          /* reopen lazily in work() */
    open_failed = 0;
}

/* Receive audio from the station (DMA interrupt). */
void fdv_input(const int16_t *pcm, unsigned hz, unsigned seq) {
    fifo_push(pcm, hz == MIC_TAG ? 0 : hz, seq);
}

static void run_modem(void) {
    for (;;) {
        int nin = freedv_nin(fdv);
        if (demod_have < nin) return;
        int nout = freedv_rx(fdv, speech, demod);
        demod_have -= nin;
        if (demod_have) memmove(demod, demod + nin, sizeof(int16_t) * demod_have);
        float snr = 0; int sync = 0;
        freedv_get_modem_stats(fdv, &sync, &snr);
        sync_now = sync;
        snr_db = (int)(snr + (snr < 0 ? -0.5f : 0.5f));
        if (sync && nout > 0) { publish(speech, nout); ++frames_ok; }
    }
}

static void timed(unsigned t0) { unsigned took = TICKS - t0; if (took > enc_max) enc_max = took; }
/* One more microphone sample. In the OFDM modes each 40 ms codec frame is encoded
   as soon as it is complete, so the work is spread over the modem frame. */
static void tx_sample(int v) {
    if (tx_have >= (unsigned)n_speech) return;
    speech[tx_have++] = (int16_t)v;
    if (spf && tx_have % (unsigned)spf == 0) {
        unsigned t0 = TICKS;
        fdv_tx_codec_frame(fdv, (int)(tx_have / (unsigned)spf) - 1, speech + tx_have - spf);
        timed(t0);
    }
}
/* A full frame of speech -> one frame of modem samples in the queue. */
static void run_encoder(void) {
    if (tx_have < (unsigned)n_speech || tx_room() < (unsigned)(n_modem + (tx_frames ? 0 : TX_LEAD))) return;
    unsigned t0 = TICKS;
    for (int i = 0; i < n_modem; ++i) demod[i] = pn_next();   /* known noise instead of the modem (Q tests) */
    timed(t0);
    /* The first frame goes out behind 90 ms of silence: from then on the queue
       holds that much reserve, because microphone and modulator share a clock. */
    if (!tx_frames) tx_publish(0, TX_LEAD, 0);
    /* 1600: x0.75. OFDM without the output filter has sharper peaks: a little less. */
    tx_publish(demod, n_modem, n_codec ? 11 : 12);
    tx_have = 0;
    ++tx_frames;
}

/* ---- hooks into the running firmware (transmit) ---- */
#if defined(FDV_HOSTTEST) || defined(FDV_SIM32)
static void hooks_install(void) { hooks_live = 1; }
static void test_begin(void) { test_skip = 0; }
static void test_restore(void) {}
#else
#define L_GUARD 0x20369210u   /* TX guard: address of the "DV receive active" byte */
#define L_SRC   0x2037ab84u   /* veneer literal: modulation source hook (FT8 in the chain) */
#define L_MOD   0x2037ab8cu   /* veneer literal: modulation block hook */
#define L_FREE  0x20368758u   /* DV worker: radio_free() it releases this module with */
#define V_GUARD 0x203690f8u
#define V_SRC   0x2037e9adu
#define V_MOD   0x20369bf9u
#define V_FREE  0x20127a78u
unsigned fdv_tx_source(unsigned configured);
unsigned fdv_tx_mod_block(void);
void fdv_unload(void *block);
#define ROUTE_TABLE 0x202e0451u   /* routing function: mask = table[setting]; our hook returns the "setting" */
#define P_GAIN 0x20060f5cu        /* routing function, CPU-48k bit: mov r4,#255 (overrides MIC GAIN) */
#define W_GAIN 0xe3a040ffu
#define W_NOP  0xe1a00000u
/* Is this address writable for the privileged worker? Read the translation table. */
static int code_writable(uint32_t addr) {
    uint32_t ttbr;
    __asm__ volatile("mrc p15, 0, %0, c2, c0, 0" : "=r"(ttbr));
    uint32_t l1 = ttbr & ~0x3fffu;
    if (l1 < 0x20000000u || l1 >= 0x20a00000u) return 0;
    uint32_t d = U32(l1 + 4 * (addr >> 20)), ap;
    if ((d & 3) == 2) ap = ((d >> 10) & 3) | ((d >> 15) & 1) << 2;
    else if ((d & 3) == 1) {
        uint32_t l2 = d & ~0x3ffu;
        if (l2 < 0x20000000u || l2 >= 0x20a00000u) return 0;
        uint32_t e = U32(l2 + 4 * ((addr >> 12) & 0xff));
        if (!(e & 2)) return 0;
        ap = ((e >> 4) & 3) | ((e >> 9) & 1) << 2;
    } else return 0;
    return ap == 1 || ap == 3;
}
static void poke_code(uint32_t addr, uint32_t word) {
    U32(addr) = word;
    __asm__ volatile("mcr p15, 0, %0, c7, c11, 1\n dsb\n mcr p15, 0, %0, c7, c5, 1\n mcr p15, 0, %0, c7, c5, 6\n dsb\n isb"
                     : : "r"(addr) : "memory");
}
static void test_restore(void) {
    if (!patched) return;
    poke_code(P_GAIN, W_GAIN);
    patched = 0;
}
static void test_begin(void) {
    const struct test *t = &tests[test_n];
    test_skip = 0;
    if (t->keep_mic_gain) {
        if (U32(P_GAIN) != W_GAIN || !code_writable(P_GAIN)) { test_skip = 1; return; }
        patched = 1;
        poke_code(P_GAIN, W_NOP);
    }
}
/* Receive-only release: the transmitter is left alone, so the firmware's DV
   guard keeps PTT blocked while FreeDV runs, as for DMR. The firmware check
   only decides whether the mode button may be asked to redraw. */
static unsigned fw_ok;
static void hooks_install(void) {
#ifdef E140
    /* E140 (American/European radio): receive-only, so only the DV-guard fingerprint is
       checked (resident DV region; verified from E140 AL6's own literal pools). */
    if (U32(0x20369780u) != 0x20369668u || U32(0x20368cb8u) != 0x20127b5cu ||
        U32(0x20369730u) != 0xe59f0048u) return;
#else
    if (U32(L_GUARD) != V_GUARD || U32(L_SRC) != V_SRC || U32(L_MOD) != V_MOD || U32(L_FREE) != V_FREE ||
        U32(0x203691c0) != 0xe59f0048u || U32(0x2037ab6c) != 0xe59fc010u || U32(0x2037ab7c) != 0xe59fc008u) return;
#endif
    fw_ok = 1;
}
/* Called by the DV worker in place of radio_free() when the module is released. */
void fdv_unload(void *block) {
    test_restore();
    if (hooks_live) {
        U32(L_GUARD) = V_GUARD;
        U32(L_SRC) = V_SRC;
        U32(L_MOD) = V_MOD;
        U32(L_FREE) = V_FREE;
        hooks_live = 0;
    }
    __attribute__((musttail)) return ((void (*)(void *))V_FREE)(block);
}
/* Modulation source. The firmware reads its input mask at ROUTE_TABLE + the value
   returned here (3 = the CPU-supplied input FT8 and APRS use); while we are keyed
   it is pointed at our own mask byte. */
unsigned fdv_tx_source(unsigned configured) {
    unsigned stock = ((unsigned (*)(unsigned))V_SRC)(configured);
    if (stock == 3 && configured != 3) { foreign_tx = 1; return 3; }   /* FT8 is sending */
    foreign_tx = 0;
    return hooks_live && KEYED() ? (unsigned)(uintptr_t)&fdv_src_mask - ROUTE_TABLE : stock;
}
#endif

/* Called from the 48 kHz audio interrupt for every 36-sample block while the
   CPU-supplied modulation source is selected. Integer arithmetic only. */
unsigned fdv_tx_mod_block(void) {
#if !(defined(FDV_HOSTTEST) || defined(FDV_SIM32))
    if (!hooks_live || foreign_tx) return ((unsigned (*)(void))V_MOD)();
#endif
    int16_t *out = MODBUF;
    unsigned role = __atomic_load_n(&open_role, __ATOMIC_ACQUIRE);
    if (role == ROLE_TX) {
        static const int16_t *const tap[3] = { TAP_A, TAP_B, TAP_C };
        ++mod_calls;
        /* microphone: exactly one block per modulation block, so supply and demand cannot drift */
        unsigned sel = mic_sel;
        if (sel) fifo_push(sel <= 3 ? tap[sel - 1] : silence, MIC_TAG, 0);
    }
    /* modem samples: 8 kHz queue -> 48 kHz, 12 taps per output sample */
    uint32_t start = __atomic_load_n(&tx_got, __ATOMIC_RELAXED);
    uint32_t count = __atomic_load_n(&tx_put, __ATOMIC_ACQUIRE) - start;
    if (role == ROLE_TX && modem_on && DSP_TX() && count >= 6) {
        for (unsigned n = 0; n < 6; ++n) {
            up_hist[up_pos] = up_hist[up_pos + 12] = queue[(start + n) & (PCM_CAPACITY - 1)];
            if (++up_pos == 12) up_pos = 0;
            const int16_t *x = up_hist + up_pos;            /* oldest first, x[11] is the newest */
            for (unsigned p = 0; p < 6; ++p) {
                const int16_t *c = fir_q14 + p;
                int acc = 0;
                for (unsigned t = 0; t < 12; ++t) acc += c[6 * t] * x[11 - t];
                acc >>= 14;
                out[6 * n + p] = (int16_t)(acc > 32767 ? 32767 : acc < -32768 ? -32768 : acc);
            }
        }
        __atomic_store_n(&tx_got, start + 6, __ATOMIC_RELEASE);
    } else {
        for (unsigned i = 0; i < SAMPLES; ++i) out[i] = 0;
        if (role == ROLE_TX && DSP_TX() && tx_frames) ++tx_underruns;
    }
    tx_irq_tick = TICKS;
    return 4;   /* the gain index the firmware's own FT8 and APRS return */
}

/* Transmit housekeeping in the worker: the levels of the three streams (a block
   of each is looked at on every call, 32 calls make one reading) and the
   timetable of the experiment: 3 s without modem signal, then the modem. */
static void tx_service(unsigned now) {
    static const int16_t *const tap[3] = { TAP_A, TAP_B, TAP_C };
    if (!tx_started) { if (!DSP_TX()) return; tx_started = 1; tx_t0 = now; }
    tx_el = now - tx_t0;
    for (unsigned k = 0; k < 3; ++k) {
        const int16_t *x = tap[k];
        unsigned e = 0;
        for (unsigned i = 0; i < SAMPLES; ++i) { int v = x[i]; e += (unsigned)(v * v) >> 10; }
        lvl_acc[k] += e;
    }
    if (++lvl_n == 32) {
        for (unsigned k = 0; k < 3; ++k) {
            unsigned a = lvl_acc[k];
            int db = a ? (int)(10.0f * log10f((float)a * (1024.0f / (32.0f * 36.0f) / (32768.0f * 32768.0f))) - 0.5f) : -99;
            cur_db[k] = db;
            if (tx_el >= 500) { if (db > max_db[k]) max_db[k] = db; if (db < min_db[k]) min_db[k] = db; }
            lvl_acc[k] = 0;
        }
        lvl_n = 0;
    }
    if (!modem_on) {
        mic_sel = 4;                    /* no microphone yet: silence and the callsign */
#if defined(FDV_HOSTTEST) || defined(FDV_SIM32)
        if (fdv_test_mic) mic_sel = fdv_test_mic;
#endif
        modem_on = 1;
    }
}

void fdv_work(void) {
    if (!hooks_tried) { hooks_tried = 1; hooks_install(); }
    /* A new mode: return once so that status() can put the new name on the mode
       button before the codec is opened, which takes a while. */
    if (open_mode != fdv_mode && name_for != fdv_mode) { name_for = fdv_mode; return; }
    unsigned now = TICKS;
    unsigned keyed = hooks_live && !foreign_tx && KEYED();
    if (keyed) tx_hold = now;
    /* stay a transmitter for 60 ms after the key is released */
    unsigned want = keyed || (open_want == ROLE_TX && now - tx_hold < 60) ? ROLE_TX : ROLE_RX;
    if (open_mode != fdv_mode || open_want != want || (!fdv && !open_failed)) {
        if (open_want == ROLE_TX && want == ROLE_RX) {
            diag_tick = now;                    /* keep the report on screen */
            test_restore();
            test_done = test_n;
            test_n = (test_n + 1) % (sizeof tests / sizeof tests[0]);
            fdv_src_mask = tests[test_n].mask;  /* in place before the next key-down */
        }
        open_codec(fdv_mode, want);
        now = TICKS;
    }
    unsigned role = open_role;
    if (role == ROLE_TX) {
        if (last_work && now - last_work > gap_max) gap_max = now - last_work;
        last_work = now;
        tx_service(now);
    }
    unsigned r = __atomic_load_n(&read_count, __ATOMIC_RELAXED);
    unsigned limit = __atomic_load_n(&written, __ATOMIC_ACQUIRE);
    while (r != limit) {
        const struct block *b = &fifo[r & (BLOCKS - 1)];
        int mic = b->hz == MIC_TAG;
        if (!mic) {
            if (b->hz != frequency) {          /* retuned: restart the speech stream */
                if (role == ROLE_RX) queue_reset();
                frequency = b->hz;
            }
            expected = b->seq + 1;
        }
        if (fdv && ((role == ROLE_TX && mic) || (role == ROLE_RX && !mic))) {
            for (unsigned i = 0; i < SAMPLES; ++i) {
                hist[hist_pos] = hist[hist_pos + TAPS] = b->pcm[i];
                if (++hist_pos == TAPS) hist_pos = 0;
                if (++phase6 == DECIM) {
                    phase6 = 0;
                    const int16_t *x = hist + hist_pos;     /* oldest first */
                    int acc = 16384;
                    for (unsigned t = 0; t < TAPS; ++t) acc += fir_q15[t] * x[t];
                    int v = acc >> 15;
                    if (v > 32767) v = 32767; else if (v < -32768) v = -32768;
                    level_acc += (float)v * (float)v;
                    if (++level_n == 4000) {
                        float ms = level_acc / 4000.0f / (32768.0f * 32768.0f);
                        level_db = ms > 1e-10f ? (int)(10.0f * log10f(ms) - 0.5f) : -99;
                        level_acc = 0; level_n = 0;
                    }
                    if (role == ROLE_TX) {
                        if (tx_have == (unsigned)n_speech) run_encoder();
                        tx_sample(v);
                    } else {
                        if (demod_have == demod_max) run_modem();
                        if (demod_have < demod_max) demod[demod_have++] = (int16_t)v;
                    }
                }
            }
            if (role == ROLE_TX) run_encoder(); else run_modem();
        }
        __atomic_store_n(&read_count, ++r, __ATOMIC_RELEASE);
    }
    if (fdv && role == ROLE_TX) run_encoder();
    /* share of the time spent in here, per second */
    unsigned end = TICKS;
    busy_ms += end - now;
    if (end - busy_since >= 1000) { cpu_pct = busy_ms * 100 / (end - busy_since); busy_ms = 0; busy_since = end; }
}

static char *append(char *out, const char *t) { while (*t) *out++ = *t++; return out; }
static char *number(char *out, int v) {
    char rev[12]; unsigned n = 0, u;
    if (v < 0) { *out++ = '-'; u = -(unsigned)v; } else u = v;
    do { rev[n++] = '0' + u % 10; u /= 10; } while (u);
    while (n) *out++ = rev[--n];
    return out;
}
/* The firmware redraws the mode button only when its display model (0x204bab5c)
   differs from the copy it keeps of what was last drawn (0x204bd690, refreshed
   after every frame; see 0x2015c980). BI1BIF's DMR name is ready when the mode
   changes, so it never needs more; our name arrives a little later. Spoiling
   the "mode" byte of the drawn copy makes the next frame draw the button again. */
#if defined(FDV_HOSTTEST) || defined(FDV_SIM32)
static void ui_refresh(void) { ++t_ui_flags; }
#else
/* The mode button and the filter button to its right are drawn in that order;
   a full redraw lets the filter button cover anything the longer name spills
   over. So both are marked: the mode byte (+0x49, compared by 0x2015c980) and
   the filter byte (+0x4c, compared by 0x2015ce04), each set to differ from the model. */
static void ui_refresh(void) {
    if (!fw_ok) return;                              /* only on the firmware we recognised */
    U8(0x204bd690u + 0x49) = (uint8_t)~U8(0x204bab5cu + 0x49);
    U8(0x204bd690u + 0x4c) = (uint8_t)~U8(0x204bab5cu + 0x4c);
}
#endif

static char *levels(char *p, int both) {
    static const char tag[3] = { 'A', 'B', 'C' };
    for (unsigned k = 0; k < 3; ++k) {
        *p++ = ' ';
        *p++ = tag[k];
        if (!both) p = number(p, cur_db[k]);
        else { p = number(p, max_db[k]); *p++ = '/'; p = number(p, min_db[k] == 99 ? -99 : min_db[k]); }
    }
    return p;
}
/* After a transmission: loudest / quietest reading of each stream. */
static char *report(char *p, unsigned n) {
    *p++ = 'Q'; *p++ = (char)('1' + n);
    if (test_skip) return append(p, " skipped: code not writable");
    return levels(p, 1);
}

void fdv_status(volatile struct ui_status *s) {
    s->phase = sync_now ? ST_GROUP : ST_SEARCH;
    if (open_failed) s->phase = ST_RESOURCE_ERROR;
    /* Mode name for the firmware's mode button (FD11+): four characters in
       source_id, terminated by the zero in talkgroup. The firmware draws the
       button before we get here, so ask for a redraw when the name changes. */
    static const char names[3][4] = { {'7','0','0','D'}, {'7','0','0','E'}, {'1','6','0','0'} };
    const char *nm = names[fdv_sub(open_mode ? open_mode : fdv_mode)];
    uint32_t word = (uint32_t)(uint8_t)nm[0] | (uint32_t)(uint8_t)nm[1] << 8 |
                    (uint32_t)(uint8_t)nm[2] << 16 | (uint32_t)(uint8_t)nm[3] << 24;
    int renamed = s->source_id != word || s->talkgroup != 0 || name_word != word;
    s->color_code = UINT32_MAX;
    s->source_id = word;
    s->talkgroup = 0;
    /* A request can fall between the firmware's compare and its copy: repeat it a few times. */
    if (renamed) { name_word = word; name_pokes = 6; }
    if (name_pokes && TICKS - name_poke_tick >= 40) { ui_refresh(); --name_pokes; name_poke_tick = TICKS; }
    /* the text changes slowly: build it ten times a second */
    unsigned now = TICKS;
    char *row = row_cache, *p = row;
    if (!renamed && row[0] && now - row_tick < 100) {
        for (unsigned i = 0; i < sizeof row_cache; ++i) s->row[i] = row[i];
        return;
    }
    row_tick = now;
    if (open_failed) { p = append(p, fdv_tx_role ? "TX no RAM " : "no RAM "); p = number(p, (int)(fdv_heap_peak() >> 10)); p = append(p, "k"); }
    else if (open_role == ROLE_TX) {
        *p++ = 'Q'; *p++ = (char)('1' + test_n);
        if (test_skip) p = append(p, " skipped: code not writable");
        else p = levels(p, 0);
    }
    else if (diag_valid && now - diag_tick < 20000 && !sync_now) p = report(p, test_done);   /* the last transmission */
    else {
        if (sync_now) { p = append(p, "SNR "); p = number(p, snr_db); p = append(p, "dB"); }
        else { p = append(p, "no sync, in "); p = number(p, level_db); p = append(p, "dB"); }
        if (callsign[0]) { p = append(p, " "); p = append(p, callsign); }
    }
    *p = 0;
    while (p < row + sizeof row_cache) *p++ = 0;
    for (unsigned i = 0; i < sizeof row_cache; ++i) s->row[i] = row[i];
}

/* Speaker path (DMA interrupt): decoded speech, receive only. */
unsigned fdv_pull6(int16_t out[6]) {
    if (__atomic_load_n(&open_role, __ATOMIC_ACQUIRE) != ROLE_RX) return 0;
    uint32_t start = __atomic_load_n(&consumed, __ATOMIC_RELAXED);
    uint32_t count = __atomic_load_n(&produced, __ATOMIC_ACQUIRE) - start;
    if (!count) return 0;
    if (count > 6) count = 6;
    for (unsigned i = 0; i < 6; ++i) out[i] = i < count ? queue[(start + i) & (PCM_CAPACITY - 1)] : 0;
    __atomic_store_n(&consumed, start + count, __ATOMIC_RELEASE);
    return count;
}

#ifdef FDV_HOSTTEST
int fdv_test_frames, fdv_test_slow;
void fdv_ber(int *bits, int *errs, int *cbits, int *cerrs) {
    *bits=freedv_get_total_bits(fdv); *errs=freedv_get_total_bit_errors(fdv);
    *cbits=freedv_get_total_bits_coded(fdv); *cerrs=freedv_get_total_bit_errors_coded(fdv);
}
#endif
