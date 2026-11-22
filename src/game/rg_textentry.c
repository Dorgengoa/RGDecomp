/* SPDX-License-Identifier: CC0-1.0 */
/* Copy and paste for the game's own text entry (lane insnet 2026-11-12, option B of
 * docs/INSECTRON-VERSUS.md "Passwords").
 *
 * Paste: Ctrl+V while the text entry's character palette is up hands the clipboard text to
 * the game the way its own developer shortcut did (TextEntryPaletteSelectState_435270 calls
 * TextEntryBuildTemplateText_4356d0(entry, 0, text); override of that state).  Only the
 * characters the entry accepts survive (passwords: the 58-character alphabet; names: letters
 * and digits; whitespace, dashes and anything else are dropped).  The player still presses
 * Confirm and the game's own checksum decides.
 * Copy: every password the game shows (View team, Triangle) is remembered
 * (TextEntryBuildTemplateText_4356d0 override); Ctrl+C puts the last one on the clipboard, and
 * each shown password is also appended once to <saves>/insectron-passwords.txt with its team
 * name, so a player on a gamepad finds it without a keyboard.
 * Test hooks: $RG_PASTE_TEXT=FILE + $RG_PASTE_AT=FIELD (a paste from FILE from that field on,
 * once); $RG_COPY_AT=FIELD (a Ctrl+C at that field). */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "host.h"
#include "rg_runtime.h"

int rg_insnet_ui_entry_pending(void);   /* rg_insnet_ui.c */
int rg_insnet_ui_entry_check(const char *text, char *norm, size_t cap, const char **why);

#define PW_CHARS 143
static const char k_b58[] = "0123456789abcdefghijkmnpqrstuvwxyzABCDEFGHJKLMNPQRSTUVWXYZ";

static char g_shown[PW_CHARS + 1];
static char g_logged[8][PW_CHARS + 1];
static int g_nlogged;
static int g_paste_hook_done;

static int is_b58(int c) { return c && strchr(k_b58, c) != NULL; }
static int is_alnum(int c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }

static uint64_t field_now(void) { return rg_runtime_get_stats()->fields; }

/* ---- the password's team name (a host copy of InsectTeamCodeDecode_431570's first fields;
 * tools/fixtures/insectpw.py has the whole codec) */
static uint32_t crc16(const uint8_t *b, size_t n)
{
    uint32_t c = 0xFFFF;
    for (size_t i = 0; i < n; i++) {
        c ^= (uint32_t)b[i] << 8;
        for (int k = 0; k < 8; k++) c = (c & 0x8000) ? ((c << 1) ^ 0x1021) : (c << 1);
    }
    return ~c & 0xFFFF;
}

static int team_name(const char *pw, char name[9])
{
    uint8_t raw[104];
    name[0] = 0;
    if (strlen(pw) != PW_CHARS) return -1;
    for (int blk = 0; blk < 13; blk++) {
        uint64_t v = 0, m = 1;
        for (int i = 0; i < 11; i++) {
            const char *p = strchr(k_b58, pw[blk * 11 + i]);
            if (!p || !*p) return -1;
            v += (uint64_t)(p - k_b58) * m;
            m *= 58;
        }
        for (int i = 0; i < 8; i++) raw[blk * 8 + i] = (uint8_t)(v >> (8 * i));
    }
    const size_t n = sizeof raw;
    uint32_t x = 0x014A76E0u;
    x = x * 0x21FC436u + 1u;
    size_t q = x % (n - 2);
    uint8_t t = raw[n - 2];
    raw[n - 2] = raw[q];
    raw[q] = t;
    uint32_t key = raw[n - 2] | (uint32_t)raw[n - 1] << 8;
    x = key + 0x05888F27u;
    for (size_t i = 0; i < n - 2; i++) {
        x = x * 0x21FC436u + 1u;
        raw[i] ^= (uint8_t)(x >> 24);
    }
    static const uint8_t k[] = "DC3InsectronEncryptKey";
    if (((key ^ crc16(k, sizeof k - 1) ^ 0x62D3) & 0xFFFF) != crc16(raw, n - 2)) return -1;
    int pos = 0, o = 0;
    for (int c = 0; c < 8; c++) {
        int v = 0;
        for (int i = 0; i < 6; i++, pos++)
            if (raw[pos >> 3] & (1 << (pos & 7))) v |= 1 << i;
        char ch = 0;
        if (v == 1) ch = ' ';
        else if (v >= 2 && v < 0x1C) ch = (char)(v + 0x3F);
        else if (v >= 0x1C && v < 0x36) ch = (char)(v + 0x45);
        else if (v >= 0x36 && v < 0x40) ch = (char)(v - 6);
        if (ch) name[o++] = ch;
    }
    name[o] = 0;
    return 0;
}

