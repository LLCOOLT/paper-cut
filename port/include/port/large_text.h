#ifndef PORT_LARGE_TEXT_H
#define PORT_LARGE_TEXT_H

/* Large text (Accessibility, "large_text": off, 125, 150, 175 or 200 %; port/settings/features/large_text.cpp).
 * Display only. Where it reaches:
 *   - Paper Cut's own pages (the settings page, the launcher, the message log): their letters times the
 *     scale (launcher_style.cpp's launcherStyleInit); the pages wrap and scroll as ever.
 *   - The Start menu: the help box under every page (src/window/win_root.c winMsgDisp) in bigger letters,
 *     rewrapped to its width and grown upward to keep two lines, paged with the C-stick as before; the
 *     Settings tab's pages (port/src/aurora/pause_settings_aurora.c) with taller rows, fewer to a view.
 *   - The game's message windows (src/driver/msgdrv.c): the text rewrapped for the bigger letters, a page
 *     split where it no longer fits (the key wait and page turn the game's own text uses), the bubble a
 *     little taller at 175 and 200 % for two lines a page. Not the windows that place their own text
 *     (choices, signs, the diary, the small ones, a text with <pos>), and not while online's state sync
 *     runs (the pages would ask for presses the other game doesn't).
 * At 100 % nothing is changed, but for the page guard below (Paper Cut's own text that would overflow). */