static void log_password(const char *pw)
{
    for (int i = 0; i < g_nlogged; i++)
        if (!strcmp(g_logged[i], pw)) return;
    snprintf(g_logged[g_nlogged % 8], sizeof g_logged[0], "%s", pw);
    g_nlogged++;
    const rg_runtime_config *c = rg_runtime_get_config();
    const char *saves = c && c->saves_dir ? c->saves_dir : getenv("RG_SAVES");
    char path[1100];
    snprintf(path, sizeof path, "%s/insectron-passwords.txt", saves && *saves ? saves : "saves");
    FILE *f = fopen(path, "a");
    if (!f) return;
    char name[9];
    if (team_name(pw, name)) snprintf(name, sizeof name, "?");
    time_t now = time(NULL);
    char when[32] = "";
    struct tm *tm = localtime(&now);
    if (tm) strftime(when, sizeof when, "%Y-%m-%d %H:%M", tm);
    /* shown in groups of five, as on screen; the game's entry ignores the dashes on a paste */
    fprintf(f, "%s  team %-8s  ", when, name);
    for (int i = 0; i < PW_CHARS; i++) fprintf(f, "%s%c", i && i % 5 == 0 ? "-" : "", pw[i]);
    fprintf(f, "\n");
    fclose(f);
    fprintf(stderr, "rg-game: Insectron password of team %s written to %s\n", name, path);
}

/* TextEntryBuildTemplateText_4356d0 override: the text the entry is about to show.  mode = the
 * entry's mode (0 = password), filled = arg1 == 0 (a text, not the blank template) */
void rg_textentry_shown(const char *text, int mode, int filled)
{
    if (!filled || (mode != 0 && mode != 4) || !text) return;   /* 0 = password entry, 4 = View team display */
    char pw[PW_CHARS + 1];
    int n = 0;
    for (const char *c = text; *c && n <= PW_CHARS; c++) {
        if (!is_b58((unsigned char)*c)) return;
        pw[n++] = *c;
    }
    if (n != PW_CHARS) return;
    pw[n] = 0;
    memcpy(g_shown, pw, sizeof g_shown);
    log_password(pw);
}

/* the text the paste puts in: out is zero-filled to cap (BuildTemplateText reads one source
 * character per input cell, past the end too).  Returns the count, 0 = no paste now. */
static int is_sep(int c) { return c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '-' || c == '*'; }

/* a password inside a longer text (a chat line, the passwords file): runs of password-alphabet
 * words separated by spaces / dashes / line breaks whose letters add up to exactly 143, and whose
 * checksum is right (team_name decodes); words around it ("here's my team:") are skipped */
static int find_password(const char *in, char *out)
{
    const char *starts[1024];
    int lens[1024], nt = 0;
    for (const char *c = in; *c && nt < 1024;) {
        while (*c && is_sep((unsigned char)*c)) c++;
        if (!*c) break;
        starts[nt] = c;
        while (*c && !is_sep((unsigned char)*c)) c++;
        lens[nt] = (int)(c - starts[nt]);
        nt++;
    }
    for (int i = 0; i < nt; i++) {
        int L = 0, ok = 1;
        char pw[PW_CHARS + 1];
        for (int j = i; j < nt && L < PW_CHARS && ok; j++) {
            for (int k = 0; k < lens[j] && ok; k++) ok = is_b58((unsigned char)starts[j][k]);
            if (!ok || L + lens[j] > PW_CHARS) break;
            memcpy(pw + L, starts[j], (size_t)lens[j]);
            L += lens[j];
        }
        if (L != PW_CHARS) continue;
        pw[L] = 0;
        char name[9];
        if (team_name(pw, name) == 0) {
            memcpy(out, pw, PW_CHARS + 1);
            return PW_CHARS;
        }
    }
    return 0;
}

static int filter_paste(const char *in, char *out, int cap, int mode)
{
    int n = 0, maxn = mode == 0 ? PW_CHARS : 64;
    memset(out, 0, (size_t)cap);
    if (mode == 0 && cap > PW_CHARS && find_password(in, out)) return PW_CHARS;
    for (const char *c = in; *c && n < cap - 1 && n < maxn; c++) {
        int ch = (unsigned char)*c;
        if (mode == 0 ? is_b58(ch) : is_alnum(ch)) out[n++] = (char)ch;
    }
    return n;
}

int rg_textentry_paste(char *out, int cap, int mode)
{
    if (!out || cap < 2) return 0;
    rg_host *h = rg_runtime_host();
    char clip[2048];
    int got = h ? rg_host_take_paste(h, clip, sizeof clip) : 0;
    if (!got && !g_paste_hook_done) {
        const char *at = getenv("RG_PASTE_AT"), *file = getenv("RG_PASTE_TEXT");
        if (at && file && field_now() >= strtoull(at, NULL, 0)) {
            g_paste_hook_done = 1;
            FILE *f = fopen(file, "rb");
            if (f) {
                size_t r = fread(clip, 1, sizeof clip - 1, f);
                clip[r] = 0;
                fclose(f);
                got = 1;
            }
        }
    }
    if (!got) return 0;
    int n;
    if (rg_insnet_ui_entry_pending()) {
        /* the online battle's address pad: host:port / IPv4 / [IPv6]:port characters.  The first
         * word that is an address ("host: 203.0.113.5:7490" -> the second); else the whole text */
        memset(out, 0, (size_t)cap);
        n = 0;
        for (const char *c = clip; *c && !n;) {
            while (*c && strchr(" \t\r\n,;\"'()<>", *c)) c++;
            char w[64], norm[80];
            int k = 0;
            for (; *c && !strchr(" \t\r\n,;\"'()<>", *c); c++)
                if (k < 63 && (is_alnum((unsigned char)*c) || strchr(".:-[]", *c))) w[k++] = *c;
            w[k] = 0;
            if (k && k < cap && k <= 21 && rg_insnet_ui_entry_check(w, norm, sizeof norm, NULL) == 0) {
                memcpy(out, w, (size_t)k);
                n = k;
            }
        }
        if (!n)
            for (const char *c = clip; *c && n < cap - 1 && n < 60; c++)
                if (is_alnum((unsigned char)*c) || *c == '.' || *c == ':' || *c == '-' || *c == '[' || *c == ']')
                    out[n++] = *c;
    } else
        n = filter_paste(clip, out, cap, mode);
    fprintf(stderr, "rg-game: paste of %d character(s) into the text entry (mode %d)\n", n, mode);
    return n;
}

/* per field (rg-game main loop): Ctrl+C -> the clipboard */
void rg_textentry_field(uint64_t k)
{
    rg_host *h = rg_runtime_host();
    int req = h ? rg_host_take_copy_request(h) : 0;
    const char *at = getenv("RG_COPY_AT");
    if (at && strtoull(at, NULL, 0) == k) req = 1;
    if (!req) return;
    if (!g_shown[0]) {
        fprintf(stderr, "rg-game: Ctrl+C: no Insectron password shown yet\n");
        return;
    }
    int ok = h && rg_host_set_clipboard(h, g_shown) == 0;
    fprintf(stderr, "rg-game: Ctrl+C: password %.10s... %s\n", g_shown, ok ? "copied to the clipboard" : "(no clipboard)");
}

/* =====================================================================================
 * The online battle's address pad (lane insentry 2026-11-16; docs/INSECTRON-VERSUS.md section 8).
 *
 * The joiner types the host's address on the game's own text entry (D_00484104, the password
 * entry's layout: frame, input line, cursor, sounds, fonts) with its palette replaced by an
 * address pad: the digits, '.' and ':' in the palette's fixed cells, Delete / Confirm / Back in
 * its right-hand column.  D-pad / stick move, Cross presses, Circle (or Back) cancels, L1 / R1
 * move the input cursor.  Nothing here draws: the game's widgets draw our strings.
 *   palette text (widget 5): one row per line, 17 cells + '\n' (TextEntryInputChar_434b30 reads
 *     row * 18 + column; the password page is msg 0x1E "abcde fghij klmno\n..."); the cell mask
 *     (+0xE8, 29 per row, msg 0x32): '1' = a key, '_' = none, cell 18 = the right column's key
 *     'A' / 'B' / 'C' (TextEntryTogglePage_434230 / Backspace / Commit); its labels are widgets
 *     8 / 9 / 0xA, the help bar under the palette widget 6 (L2 / L1 / R1); the input template
 *     (+0x197): '1' = an input cell, '.' = none.
 *   'A' (the page toggle, "Upper" on the password palette) is Back here: the TogglePage override
 *     cancels (as Circle does) and SetPageTexts keeps our strings (rg_addrpad_active).
 * Keyboard: digits, '.', ':', Backspace, Enter type directly (rg_host_set_game_typing; those keys
 * do not reach the pad while it is up), Ctrl+V pastes (rg_textentry_paste).  Confirm checks the
 * address (rg_insnet_ui_entry_check): a bad one stays on the pad with the reason in the title.
 * The stadium's help line (a message window) is not drawn while the pad is up: it covered the
 * palette's last row (TaskDrawMessage_27a8b0 override).
 * Test hook: $RG_TYPE_TEXT (characters; "\b" = Backspace, "\n" = Enter) typed from field
 * $RG_TYPE_AT on, one character every 6 fields, through the same path as the keyboard. */