#ifdef __cplusplus
extern "C" {
#endif

/* the letters' scale now: 1 (off), 1.25, 1.5, 1.75 or 2 */
float portLargeTextScale(void);
/* the scale for the message windows now (1 while online's state sync runs) */
float portLargeTextMessages(void);

/* How a text's letters measure (port/src/common/large_text_pc.c's portLargeTextWrap). */
typedef struct PortTextMeasure {
    int (*lead)(unsigned char c);       /* a two-byte (Shift-JIS) letter starts with c */
    float (*width)(const char* letter); /* a letter's advance at scale 1 (one or two bytes) */
    float (*icon)(const char* args);    /* an <icon ...>'s advance from its arguments (NULL: 32) */
} PortTextMeasure;

/* text in the game's encoding, its <tags> kept, into out with line breaks added so no line is wider than
 * room at scale: between words (and the JP font's full-width space), Japanese between any two letters
 * except before small kana and closing punctuation; inside a word only when it is longer than a line. The
 * text's own breaks are kept. pageLines > 0 (a message window): a line past pageLines on a page starts a
 * new one, "\n<k>\n<p>\n" as the game's text does (startLines: lines on the page already, an added text's),
 * and the whole text at scale (a <scale> tag first; the text's own <scale x> times scale). Returns the lines
 * (pageLines 0) or the last page's lines; -1 when out is too small. */
int portLargeTextWrap(const char* text, char* out, int size, float room, float scale, int pageLines,
                      int startLines, const PortTextMeasure* m);
/* The help boxes (src/window/win_root.c): a help text at 100 % with a line wider than over (the box's text room),
 * or more lines than most (0: any), rewrapped at room with the game's font widths, its own breaks joined first;
 * NULL when it fits as it is. Its lines into *lines. Kept per box while the text stays the same.
 * tools/port/help_box_lint.py measures Paper Cut's help texts the same way. */
enum {
    PORT_HELP_BOX_LIST,        /* the item, shop and partner lists' help window (winmgr.c winMgrHelpDraw) */
    PORT_HELP_BOX_BATTLE,      /* the battle menu's help window (battle_menu_disp.c DrawMenuHelpWin) */
    PORT_HELP_BOX_BATTLE_WIDE, /* (its two lines' wider tries, three) */
    PORT_HELP_BOX_BATTLE_WIDE3 = PORT_HELP_BOX_BATTLE_WIDE + 2,
    PORT_HELP_BOXES
};
const char* portHelpBoxWrap(int box, const char* text, float room, float over, int most, int* lines);

/* a message the windows can rewrap: none of the tags that place or size text themselves (<pos>, <wpos>,
 * <select>, <scaleX>, <center>, <r> ruby, <small>, <plate>, <kanban>, <diary>, <housou>, <clear>, <anim>,
 * <paper>) */
int portLargeTextMsgFits(const char* text);

/* The message windows' page guard (src/driver/msgdrv.c portMsgPageGuard): at 100 %, Paper Cut's own text with a page
 * of more than three lines or a line past the bubble's edge is split where it overflows ("[msg pages]" in the log;
 * lines only, never a page more, while online's state sync runs). For tests: text in the game's encoding would be paged (1), fits (0), or is
 * left to the window's own rules (-1: it places its own text). tools/port/msg_pages.py checks the texts in the
 * repository the same way. */
int portMsgPagesOverflow(const char* text);

/* What a text added to an open message window (evt_msg_print_add) needs before it. The game's own texts always end
 * their last line before the stop ("...\n<o>") and begin with "<p>" after a choice; without them the new text is
 * printed on behind the old one on the same line, out of the bubble (a player's report: a shop's "What do you want to
 * sell?" behind Paper Cut's "Sell from your bag or from storage?").
 * midLine: the window's text stopped inside a line; lines: the line breaks on its page; portWindow: the window holds or
 * gets text that isn't the disc's; ours: text is a line of Paper Cut's own; answered: a choice was just picked.
 * "" nothing; "\n" the line ended; "\n<p>\n" a new page; "\n<k>\n<p>\n" the page read first (no choice held it).
 * The line break alone is skipped when the line is ended already. */
const char* portMsgAddLead(int midLine, int lines, int portWindow, int ours, int answered, const char* text);

/* Paper Cut's own text (or a replacement of the disc's) with each "<p>" the game's way, "...\n<k>\n<p>": the game's
 * own texts always end the line before one, and msgAnalize's page turn leaves the pen where it is, so "One.<p>Two."
 * went on behind "One." (and turned at once, nothing waited for). A page with a <wait> after its last letter turns
 * itself: no <k> put in. malloc'd, or NULL: it is right as it is (or places itself: <pos>, <select>). */
char* portMsgPageEnds(const char* text);

/* The first sentence of a help text for a two-line help box (the battle Change Partner list's: a partner's whole
 * Party tab help ran a third line under it), into out: up to its first '.', '!' or '?' before a space, line break
 * or the end, or its first Japanese full stop; line breaks as spaces (laid out again after). The whole text when
 * it has no such stop past its first 12 bytes; a text with its own lines and no stops (the JP release's font has no
 * full stop) up to the line that names the partner button. UTF-8 or Shift-JIS in; the bytes kept as they are. */
static inline void portHelpFirstSentence(const char* in, char* out, unsigned long size) {
    unsigned long o = 0;
    const unsigned char* p = (const unsigned char*)(in != 0 ? in : "");
    if (size == 0) {
        return;
    }
    for (; *p != 0 && o + 1 < size; p++) {
        if (*p == '\n' && o > 12) {
            const unsigned char* q = p + 1;
            while (*q != 0 && *q != '\n' && !(q[0] == '{' && q[1] == 'X' && q[2] == '}')) {
                q++;
            }
            if (*q == '{') {
                break;
            }
        }
        out[o++] = *p == '\n' ? ' ' : (char)*p;
        if (o > 12 && (*p == '.' || *p == '!' || *p == '?') && (p[1] == ' ' || p[1] == '\n' || p[1] == 0)) {
            break;
        }
        if (o > 12 && o + 2 < size && p[0] == 0xE3 && p[1] == 0x80 && p[2] == 0x82) { /* (UTF-8's full stop) */
            out[o++] = (char)p[1];
            out[o++] = (char)p[2];
            break;
        }
    }
    while (o > 0 && out[o - 1] == ' ') {
        o--;
    }
    out[o] = 0;
}

#ifdef __cplusplus
}
#endif

#endif