/* the game (game/include/port/game_protos.h) */
int TextEntrySetState_434410(void *, int, int);
void TextEntrySetMode_436450(void *, long long);
int TextEntryBuildTemplateText_4356d0(void *, int, void *);
void TextEntryBackspace_434db0(void *);
void TextEntryCommit_4348b0(void *);
void TextEntryInputChar_434b30(void *);
void TextEntryPaletteCursorToChar_4336d0(void *, int, signed char);
void *UiSetTextString_28f510(int, int, int, int);
void UiSetTextCenteredX_28f300(int, int, int, int);
int MsgTableLookup_28aa30(void *, int);
int PadIsTriggered_1839f0(void *, int);
void *UiFindWidget_290460(void *, int);
void *UiEntryListFindByTag_28ea40(void *, int);
unsigned char TextEntryNameCursorAdvance_434690(void *, void *);
void TextEntryCursorToCommitKey_434d30(void *);
void UiLayoutFrameRectsMaybe_28bbb0(void *, int, int);
extern int16_t D_004552F0[];   /* the input box's size per mode (w, h) */
extern uint8_t D_004B2570[];   /* the menus' pad state */
extern int16_t D_00484128;     /* the entry's result for the INSMENU step (2 = accepted) */

/* rg_insnet_ui.c */
const char *rg_insnet_ui_text(int id);
const char *rg_insnet_ui_entry_initial(void);
void rg_insnet_ui_entry_done(const char *text, int ok);
int rg_insnet_ui_entry_check(const char *text, char *norm, size_t cap, const char **why);

/* the text entry object (TextEntrySetupState_4359f0, TextEntrySetMode_436450) */
#define TE_WIDGETS 0x00   /* s32: the widget set (UiSetTextString's first argument) */
#define TE_SM 0x08        /* s32: its state machine (+0 next state id, +4 the current state's record) */
#define TE_MSG 0x0C       /* s32: its message table */
#define TE_TEXT 0x30      /* the typed text, one byte per template cell */
#define TE_RESULT 0xE6    /* s16: 1 cancelled, 2 confirmed (insmenu_InsectVsPwEntryWait_4f77c0) */
#define TE_MASK 0xE8      /* the palette's cell mask, 29 per row */
#define TE_TMPL 0x197     /* the input template */
#define TE_READY 0x246    /* u8: set up (TextEntrySetupState_4359f0) */
/* the entry's states (D_00455260): 0x6D62 the palette, 0x6D63 closing, 0x6D64 / 0x6D65 the input
 * line, 0x6D67 "quit?" (Circle) */
enum { ST_PALETTE = 0x6D62, ST_DONE = 0x6D63, ST_LINE = 0x6D64, ST_LINEGRID = 0x6D65, ST_CANCEL = 0x6D67 };

static uint8_t *gpa(uint32_t a) { return (uint8_t *)(uintptr_t)a; }
static int ga32(const void *p) { return (int)(uint32_t)(uintptr_t)p; }

/* the pad: two rows of keys, the right column Delete / Confirm / Back */
static char k_pad_text[] = "0 1 2 3 4   .    \n5 6 7 8 9   :    \n                 ";
static const char k_pad_mask_rows[3][30] = {
    "1_1_1_1_1___1_____B..........",   /* the right column (cell 18): Delete */
    "1_1_1_1_1___1_____C..........",   /* Confirm */
    "__________________A..........",   /* Back (the password palette's Upper / Lower key) */
};
static char g_title[96], g_back[16] = "Back", k_quit[] = "End address input?";

static struct {
    int up;           /* the pad is open (rg_addrpad_open .. the entry's result) */
    int filled;       /* the last address went in */
    uint64_t err_until;
    const char *err;
} P;

int rg_addrpad_active(void) { return P.up; }

static int entry_state(const uint8_t *e)
{
    const uint8_t *sm = gpa(*(const uint32_t *)(e + TE_SM));
    const uint8_t *cur = sm ? gpa(*(const uint32_t *)(sm + 4)) : NULL;
    return cur ? *(const uint16_t *)cur : 0;
}

/* our strings in the entry's widgets (each frame: the entry's own states set theirs) */
static void pad_texts(uint8_t *e)
{
    int w = *(int32_t *)(e + TE_WIDGETS);
    void *mt = gpa(*(uint32_t *)(e + TE_MSG));
    if (!w) return;
    UiSetTextString_28f510(w, 5, ga32(k_pad_text), 0);                     /* the keys */
    UiSetTextString_28f510(w, 8, MsgTableLookup_28aa30(mt, 0xC), 0);       /* right column: Delete */
    UiSetTextString_28f510(w, 9, MsgTableLookup_28aa30(mt, 0xD), 0);       /* Confirm */
    UiSetTextString_28f510(w, 0xA, ga32(g_back), 0);                        /* Back */
    UiSetTextString_28f510(w, 6, 0, 0);                                     /* help bar: no L2 page */
    UiSetTextString_28f510(w, 6, MsgTableLookup_28aa30(mt, 2), 1);         /* L1: Backspace */
    UiSetTextString_28f510(w, 6, MsgTableLookup_28aa30(mt, 3), 2);         /* R1: Forward */
    int st = entry_state(e);
    if (st == ST_CANCEL || st == ST_CANCEL + 1 || st == ST_CANCEL + 2)   /* the "quit?" dialog's line */
        UiSetTextString_28f510(w, 0x11, ga32(k_quit), 0);
    if (P.err && field_now() < P.err_until)
        snprintf(g_title, sizeof g_title, "%s", P.err);
    else
        snprintf(g_title, sizeof g_title, "%s", rg_insnet_ui_text(0x7011));
    UiSetTextString_28f510(w, 3, ga32(g_title), 0);
    UiSetTextCenteredX_28f300(w, 3, 0x100, 0);
}

/* rg_insnet_ui_want() == -1: open the pad (D_00484360 = 1 is the caller's) */
void rg_addrpad_open(void *entry)
{
    uint8_t *e = (uint8_t *)entry;
    if (!e) return;
    memset(&P, 0, sizeof P);
    P.up = 1;
    TextEntrySetMode_436450(e, 0);   /* the password entry's layout (frame, input line, palette box) */
    for (int r = 0; r < 6; r++)
        memcpy(e + TE_MASK + r * 29, r < 3 ? k_pad_mask_rows[r] : "_____________________________", 29);
    e[TE_MASK + 0xAE] = 0;
    memset(e + TE_TMPL, '.', 0xAE);   /* the input line: one row of 21 cells */
    memset(e + TE_TMPL, '1', 21);
    e[TE_TMPL + 0xAE] = 0;
    e[TE_READY] = 0;
    TextEntrySetState_434410(e, 0x6D61, 1);   /* set up and fade in, as insmenu_InsectVsPwEntryOpen_4f7810 */
    /* the input box: one line high (the password's is six) */
    uint8_t *box = UiFindWidget_290460(gpa(*(uint32_t *)(e + TE_WIDGETS)), 2);
    if (box && *(uint32_t *)(box + 0x20)) UiLayoutFrameRectsMaybe_28bbb0(gpa(*(uint32_t *)(box + 0x20)), D_004552F0[0], 0x40);
    *(int16_t *)(e + TE_RESULT) = 0;
    pad_texts(e);
    rg_host *h = rg_runtime_host();
    if (h) rg_host_set_game_typing(h, 1);
}

/* the typed keys: the host's queue, or the test hook */
static int take_typed(char *out, int cap)
{
    rg_host *h = rg_runtime_host();
    int n = h ? rg_host_take_game_typed(h, out, (size_t)cap) : 0;
    static const char *script;
    static int pos;
    static uint64_t next;
    const char *at = getenv("RG_TYPE_AT");
    if (!n && at && field_now() >= strtoull(at, NULL, 0) && field_now() >= next) {
        if (!script) script = getenv("RG_TYPE_TEXT");
        if (script && script[pos]) {
            char c = script[pos++];
            if (c == '\\' && script[pos] == 'b') c = '\b', pos++;
            else if (c == '\\' && script[pos] == 'n') c = '\n', pos++;
            out[0] = c;
            out[1] = 0;
            n = 1;
            next = field_now() + 6;
        }
    }
    return n;
}

static void type_keys(uint8_t *e)
{
    char t[64];
    int n = take_typed(t, sizeof t);
    for (int i = 0; i < n; i++) {
        int st = entry_state(e);
        if (st != ST_PALETTE && st != ST_LINE && st != ST_LINEGRID) break;   /* fading, a dialog, closing */
        if (t[i] == '\b') {
            TextEntryBackspace_434db0(e);
        } else if (t[i] == '\n') {
            TextEntryCommit_4348b0(e);   /* the Commit override checks the address */
            break;
        } else if (strchr("0123456789.:", t[i])) {
            TextEntryPaletteCursorToChar_4336d0(e, 2, (signed char)t[i]);   /* the cursor on that key ... */
            TextEntryInputChar_434b30(e);                                   /* ... and pressed */
        }
    }
}

/* each INSMENU frame while the pad is up (rg_insnet_ui_entry_pending).  1 = it closed: the
 * result went to rg_insnet_ui_entry_done (the caller clears D_00484360) */
int rg_addrpad_frame(void *entry)
{
    uint8_t *e = (uint8_t *)entry;
    if (!e) {
        P.up = 0;
        rg_insnet_ui_entry_done("", 0);
        return 1;
    }
    int16_t res = *(int16_t *)(e + TE_RESULT);
    if (res == 1 || res == 2) {
        rg_host *h = rg_runtime_host();
        if (h) rg_host_set_game_typing(h, 0);
        P.up = 0;
        rg_insnet_ui_entry_done((const char *)e + TE_TEXT, res == 2);
        return 1;
    }
    pad_texts(e);
    if (e[TE_READY]) {
        if (!P.filled) {
            P.filled = 1;
            const char *a = rg_insnet_ui_entry_initial();
            if (a && *a) {
                /* the address called last time; the input cursor after it, the palette's on
                 * Confirm: Cross calls the same rival again, Delete takes the last character */
                TextEntryBuildTemplateText_4356d0(e, 0, (void *)a);
                void *cur = UiEntryListFindByTag_28ea40(gpa(*(uint32_t *)(e + 4)), 0x6D62);
                for (size_t i = 0; cur && i < strlen(a) && i < 20; i++) TextEntryNameCursorAdvance_434690(e, cur);
                TextEntryCursorToCommitKey_434d30(e);
            }
        }
        type_keys(e);
    }
    if (getenv("RG_ADDRPAD_DEBUG")) {
        static int last = -1;
        int st = entry_state(e);
        if (st != last) fprintf(stderr, "rg-game: address pad: state 0x%X at field %llu\n", st, (unsigned long long)field_now());
        last = st;
    }
    return 0;
}

/* TextEntryCommit_4348b0 override: Confirm on the pad.  A good address closes it; a bad one stays,
 * the reason in the title for 3 s */
void rg_addrpad_commit(void *entry)
{
    uint8_t *e = (uint8_t *)entry;
    char norm[80];
    const char *why = NULL;
    if (rg_insnet_ui_entry_check((const char *)e + TE_TEXT, norm, sizeof norm, &why) == 0) {
        D_00484128 = 2;
        TextEntrySetState_434410(e, ST_DONE, 0);
        return;
    }
    P.err = why ? why : "That address doesn't look right.";
    P.err_until = field_now() + 180;
    fprintf(stderr, "rg-game: address pad: %s (\"%s\")\n", P.err, (const char *)e + TE_TEXT);
}

/* TextEntryTogglePage_434230 override: the 'A' key is Back on the pad (L2 does nothing) */
void rg_addrpad_toggle(void *entry)
{
    if (PadIsTriggered_1839f0(D_004B2570, 1)) return;   /* L2: no pages here */
    TextEntrySetState_434410(entry, ST_CANCEL, 0);     /* as Circle on the palette */
}
