// SPDX-License-Identifier: GPL-3.0-or-later
// WaveX DM-32 screens. Coordinates are inside the visible area (220 x 310): the case's bezel hides the panel's edges.
// The APRS app (aprs_ui.inc): Copyright (C) 2026 Manuel - EA7JRS
#include "mini.h"
#include "ui.h"
#include "app_views.h"
#include "aprs_app.h"
#include "monitors.h"
#include "chrome.h"
#include "morse.h"
#include "clock.h"
#include "draw.h"
#include "diagnostics.h"
#include "fm.h"
#include "ssdv_app.h"
#include "format.h"
#include "list.h"
#include "navigation.h"
#include "route.h"
#include "pc_progress.h"
#include "pin.h"
#include "preferences.h"
#include "settings_view.h"
#include "overlay.h"
#include "launcher.h"
#include "tick.h"
#include "games.h"
#include "home.h"
#include "track.h"
#include "fmpre.h"
#include "chans.h"
#include "chmode.h"		// 1.7: each mode's channel settings (Quick settings: chm_has_tg)
#include "gfx.h"
#include "gps.h"
#include "geo.h"
#include "tonefind.h"
#include "same.h"
#include "region.h"
#include "bandplan.h"
#include "fmath.h"
#include "fonts.h"
#include "icons.h"
#include "radio.h"
#include "boot.h"
#include "rf.h"
#include "rds.h"
#include "flash.h"
#include "settings.h"
#include "p25.h"
#include "board.h"
#include "p25tx.h"
#include "nxdn.h"
#include "ysf.h"
#include "analog.h"
#include "wxtext.h"
#include "c7000.h"
#include "voice.h"
#include "inbox.h"
#include "aprs.h"
#include "pocsag.h"
#include "sstv.h"
#include "sstvtx.h"
#include "flex.h"
#include "sats.h"
#include "codec.h"
#include "dmr.h"
#include "iddb.h"
#include "waypts.h"
#include "contacts.h"
#include "gps.h"
#include "fsk4.h"
#include "crypt.h"
#include "port.h"
#include "net.h"
#include "hotspot.h"
#include "t3.h"
#include "m17.h"
#include "dpmr.h"
#include "chmode.h"		// 1.7: dPMR's IDs as a dPMR radio shows them
#include "dstar.h"
#include "cal.h"

#include "version.h"
#define VERSION WAVEX_VERSION

radio_view_t rv;
static ui_list_t active_list = { .hint_y = -1 };

static ui_screen_t screen;
static ui_app_t app_id = A_NONE;
static int tool_i;
static uint32_t idle_key_ms;
static ui_home_entry_t home_entry;
static ui_toast_t active_toast;
static int theme_redraw;
static void ui_key2(int k);
static void detect_start(void);


static uint32_t skip_ms = 999999;	// 1.3: since * locked a channel out of the scan (* again within 3 s: for good)
static uint32_t ne_seed;		// Quick settings: the first digit typed on the channel's Talk group row (PR #153)
static int nument_want;		// 1.1: open the number entry (1 offset, 2 talk group) on the next tick
static void toast(const char *s);
int vfo_clean(void); static void vfo_clean_note(int was);
// What the LED's All setting shows (led.h): bit 1 an emergency (yours, one received until a key, a weather alert), bit 2
// something unread (an APRS message, a text, a page: until its app is opened)
static uint8_t led_unread, led_emerg_rx;	// led_unread: 1 APRS, 2 text, 4 page, 8 a missed private call (1.6)
int ui_led_flags(void) { return (aprs_emergency_on() || led_emerg_rx || radio_wx_alert() ? 1 : 0) | (led_unread ? 2 : 0); }	// 1.2: 0 off, 1 receive green / transmit red, 2 and a blink every 5 s while the screen is dim
static int page_wake, page_snd;
int ui_page_wake(void) { int w = page_wake; page_wake = 0; return w; }	// a page came in: main.c lights the screen

void settings_apply(int i)
{
	ui_preference_effect_t effect = ui_preferences_apply(i, 0);
	switch (effect) {
	case UI_PREF_EDIT_OFFSET: case UI_PREF_EDIT_TG: case UI_PREF_EDIT_TIMEZONE: case UI_PREF_EDIT_APRS:
		nument_want = effect;
		break;
	case UI_PREF_RETHEME: theme_redraw = 1; break;
	case UI_PREF_CREATE_PIN: pin_begin(1); screen = S_PIN; pin_draw(); break;
	case UI_PREF_APPLIED: break;
	}
}

// ---- status bar: time left; GPS, signal bars and battery right ----
static int key_lock, raw_key, lock_fired;
int ui_key_locked(void) { return key_lock; }	// (tests)	// hold Back on the home screen for 1.5 s: the keys lock (PTT still works)
static uint8_t unread_txt, missed_calls;	// 1.6: DMR texts not read, private calls not answered (bugs 41, 42)
void status_bar(void)
{
	const ui_status_bar_t bar = { &rv, key_lock, unread_txt, missed_calls };
	chrome_status_draw(&bar);
}

void toast_c(const char *s, color_t c) { toast_show(&active_toast, screen == S_HOME, s, c); }
static void toast(const char *s) { toast_c(s, C_GROUP); }
void toast_again(void) { toast_repaint(&active_toast, screen == S_HOME); }
void ui_toast(const char *s) { toast(s); }
void ui_overlay_hold(uint32_t ms) { active_toast.remaining_ms = ms; }
uint8_t ui_overlay_sequence(void) { return active_toast.sequence; }
int ui_overlay_visible(void) { return active_toast.remaining_ms != 0; }
void ui_mark_emergency_heard(void) { led_emerg_rx = 1; }
void ui_mark_aprs_unread(void) { led_unread |= 1; }
int ui_pc_active(void) { return pc_progress_active(screen); }
void ui_pc_note(const char *what, uint32_t done, uint32_t total, int fin)
{
	pc_progress_note(&screen, what, done, total, fin);
}

static void home_draw(void) { home_render(&home_entry); }
static void home_freq(void) { home_draw_frequency(&home_entry); }

static void call_open(void);

// The web demo's "try this" buttons: open an app by its place in the list (dock: NAPPS + 0..3), -1 home
#if defined(WASM) || !defined(__csky__)	// (the website, and the PC simulator's tests)
void ui_notes(int *t, int *c) { *t = unread_txt; *c = missed_calls; }	// 1.6: tests: the TXT and CALL counts on the top bar
void ui_demo_setting(int i, int v)	// the website's Studio preview: a Settings row, applied as on the radio
{
	if (i < 0 || i >= NSET) return;
	ui_setting(i)->v = (uint8_t)v; settings_apply(i); theme_redraw = 0; ui_redraw();
}
#endif
void ui_demo_theme(int v) { ui_setting(SET_THEME)->v = (uint8_t)v; *slot(SET_THEME) = (uint8_t)v; settings_apply(SET_THEME); theme_redraw = 0; ui_redraw(); }	// pictures: a theme
void ui_demo_tz(int v) { ui_setting(SET_TZ)->v = (uint8_t)v; *slot(SET_TZ) = (uint8_t)v; }	// the web demo: New York time
int ui_demo_offs(void) { return ui_setting(SET_OFFS)->v; }	// tests: the Offset row (the automatic offset)
// ---- an app's page: the status bar, a title, a body ----
static uint8_t redraw_soft;		// an app drawn again over itself (its parts paint their own background): no clear first
void app_title(const char *t)
{
	if (!redraw_soft) { gfx_fill(0, 0, SAFE_W, SAFE_H, C_BG); active_list.hint_y = -1; }
	status_bar();
	if (gfx_text_w(&f_big, t) <= SAFE_W - 8) gfx_text_c(&f_big, SAFE_W / 2, 19, t, C_TEXT, C_BG);
	else if (gfx_text_w(&f_med, t) <= SAFE_W - 8) gfx_text_c(&f_med, SAFE_W / 2, 22, t, C_TEXT, C_BG);	// 1.6: a title too wide for the big size (it was cut at both edges)
	else { char c[64]; strncpy(c, t, 60); c[60] = 0; fit_dots(&f_med, c, SAFE_W - 8); gfx_text_c(&f_med, SAFE_W / 2, 22, c, C_TEXT, C_BG); }	// 1.7: and too wide for that (a zone's 16 letters): cut with ".."
}

// ---- hunt: find a nearby transmitter (a sweep of VHF and UHF, then a fine one round the strongest), or fox-hunt
// on the current frequency (the signal big, with its peak) ----
static int hunt_mode;			// 0 find, 1 fox
static int hunt_win, hunt_fine, hunt_seen;
static uint32_t hunt_best_hz, hunt_found_hz;
static int16_t hunt_best, hunt_found = -200, fox_peak = -200;
#define HUNT_STEP 100000u		// coarse: 41 points 100 kHz apart = 4.1 MHz a window, the whole of 136-174 + 400-480 in about 12 s
#define HUNT_WIN (41u * HUNT_STEP)
#define HUNT_VHF ((38000000u + HUNT_WIN - 1) / HUNT_WIN)	// windows over 136-174
#define HUNT_WINS (HUNT_VHF + (80000000u + HUNT_WIN - 1) / HUNT_WIN)	// and 400-480 MHz
static uint32_t hunt_center(int w)
{
	if (w < (int)HUNT_VHF) return 136000000u + HUNT_WIN / 2 + (uint32_t)w * HUNT_WIN;
	return 400000000u + HUNT_WIN / 2 + (uint32_t)(w - (int)HUNT_VHF) * HUNT_WIN;
}
static void hunt_start(void) { hunt_win = 0; hunt_fine = 0; hunt_best = -200; scope_start(hunt_center(0), HUNT_STEP); hunt_seen = scope_pass(); }
// 1.5 (Discord, Eric): what the fine sweeps found, the strongest first: up to six frequencies with the strongest reading
// of each (one within 15 kHz of another is the same signal); 1-6 listens there, * clears the list
static struct { uint32_t hz; int16_t dbm; } hunt_list[6];
static int hunt_n;
static void hunt_note(uint32_t hz, int dbm)
{
	int i = 0;
	while (i < hunt_n && (hz > hunt_list[i].hz ? hz - hunt_list[i].hz : hunt_list[i].hz - hz) > 15000u) i++;
	if (i < hunt_n) { if (dbm > hunt_list[i].dbm) { hunt_list[i].dbm = (int16_t)dbm; hunt_list[i].hz = hz; } }
	else if (hunt_n < 6) { hunt_list[hunt_n].hz = hz; hunt_list[hunt_n].dbm = (int16_t)dbm; hunt_n++; }
	else if (dbm > hunt_list[5].dbm) { hunt_list[5].hz = hz; hunt_list[5].dbm = (int16_t)dbm; }
	for (int a = 1; a < hunt_n; a++)
		for (int b = a; b > 0 && hunt_list[b].dbm > hunt_list[b - 1].dbm; b--) { __typeof__(hunt_list[0]) t = hunt_list[b]; hunt_list[b] = hunt_list[b - 1]; hunt_list[b - 1] = t; }
}
static void hunt_draw(int full)
{
	char t[80], *p;
	if (full) {
		app_title("Hunt");
		gfx_text_c(&f_tiny, SAFE_W / 2, 278, hunt_mode ? "#: find mode   *: reset peak" : "OK 1-6: listen   *: clear   #: fox hunt", C_DIM, C_BG);	// 1.7: two lines, "att" written out
		gfx_text_c(&f_tiny, SAFE_W / 2, 293, "0: attenuator (for close by)", C_DIM, C_BG);
	}
	// 1.5: the card once; what changes is painted in place, each pixel once (it was cleared each time: issue #74)
	if (full) gfx_round(CARD_X, 52, CARD_W, 210, 14, C_CARD, C_BG);
	if (hunt_mode) {			// fox: the signal on this frequency (redrawn in place 5 times a second)
		int d = rf.dbm;
		if (d > fox_peak) fox_peak = (int16_t)d;
		p = put_freq(t, rv.hz, 4); put_s(p, rf_atten_on() ? " MHz  ATT" : " MHz");	// 1.5: the attenuator (0)
		if (full) gfx_text_c(&f_small, SAFE_W / 2, 60, t, C_DIM, C_CARD);
		p = put_s(t, d < 0 ? "-" : ""); put_u(p, (uint32_t)(d < 0 ? -d : d), 1, ' ');
		int nw = gfx_text_w(&f_freq, t), uw = gfx_text_w(&f_small, " dBm"), x0 = SAFE_W / 2 - (nw + uw) / 2;
		{ gfx_item_t it[2] = { { &f_freq, (int16_t)x0, 90, d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_TEXT, t }, { &f_small, (int16_t)(x0 + nw), 108, C_DIM, " dBm" } };
		  gfx_text_panel(14, 88, 192, 46, C_CARD, it, 2); }
		int w = (d + 130) * 190 / 90; if (w < 0) w = 0; if (w > 190) w = 190;
		int pw = (fox_peak + 130) * 190 / 90; if (pw < 0) pw = 0; if (pw > 190) pw = 190;
		{	// the bar and the peak mark, a row at a time
			color_t row[192], bc = d > -80 ? C_GREEN : d > -105 ? C_ORANGE : C_TEAL;
			for (int y = 154; y < 188; y++) {
				for (int x = 0; x < 192; x++) {
					int bx = x - 1;		// (the bar from x 15, the row from x 14)
					color_t c = C_CARD;
					if (y >= 160 && y < 182 && bx >= 0 && bx < 190) c = bx < w ? bc : C_GROUP;
					if (pw > 0 && y >= 156 && y < 186 && bx >= pw - 2 && bx < pw + 1) c = C_RED;
					row[x] = c;
				}
				gfx_row(14, y, row, 192);
			}
		}
		p = put_s(t, "Peak "); p = put_s(p, fox_peak < 0 ? "-" : ""); p = put_u(p, (uint32_t)(fox_peak < 0 ? -fox_peak : fox_peak), 1, ' '); put_s(p, " dBm");
		gfx_text_box(&f_small, 14, 198, 192, 22, SAFE_W / 2 - gfx_text_w(&f_small, t) / 2 - 14, 2, t, C_TEXT, C_CARD);
		return;
	}
	{ const char *h = hunt_fine ? (rf_atten_on() ? "FINE SWEEP  ATT" : "FINE SWEEP") : (rf_atten_on() ? "SWEEPING VHF + UHF  ATT" : "SWEEPING VHF + UHF"); gfx_text_box(&f_tiny, 14, 56, 192, 16, 0, 2, h, C_DIM, C_CARD); }
	int done = hunt_fine ? (int)HUNT_WINS : hunt_win, dw = done * 190 / (int)HUNT_WINS;
	if (dw > 0) gfx_fill(15, 76, dw, 6, C_CYAN);
	if (dw < 190) gfx_fill(15 + dw, 76, 190 - dw, 6, C_GROUP);
	char t2[80]; gfx_item_t it[2]; int n = 1;
	if (hunt_found > -200) {
		p = put_freq(t, hunt_found_hz, 4); put_s(p, " MHz");
		it[0] = (gfx_item_t){ &f_med, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_med, t) / 2), 110, C_TEXT, t };
		p = put_s(t2, hunt_found < 0 ? "-" : ""); p = put_u(p, (uint32_t)(hunt_found < 0 ? -hunt_found : hunt_found), 1, ' '); put_s(p, " dBm, strongest heard");
		it[1] = (gfx_item_t){ &f_small, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_small, t2) / 2), 146, hunt_found > -90 ? C_GREEN : C_DIM, t2 }; n = 2;
	} else if (hunt_best > -100) {		// something well over the noise already
		p = put_s(t, "Strongest so far "); put_freq(p, hunt_best_hz, 3);
		it[0] = (gfx_item_t){ &f_small, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_small, t) / 2), 120, C_ORANGE, t };
	} else it[0] = (gfx_item_t){ &f_small, (int16_t)(SAFE_W / 2 - gfx_text_w(&f_small, "Waiting for a nearby radio") / 2), 120, C_DIM, "Waiting for a nearby radio" };
	gfx_text_panel(10, 100, 200, 70, C_CARD, it, n);
	if (hunt_n) {				// 1.5: the list, each box painted once (it covers the two lines below)
		gfx_text_box(&f_tiny, 14, 182, 192, 16, 0, 0, "Found, strongest first", C_DIM, C_CARD);
		for (int i = 0; i < 6; i++) {		// the key's digit dim, then the frequency and the reading
			char n[2] = { (char)('1' + i), 0 }, c[32], *q = c;
			int x = 14 + (i & 1) * 96, y = 198 + (i >> 1) * 16, d = i < hunt_n ? hunt_list[i].dbm : 0;
			q = put_freq(q, i < hunt_n ? hunt_list[i].hz : 0, 3); *q++ = ' ';
			q = put_s(q, d < 0 ? "-" : ""); put_u(q, (uint32_t)(d < 0 ? -d : d), 1, ' ');
			gfx_item_t it[2] = { { &f_tiny, (int16_t)x, (int16_t)y, C_DIM, n }, { &f_tiny, (int16_t)(x + 11), (int16_t)y, C_TEXT, c } };
			gfx_text_panel(x, y, 96, 16, C_CARD, it, i < hunt_n ? 2 : 0);
		}
	} else if (full) {
		gfx_text_c(&f_tiny, SAFE_W / 2, 190, "Key up a radio close by: it shows", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 206, "here as the strongest signal", C_DIM, C_CARD);
	}
}
static void hunt_tick(void)		// a sweep finished: the next window, then the fine sweep round the best
{
	if (scope_pass() == hunt_seen) return;
	hunt_seen = scope_pass();
	int best = 0, sum = 0;
	for (int i = 0; i < SCOPE_N; i++) { sum += scope_dbm[i]; if (scope_dbm[i] > scope_dbm[best]) best = i; }
	int avg = sum / SCOPE_N, peak = scope_dbm[best];
	uint32_t hz = scope_center() + (uint32_t)((best - SCOPE_N / 2) * (int)scope_step());
	if (hunt_fine) {			// the fine sweep's peak is the answer; then round again
		hunt_found = (int16_t)peak; hunt_found_hz = hz;
		if (peak > -105) hunt_note(hz, peak);	// 1.5: the list (a reading in the noise is not one)
		hunt_start();
	} else {
		// the strongest reading of the whole sweep wins: a radio close by overloads the front end, so it also shows
		// (weaker) all over the band, and the first window that "stands out" was often the wrong one
		(void)avg;
		if (peak > hunt_best) { hunt_best = (int16_t)peak; hunt_best_hz = hz; }
		if (++hunt_win < (int)HUNT_WINS) scope_start(hunt_center(hunt_win), HUNT_STEP);
		else if (hunt_best > -120) { hunt_fine = 1; scope_start(hunt_best_hz, 5000); }	// +-100 kHz round it
		else hunt_start();		// nothing above the noise: round again
		hunt_seen = scope_pass();
	}
	if (screen == S_APP && app_id == A_HUNT) hunt_draw(0);
}

#include "boot.h"
// ---- Text: DMR texts in DMR, WaveX texts (UV-32 / AR-5RM) otherwise; multi-tap typing ----
static char tx_comp[51]; static int tx_clen, tx_tapkey = -1, tx_tapi; static uint32_t tx_tap_ms;
// the line being typed (Text, Chats): its rounded box painted once, the end of the text and the cursor in it (typing
// redraws only this, not the texts above)
static void compose_draw(const char *empty)
{
	const char *s = tx_comp;
	while (*s && gfx_text_w(&f_small, s) > 190) s++;
	int w = gfx_text_w(&f_small, s);
	gfx_item_t it[2] = { { &f_small, 14, 262, tx_clen ? C_TEXT : C_DIM, tx_clen ? s : empty }, { &f_small, (int16_t)(14 + w), 261, C_BLUE, "|" } };
	gfx_text_round(CARD_X, 256, CARD_W, 32, 12, C_CARD, C_BG, it, tx_clen ? 2 : 1);
}
static void text_draw(int full)
{
	char t[80], *p;
	int dmr = rv.mode == 1;
	if (full) {
		{ char tt[80], *tp = put_freq(tt, rv.hz, 3); put_s(tp, dmr ? " DMR" : " MHz"); app_title(tt); }	// the frequency texts go out on, not just "Text"
		gfx_text_c(&f_tiny, SAFE_W / 2, 294, dmr ? (radio_dst_group() ? "OK: send to the talk group   *: delete" : "OK: send to the private ID   *: delete") : "OK send   * # delete   P1 P2 quick texts", C_DIM, C_BG);	// 1.7 (GitHub #75): a private channel's
	}
	gfx_fill(0, 50, SAFE_W, 200, C_BG);
	if (!dmr && wxt.syncs) {		// what the receiver made of what it heard (for checking with another radio)
		p = put_s(t, "Heard "); p = put_u(p, wxt.syncs, 1, ' '); p = put_s(p, "   good "); p = put_u(p, wxt.good, 1, ' ');
		p = put_s(p, "   bad "); put_u(p, wxt.bad, 1, ' ');
		gfx_text_c(&f_tiny, SAFE_W / 2, 50, t, C_DIM, C_BG);
	}
	int y = 246;
	int n = dmr ? dmr_nmsg : wxt.n;
	if (!n) {
		empty_card_at(60, IC_CHAT, C_GREEN, "No texts yet", dmr ? "Texts to and from this talk group" : "Texts with WaveX UV-32 and",
			      dmr ? "show up here" : "AR-5RM radios on this frequency");
	}
	for (int i = n - 1; i >= 0 && y > 60; i--) {
		const char *s; int mine, st = 0;
		if (dmr) { s = dmr_msgs[i].text; mine = dmr_msgs[i].mine; }
		else { s = wxt.log[i].t; mine = wxt.log[i].st != WX_GOT; st = wxt.log[i].st; }
		char ln[3][52];
		int lines = text_wrap(s, ln), w = 0;
		for (int l = 0; l < lines; l++) { int lw = gfx_text_w(&f_tiny, ln[l]); if (lw > w) w = lw; }
		w += 16;
		int h = lines * 16 + 8;
		if (mine && !dmr) {
			const char *cap = st == WX_OK ? "Delivered" : st == WX_FAIL ? "Not delivered" : "Sending...";
			gfx_text_r(&f_tiny, 214, y - 12, cap, st == WX_FAIL ? C_RED : C_DIM, C_BG);
			y -= 14;
		} else if (!mine) {
			p = put_s(t, "From ");
			if (dmr) put_u(p, dmr_msgs[i].src, 1, ' '); else put_u(p, wxt.log[i].from, 1, ' ');
			gfx_text(&f_tiny, 10, y - 12, t, C_DIM, C_BG);
			y -= 14;
		}
		y -= h;
		if (y < 68) break;
		int x = mine ? 214 - w : 6;
		gfx_round(x, y, w, h, 10, mine ? C_BLUE : C_GROUP, C_BG);
		for (int l = 0; l < lines; l++) gfx_text(&f_tiny, x + 8, y + 4 + l * 16, ln[l], mine ? C_WHITE : C_TEXT, mine ? C_BLUE : C_GROUP);
		y -= 6;
	}
	compose_draw(dmr ? "Type a DMR text" : "Type a text");
}
static void text_key(int k)
{
	if (k >= K_0 && k <= K_9) {
		int d = k - K_0;
		const char *set = taps[d];
		int n = (int)strlen(set);
		if (d == tx_tapkey && tx_tap_ms < 1000 && tx_clen) { tx_tapi = (tx_tapi + 1) % n; tx_comp[tx_clen - 1] = set[tx_tapi]; }
		else if (tx_clen < 50) { tx_tapi = 0; tx_comp[tx_clen++] = set[0]; tx_comp[tx_clen] = 0; }
		tx_tapkey = d; tx_tap_ms = 0;
		compose_draw("");	// (only the line typed: the texts above don't blink)
		return;
	}
	tx_tapkey = -1;
	if (k == K_P1 || k == K_P2) {		// quick texts, one after another
		static const char *const quick[] = { "OK", "YES", "NO", "ON MY WAY", "CALL ME", "WHERE ARE YOU?", "BE RIGHT BACK", "ALL GOOD", "73" };
		static int qi = -1; int nq = (int)(sizeof quick / sizeof quick[0]);
		qi = k == K_P2 ? (qi + 1) % nq : (qi + nq - 1) % nq;
		strcpy(tx_comp, quick[qi]); tx_clen = (int)strlen(tx_comp);
		compose_draw(""); return;
	}
	if ((k == K_STAR || k == K_HASH) && tx_clen) { tx_comp[--tx_clen] = 0; compose_draw(rv.mode == 1 ? "Type a DMR text" : "Type a text"); return; }	// both delete (the polarity finds itself)
	if (k == K_OK && tx_clen) {
		// keypad letters are upper case; the other radios show them as typed
		if (radio_text_send(tx_comp)) { tx_clen = 0; tx_comp[0] = 0; text_draw(0); }
		else toast(radio_tx_why()[0] ? radio_tx_why() : "Still sending the last one");
		return;
	}
}

// ---- tools: key test, battery, about ----

static const char *const key_names[K_COUNT] = { "", "0", "1", "2", "3", "4", "5", "6", "7", "8", "9", "*", "#",
	"OK", "Back", "Up", "Down", "P1", "P2", "SK1", "SK2", "PTT" };
static uint32_t keys_seen;
static int key_now;
static void keytest_draw(void)
{
	app_title("Key test");
	for (int k = 1; k < K_COUNT; k++) {
		int i = k - 1, x = 8 + (i % 4) * 52, y = 54 + (i / 4) * 36;
		color_t c = k == key_now ? C_GREEN : (keys_seen >> k) & 1 ? C_BLUE : C_CARD;
		gfx_round(x, y, 48, 31, 10, c, C_BG);
		gfx_text_c(&f_small, x + 24, y + 7, key_names[k], C_TEXT, c);
	}
	gfx_text_c(&f_tiny, SAFE_W / 2, 284, "Blue: worked   Back 3 times: exit", C_DIM, C_BG);
}

static uint32_t raw_ms;
void ui_key_raw(int k)
{
	if (k != raw_key) { raw_key = k; raw_ms = 0; lock_fired = 0; }
	if (screen != S_APP || app_id != A_KEYTEST) return;
	if (k != key_now) { key_now = k; if (k) keys_seen |= 1u << k; keytest_draw(); }
}

// ---- lists: iOS grouped rows (channels, zones, weather) ----
// 1.7: a thin bar at the right of a list that has more rows than the screen shows: how long the list is and where in it
// the rows on screen are (there was nothing to say that DMR & digital has 17 rows below its first five). Each pixel
// painted once (issue #74)
static void app_leave(void);
#include "legacy/extras.inc"
#include "legacy/cwb.inc"

// ---- channels and zones ----
static int ch_zone;
static void ch_row(int i, char *a, char *b)
{
	const chan_t *c = zone_chan(ch_zone, i);
	strncpy(a, c->name, 16); a[16] = 0;	// 1.7: the whole name (11 letters were shown, with nothing to say the rest was cut)
	char *p = put_freq(b, c->rx, 3);
	static const char *const dtag[9] = { "", " DMR", " NXDN", " P25", " NX96", " dPMR", " YSF", " M17", " DS" };	// EA7JRS: which mode (it showed " D"); 1.7: dPMR, NXDN96
	// 1.7: the name first: a mode tag that would cut it is left out ("NXDN N..  441.200 NXDN"; the home screen shows the mode)
	if (c->digital && gfx_text_w(&f_small, a) + gfx_text_w(&f_small, b) + gfx_text_w(&f_small, dtag[c->digital <= 8 ? c->digital : 5]) + 10 <= 188)
		p = put_s(p, dtag[c->digital <= 8 ? c->digital : 5]);
	if (radio_chan_skip(ch_zone, i)) put_s(p, "  skip");	// 1.3: left out of scans (4 changes it)
}
// 1.1.3: the zones the list shows (zmap): WaveX's own unless Settings hides it, Memories and Repeaters only with
// channels in them (GitHub #18: the zones that come with WaveX should go), old radio zones unless hidden (radio.c)
static uint8_t zmap[200]; static int zmap_n;
static int zone_shown(int z) { if (z == 0) return !ui_setting(SET_ZWX)->v; if (z == 1 || z == 2) return zone_len(z) > 0; return 1; }
int ui_zone_shown(int z) { return zone_shown(z); }	// 1.4.1: the PC lists the zones as the ZONES app does
static void zmap_build(void) { zmap_n = 0; for (int z = 0; z < zone_count() && zmap_n < 200; z++) if (zone_shown(z)) zmap[zmap_n++] = (uint8_t)z; if (!zmap_n) zmap[zmap_n++] = 0; }
static int zmap_pos(int z) { for (int i = 0; i < zmap_n; i++) if (zmap[i] == z) return i; return 0; }
static int zmap_step(int z, int d) { zmap_build(); int p = zmap_pos(z); return zmap[(p + d + zmap_n) % zmap_n]; }
static void zone_row(int i, char *a, char *b)
{
	int z = i < zmap_n ? zmap[i] : 0;
	strncpy(a, zone_name(z), 14); a[14] = 0;
	char *p = put_u(b, (uint32_t)zone_len(z), 1, ' ');
	put_s(p, zone_is_codeplug(z) ? " ch  old" : " ch");
}
// 1.3: channel mode. A box at the left of each zone: ticked (0 in the list), the zone is one of those Up / Down and
// the knob run through on the home screen, and that "My zones" scans
#define ZTICK_W 14
static void zone_tick_icon(int i, int x, int y, color_t bg)
{
	int z = i < zmap_n ? zmap[i] : 0;
	int checked = radio_zone_ch(z);
	color_t row[ZTICK_W];
	for (int line = 0; line < ZTICK_W; line++) {
		int edge = line < ZTICK_W / 2 ? line : ZTICK_W - 1 - line;
		gfx_round_row(row, ZTICK_W, 4, edge, checked ? C_GREEN : C_DIM, bg);
		if (!checked && edge >= 2) gfx_round_row(row + 2, ZTICK_W - 4, 3, edge - 2, bg, C_DIM);
		if (checked) {
			for (int k = 0; k < 3; k++) if (line == 7 + k || line == 8 + k) row[3 + k] = row[4 + k] = C_BG;
			for (int k = 0; k < 5; k++) if (line == 8 - k || line == 9 - k) row[6 + k] = row[7 + k] = C_BG;
		}
		gfx_row(x, y + line, row, ZTICK_W);
	}
}
static void zones_list_set(int sel) { list_set(&active_list, zmap_n, sel, zone_row); active_list.icon = zone_tick_icon; active_list.icon_width = ZTICK_W; }
static char ch_title[24];
static int ch_edit, ch_tap = -1, ch_tapi; static char ch_name[12]; static uint32_t ch_tap_ms;
static void channels_open(int z)
{
	ch_zone = z;
	list_set(&active_list, zone_len(z), z == radio_zone() && !radio_is_vfo() ? radio_index() : 0, ch_row);
	strncpy(ch_title, zone_name(z), 16); ch_title[16] = 0;
}
static void channels_draw(void)
{
	if (ch_edit) { app_title("Rename"); gfx_round(CARD_X, 120, CARD_W, 40, 12, C_CARD, C_BG); gfx_text(&f_med, 16, 128, ch_name[0] ? ch_name : "", C_TEXT, C_CARD);
		gfx_fill(16 + gfx_text_w(&f_med, ch_name) + 1, 130, 2, 20, C_BLUE);
		gfx_text_c(&f_tiny, SAFE_W / 2, 180, "Letters on 2-9, 0 space", C_DIM, C_BG); gfx_text_c(&f_tiny, SAFE_W / 2, 196, "OK: save   Back: delete / leave", C_DIM, C_BG); return; }
	list_draw(&active_list, ch_title, ch_zone == ZONE_MEM ? (active_list.count ? (dmr_offer[0] ? "8: save the shared channel" : "OK: listen   *: delete   #: rename   0: share   4: scan skip") : "Tools > Save VFO adds channels")	// 1.7: the keys written out (two lines)
		: zone_is_mine(ch_zone) ? (active_list.count ? "OK: listen   #: edit   5: add   *: delete   2 8: move" : "5: add a channel here") : ch_zone == 0 ? "OK: listen   4: scan skip   1: find" : "OK: listen   P1 P2: zone   1: find");
	if (!active_list.count) empty_card(IC_CHANNELS, C_GREEN, "No channels yet", ch_zone == ZONE_MEM ? "Tools > Save VFO keeps what you hear" : zone_is_mine(ch_zone) ? "5 adds the one the radio is on" : "This zone is empty");	// 1.7: it was a blank page
}
static int zdel_z = -1;		// 1.1.3: * twice deletes a zone of yours (the second within 3 s: del_ms)
// 1.3: one of your zones renamed on the radio (7 in the zone list): letters on the keys as for a channel's name
static int zr_on, zr_z; static char zr_buf[17];
static void multitap(char *s, int max, int k);
static void zren_draw(void)
{
	char t[80], *p = put_s(t, zr_buf); put_s(p, "_");
	app_title("Zone name");
	gfx_round(CARD_X, 70, CARD_W, 70, 14, C_CARD, C_BG);
	gfx_text_c(gfx_text_w(&f_med, t) <= CARD_W - 16 ? &f_med : &f_small, SAFE_W / 2, 94, t, C_TEXT, C_CARD);
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, "0-9: letters   #: delete", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 278, "OK: save   Back: leave it", C_DIM, C_BG);
}
static const char *zone_hint(void)
{
	int z = active_list.count && active_list.selected < zmap_n ? zmap[active_list.selected] : -1;
	return z >= 0 && zone_is_mine(z) ? (zdel_z == z ? "* again: delete this zone" : "OK: open   0: tick   #: new zone   *: delete   7: rename")	// 1.7: written out (two lines)
		: z >= 0 && zone_is_codeplug(z) ? "OK: open   0: tick   5: copy to my zones" : "OK: open   0: tick   #: new zone";
}
static void zones_draw(void)
{
	if (zr_on) { zren_draw(); return; }
	list_draw(&active_list, "Zones", zone_hint());
}

// ---- scan ----
static void scan_draw_part(int full)
{
	char t[80], *p;
	if (full) {
		app_title("Scan");
		gfx_round(83, 58, 54, 54, 14, C_RED, C_BG);
		gfx_icon(95, 70, icons[IC_SCAN], ICON_SIZE, C_WHITE, C_RED);
		gfx_text_c(&f_tiny, SAFE_W / 2, 270, "OK: start / stop   Up Dn: next", C_DIM, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 286, "Home: # scan, * skips a channel", C_DIM, C_BG);
	}
	gfx_round(CARD_X, 124, CARD_W, 130, 14, C_CARD, C_BG);
	if (radio_is_vfo()) { p = put_s(t, "VFO band, "); p = put_s(p, v_step[ui_setting(SET_STEP)->v]); put_s(p, " steps"); }
	else { p = put_s(t, "Zone "); strncpy(p, zone_name(radio_zone()), 14); p[14] = 0; }
	gfx_text(&f_small, 16, 132, t, C_DIM, C_CARD);
	gfx_text(&f_med, 16, 156, rv.name, C_TEXT, C_CARD);
	put_freq(t, rv.hz, 4);
	gfx_text(&f_big, 16, 182, t, rv.rx ? C_GREEN : C_TEXT, C_CARD);
	p = put_s(t, radio_scanning() ? (rv.rx ? "Stopped on a signal" : "Scanning...") : "Not scanning");
	gfx_text(&f_small, 16, 222, t, radio_scanning() ? (rv.rx ? C_GREEN : C_ORANGE) : C_DIM, C_CARD);
}

#include "legacy/scope.inc"	// the band scope

#include "legacy/weather.inc"	// the Weather app and SAME

// The mode button (SK1, the first below PTT): Channel -> VFO FM -> SSB -> P25 -> DMR -> NXDN -> NXDN96 -> YSF -> M17 ->
// D-STAR -> dPMR -> Channel (1.1.3: the whole 1.1.1 cycle again; 1.1.2 had cut it to four modes).
// Each step keeps the frequency; the VFO's mode is Settings > Mode, so it is saved like any setting.
static int chan_zone(void)	// a zone with channels: the radio's own, else the first that has any; -1 none
{
	if (zone_len(radio_zone())) return radio_zone();
	for (int z = 0; z < zone_count(); z++) if (zone_len(z)) return z;
	return -1;
}
static void ch_note(void)	// 1.3: "CH" and the zone: the step of the mode button's round that is the channels
{
	char t[40], *p = put_s(t, "CH  "); strncpy(p, zone_name(radio_zone()), 16); p[16] = 0;
	toast_c(t, C_TEAL);
}
static void to_channels(void)
{
	int z = chan_zone();
	ui_setting(SET_MODE)->v = 0; settings_apply(SET_MODE);	// the VFO keeps FM for next time
	if (z < 0) { toast("No channels loaded"); return; }
	if (z == radio_zone()) radio_toggle_vfo(); else radio_select(z, 0);
}
static void mode_button(void)
{
	int was = 0, entered = 0;
	if (rv.scan) radio_scan(0);
	if (!radio_is_vfo()) {				// a channel: the VFO in FM on its frequency, clean (1.3)
		entered = 1;
		was = vfo_clean();
		ui_setting(SET_MODE)->v = 0;
		radio_set_dmr(0, ui_setting(SET_CC)->v, ui_setting(SET_TS)->v + 1, TG_OF(ui_setting(SET_TG)->v));	// (on a channel: no retune)
		saved.v[SET_MODE] = 0; settings_dirty();
		radio_toggle_vfo();
	} else {
		// 1.1.3: every mode again, as in 1.1.1 (1.1.2's short cycle hid YSF, M17, D-STAR, dPMR and SSB: GitHub #12):
		// FM, AM (1.3), SSB, P25, DMR, NXDN, NXDN96, YSF, M17, D-STAR, dPMR, then back to the channels
		static const int8_t next[11] = { 10, 2, 4, 1, 6, -1, 7, 8, 5, 3, 9 };	// by Settings' Mode value
		int m = ui_setting(SET_MODE)->v;
		int nx = m >= 0 && m < 11 ? next[m] : 0;
		if (rf_is_air(rv.hz)) nx = -1;		// 1.3.1: the air band is AM only (the radio hears it as AM in any mode): back to the channels
		if (nx < 0) { to_channels(); home_draw(); if (!radio_is_vfo()) ch_note(); return; }
		ui_setting(SET_MODE)->v = (uint8_t)nx;
		settings_apply(SET_MODE);
	}
	home_draw();			// the mode pill shows the new mode: no pop-up over the card
	vfo_clean_note(was);
	// 1.3.1 (video IMG_0029): just onto the VFO from a channel: how to get back (a press here steps the mode)
	if (entered && !was && radio_is_vfo() && !ui_setting(SET_SK1L)->v)
		toast(rf_is_air(rv.hz) ? "VFO. SK1 again: the channel" : "VFO. Hold SK1: the channel");
}

// ---- 1.1.2: sides A and B, as on the UV-32. * swaps them; each side keeps its own channel or VFO (frequency and
// mode). The side not in use shows in the small card on the home screen and is the one dual watch looks at.
// Kept in saved.x[140..150]: [140] 0xB1 when set, [141] 1 = VFO, [142] zone, [143..144] channel, [145..148] VFO Hz,
// [149] VFO mode, [150] 1 while B is in use
static void side_show_other(void)	// the other side's frequency and name to the home card and dual watch
{
	if (saved.x[140] != 0xB1) return;
	uint32_t hz; memcpy(&hz, &saved.x[145], 4);
	int z = saved.x[142], i = saved.x[143] | saved.x[144] << 8;
	if (saved.x[141] && !hz) return;
	radio_set_b_side(saved.x[141], z, i, hz, saved.x[149]);	// (its whole state, for dual watch: radio.c)
}
static void ab_swap(void)
{
	if (rv.scan) radio_scan(0);
	// what this side is on now
	uint8_t was_vfo = (uint8_t)radio_is_vfo(), was_z = (uint8_t)radio_zone(), was_mode = (uint8_t)ui_setting(SET_MODE)->v;
	int was_i = radio_index(); uint32_t was_hz = rv.hz;
	// the other side (first time: the dual watch channel, so B starts somewhere useful)
	int vfo, z, i, mode; uint32_t hz;
	if (saved.x[140] == 0xB1) { vfo = saved.x[141]; z = saved.x[142]; i = saved.x[143] | saved.x[144] << 8; memcpy(&hz, &saved.x[145], 4); mode = saved.x[149]; }
	else { vfo = 0; z = 0; i = saved.b_idx < 40 ? saved.b_idx : 11; hz = 0; mode = 0; }
	if (vfo || z >= zone_count() || i >= zone_len(z)) {
		if (!hz) hz = rv.hz;
		ui_setting(SET_MODE)->v = mode <= 10 ? mode : 0; settings_apply(SET_MODE);
		radio_vfo(hz);
	} else {
		radio_select(z, i);
	}
	saved.x[140] = 0xB1; saved.x[141] = was_vfo; saved.x[142] = was_z;
	saved.x[143] = (uint8_t)was_i; saved.x[144] = (uint8_t)(was_i >> 8); memcpy(&saved.x[145], &was_hz, 4); saved.x[149] = was_mode;
	saved.x[150] = side_b_now() ? 0 : 1;
	settings_dirty();
	side_show_other();
	home_draw();
	toast(side_b_now() ? "Side B" : "Side A");
}
// * on the home screen: a press swaps A and B (on release), a hold (0.8 s) is the monitor, as before
static int star_wait, star_fired;
static void star_tick(uint32_t ms)
{
	static uint32_t t;
	if (!star_wait) { t = 0; return; }
	if (screen != S_HOME) { star_wait = 0; return; }
	if (raw_key == K_STAR) {
		if (!star_fired && (t += ms) >= 800) { star_fired = 1; radio_monitor(!radio_monitoring()); home_pills(); }
		return;
	}
	star_wait = 0;
	if (!star_fired) ab_swap();
}

// ---- dual watch ----
// 1.3 (GitHub #30): the side watched is the home screen's other side (the one * swaps to: any channel of any zone, or
// a VFO frequency), where the app had a WaveX zone channel of its own. Up / Down step it through its zone, P1 / P2
// through the zones. Dual watch stays on over power-off (saved.x[136]).
static int dual_b = 11;		// WaveX zone index for the other side until one has been chosen (GMRS 1)
static void side_show_other(void);
static int zone_shown(int z);
static void other_get(int *vfo, int *z, int *i, uint32_t *hz)
{
	if (saved.x[140] == 0xB1) { *vfo = saved.x[141]; *z = saved.x[142]; *i = saved.x[143] | saved.x[144] << 8; memcpy(hz, &saved.x[145], 4); }
	else { *vfo = 0; *z = 0; *i = dual_b; *hz = 0; }
	if (!*vfo && (*z >= zone_count() || *i >= zone_len(*z))) { *z = 0; *i = dual_b; }	// (a zone or channel that has gone)
}
static void other_put(int vfo, int z, int i, uint32_t hz)
{
	if (saved.x[140] != 0xB1) { saved.x[149] = 0; saved.x[150] = 0; }	// the first other side: this side is A
	if (!vfo) hz = zone_chan(z, i)->rx;
	saved.x[140] = 0xB1; saved.x[141] = (uint8_t)(vfo != 0); saved.x[142] = (uint8_t)z;
	saved.x[143] = (uint8_t)i; saved.x[144] = (uint8_t)(i >> 8); memcpy(&saved.x[145], &hz, 4);
	if (!vfo && z == 0) { dual_b = i; saved.b_idx = (uint8_t)i; }
	settings_dirty();
	side_show_other();
}
static void dual_set(int on) { radio_dual(on); saved.x[136] = (uint8_t)(on != 0); settings_dirty(); }
// a line for a panel: the medium type when it fits in w, else the small one 3 px lower, cut with ".." (as text_fit)
static gfx_item_t fit_line(const font_t *f, int x, int y, char *s, int w, color_t fg)
{
	if (f == &f_med && gfx_text_w(f, s) > w) { f = &f_small; y += 3; }
	fit_dots(f, s, w);
	return (gfx_item_t){ f, (int16_t)x, (int16_t)y, fg, s };
}
static void dual_part(void)		// the card and the on / off line, each painted whole (no clear first: no blink)
{
	char t1[80], t2[80], t3[80], *p;
	int vfo, z, i; uint32_t hz;
	other_get(&vfo, &z, &i, &hz);
	int b = saved.x[150] == 1;		// this side is B (the other one is A)
	p = put_s(t1, rv.name); p = put_s(p, "  "); put_freq(p, rv.hz, 3);
	p = put_s(t2, b ? "SIDE A  " : "SIDE B  "); put_s(p, vfo ? "VFO" : zone_name(z));
	if (vfo) { p = put_freq(t3, hz, 4); put_s(p, " MHz"); }
	else { const chan_t *c = zone_chan(z, i); p = put_s(t3, c->name); p = put_s(p, "  "); put_freq(p, c->rx, 3); }
	gfx_item_t it[4] = { { &f_small, 16, 122, C_DIM, b ? "SIDE B  (this side)" : "SIDE A  (this side)" },
			     fit_line(&f_med, 16, 140, t1, 184, C_TEXT), fit_line(&f_small, 16, 174, t2, 184, C_TEAL), fit_line(&f_med, 16, 192, t3, 184, C_TEXT) };
	gfx_text_panel(CARD_X + 6, 120, CARD_W - 12, 116, C_CARD, it, 4);
	const char *s = radio_dual_on() ? "Dual watch ON" : "Dual watch off";
	gfx_text_box(&f_med, 0, 244, SAFE_W, 28, (SAFE_W - gfx_text_w(&f_med, s)) / 2, 2, s, radio_dual_on() ? C_GREEN : C_DIM, C_BG);
}
static void dual_draw(void)
{
	app_title("Dual watch");
	gfx_round(83, 54, 54, 54, 14, C_ORANGE, C_BG);
	gfx_icon(95, 66, icons[IC_DUAL], ICON_SIZE, C_WHITE, C_ORANGE);
	gfx_round(CARD_X, 116, CARD_W, 124, 14, C_CARD, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 274, "OK: on / off   Up Dn: its channel", C_DIM, C_BG);
	gfx_text_c(&f_tiny, SAFE_W / 2, 290, "P1 P2: its zone   * at home: swap", C_DIM, C_BG);
	dual_part();
}
static void dual_key(int k)
{
	int vfo, z, i; uint32_t hz;
	if (k == K_OK) { dual_set(!radio_dual_on()); return; }
	if (k != K_UP && k != K_DOWN && k != K_P1 && k != K_P2) return;
	other_get(&vfo, &z, &i, &hz);
	if (k == K_UP || k == K_DOWN) {
		if (vfo) {				// a VFO frequency: a step of the radio's step
			uint32_t st = step_hz[ui_setting(SET_STEP)->v];
			hz = k == K_UP ? hz + st : hz - st;
			if (hz < 16000000 || hz > rf_rx_max()) return;
		} else { int n = zone_len(z); if (n < 1) return; i = (i + (k == K_UP ? 1 : n - 1)) % n; }
	} else {					// the next zone that has channels (the zones the list shows)
		int zc = zone_count(), nz = vfo ? (k == K_P2 ? -1 : 0) : z;
		for (int n = 0; n < zc; n++) {
			nz = k == K_P2 ? (nz + 1) % zc : (nz + zc - 1) % zc;
			if (zone_shown(nz) && zone_len(nz) > 0) break;
		}
		if (nz < 0 || zone_len(nz) < 1) return;
		vfo = 0; z = nz; i = 0;
	}
	other_put(vfo, z, i, hz);
}


// ---- repeaters: nearest first (GPS), OK listens with the offset and tone set ----
static void rpt_row(int i, char *a, char *b)
{
	const chan_t *c = zone_chan(ZONE_RPT, i);
	int n = 0;
	while (c->name[n] && c->name[n] != ' ' && n < 7) { a[n] = c->name[n]; n++; }	// the callsign
	a[n] = 0;
	char *p = put_freq(b, c->rx, 3);
	p = put_s(p, c->tx > c->rx ? "+ " : "- ");
	uint32_t mi10 = (uint32_t)radio_repeater_km10(i) * 621 / 1000;	// 0.1 mile
	if (have_pos()) { p = put_u(p, mi10 / 10, 1, ' '); put_s(p, "mi"); }
	else if (c->rx_tone && !(c->rx_tone & 0x8000)) put_fix(p, c->rx_tone, 1);
}
static void repeaters_open(void)
{
	if (gps.fix) radio_sort_repeaters(gps.lat_e5, gps.lon_e5);
	else if (saved.last_lat != 0x7FFFFFFF) radio_sort_repeaters(saved.last_lat, saved.last_lon);
	list_set(&active_list, zone_len(ZONE_RPT), 0, rpt_row);
	active_list.small = 1;
}
static void repeaters_draw_part(int full)
{
	if (full) list_draw(&active_list, "Repeaters", "");
	if (!active_list.count) {
		gfx_round(CARD_X, 60, CARD_W, 120, 14, C_CARD, C_BG);
		gfx_text_c(&f_med, SAFE_W / 2, 78, "No repeaters yet", C_TEXT, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 110, "Load the ones for your area", C_DIM, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 126, "from wavexradio.com/dm32", C_CYAN, C_CARD);
		gfx_text_c(&f_tiny, SAFE_W / 2, 142, "(My radio > Repeaters)", C_DIM, C_CARD);
	}
	if (active_list.count) {			// the selected one's town and tone under the list
		const chan_t *c = zone_chan(ZONE_RPT, active_list.selected);
		char t[80], *p = put_s(t, c->name);
		if (c->rx_tone & 0x8000) { p = put_s(p, "  D"); uint16_t o = c->rx_tone & 0x1FF; *p++ = (char)('0' + (o >> 6 & 7)); *p++ = (char)('0' + (o >> 3 & 7)); *p++ = (char)('0' + (o & 7)); *p++ = c->rx_tone & 0x4000 ? 'I' : 'N'; *p = 0; }
		else if (c->rx_tone) { p = put_s(p, "  T"); put_fix(p, c->rx_tone, 1); }
		const char *hint = gps.fix ? "Nearest first   OK: listen and talk" : have_pos() ? "From your last GPS position" : "No position yet: listed by area";
		gfx_item_t items[2] = { { &f_tiny, SAFE_W / 2 - gfx_text_w(&f_tiny, t) / 2, 276, C_CYAN, t },
			{ &f_tiny, SAFE_W / 2 - gfx_text_w(&f_tiny, hint) / 2, 292, C_DIM, hint } };
		gfx_text_panel(0, 276, SAFE_W, 34, C_BG, items, 2);
	}
}
static void repeaters_draw(void) { repeaters_draw_part(1); }

// ---- recent: every signal heard ----
static void recent_row(int i, char *a, char *b)
{
	const recent_t *r = &recent[i];
	int h = r->hour;
	if (!ui_setting(SET_HOURS)->v) h = h % 12 ? h % 12 : 12;
	char *p = put_u(a, (uint32_t)h, 1, ' '); *p++ = ':'; p = put_u(p, r->minute, 2, '0'); *p++ = ' ';
	strncpy(p, r->name, 12); p[12] = 0;	// 1.7: the whole name (8 letters were kept)
	p = put_freq(b, r->hz, 3);
	// 1.7: how long it was heard, when the name still fits beside it ("12:30 2M CA..  146.520 1s")
	char d[12], *q = put_s(d, " "); q = put_u(q, r->secs, 1, ' '); put_s(q, "s");
	if (gfx_text_w(&f_small, a) + gfx_text_w(&f_small, b) + gfx_text_w(&f_small, d) + 10 <= 188) put_s(p, d);
}
static const char *recent_hint(void) { return recent_n ? (recent[active_list.selected].src ? "OK: go there   #: call this ID" : "OK: go to that frequency") : ""; }
static void recent_draw(void) { list_draw(&active_list, "Recent", recent_hint()); if (!recent_n) empty_card(IC_RECENT, C_ORANGE, "Nothing heard yet", "Signals the radio hears show here"); }

// ---- distance on the ground, flat-earth (fine for radio range): 0.1 miles ----
__attribute__((unused)) static uint32_t isqrt64(uint64_t v) { uint64_t r = 0, b = (uint64_t)1 << 62; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return (uint32_t)r; }
static void chats_open_dmr(const char *from, const char *text); static int chats_unread(void);
#include "legacy/inbox.inc"	// EA7JRS: MESSAGES and its Inbox

// ---- pager: POCSAG and FLEX pages on a pager frequency ----
// 1.2: DAPNET's 439.9875 (amateur paging, Europe and beyond) and the frequency you were on (tune the VFO to your local
// pager frequency, then open the app), and your channel back when the app closes, as APRS does (Discord: where is the
// POCSAG frequency?)
// FLEX (1600 bps, 2-level) is decoded on all of them: 169.650 is the Dutch P2000
static const uint32_t pager_hz[] = { 152007500, 152240000, 157450000, 158100000, 163250000, 169650000, 439987500, 0 };
#define NPAGER ((int)(sizeof pager_hz / sizeof pager_hz[0]))
static int pager_i, pg_moved, pg_pv, pg_pz, pg_pi; static uint32_t pg_ph;
static uint32_t pager_freq(int i) { return pager_hz[i] ? pager_hz[i] : pg_ph ? pg_ph : pager_hz[0]; }
static void pager_restore(void)
{
	if (!pg_moved) return;
	pg_moved = 0;
	if (rf.hz != pager_freq(pager_i)) return;	// tuned elsewhere meanwhile: leave it there
	if (pg_pv) radio_vfo(pg_ph); else radio_select(pg_pz, pg_pi);
}
static int page_view = -1;
static void pfx_load(void)	// the capcode filter: 1.5: x[46..48] the digits as a number (24 bits), x[49] how many (0: none)
{
	uint32_t v = xbits(46, 0, 24); uint8_t n = saved.x[49];
	if (n > 7 || v > 9999999u) { n = 0; v = 0; }
	pager_pfx = v; pager_pfxn = n;
}
static void pfx_key(int k)	// 0-9 add a digit (an eighth starts over), * takes one off, # clears
{
	uint32_t v = pager_pfx; int n = pager_pfxn;
	if (k >= K_0 && k <= K_9) { if (n >= 7) { v = 0; n = 0; } v = v * 10 + (uint32_t)(k - K_0); n++; }
	else if (k == K_STAR) { if (n) { v /= 10; n--; } }
	else { v = 0; n = 0; }
	pager_pfx = v; pager_pfxn = (uint8_t)n;
	xbits_set(46, 0, 24, v); saved.x[49] = (uint8_t)n; settings_dirty();
}
static void pager_row(int i, char *a, char *b)	// 1.6: the capcode, then the page on two lines (tall rows); its time on the right
{
	const page_t *pg = &pages[i];
	char *p = put_s(a, pg->baud == 16 ? "FLEX " : "RIC "); p = put_u(p, pg->ric, 1, ' '); *p++ = '\n';
	strncpy(p, pg->text, PAGER_TXT - 1); p[PAGER_TXT - 1] = 0;
	int h = pg->hour; if (!ui_setting(SET_HOURS)->v) h = h % 12 ? h % 12 : 12;
	p = put_u(b, (uint32_t)h, 1, ' '); *p++ = ':'; put_u(p, pg->minute, 2, '0');
}
static void pager_lines(void);
static void pager_draw(void)
{
	char t[80], *p;
	if (page_view >= 0 && page_view < npages) {
		const page_t *pg = &pages[page_view];
		app_title("Page");
		gfx_round(CARD_X, 52, CARD_W, 224, 14, C_CARD, C_BG);
		p = put_s(t, "RIC "); p = put_u(p, pg->ric, 1, ' '); p = put_s(p, pg->numeric ? "  numeric  " : "  text  "); p = put_u(p, (uint32_t)pg->baud * 100 + (pg->baud == 5 ? 12 : 0), 1, ' '); put_s(p, " bd");
		gfx_text(&f_small, 14, 60, t, C_DIM, C_CARD);
		int n = (int)strlen(pg->text), pitch = n <= 40 ? 30 : n <= 100 ? 21 : 17;	// the text, wrapped at words; long ones smaller
		const font_t *f = n <= 40 ? &f_med : n <= 100 ? &f_small : &f_tiny;
		const char *s = pg->text;
		for (int y = 90; *s && y + pitch <= 274; y += pitch) {
			int k = 0, sp = 0;
			for (; s[k] && k < 46; k++) {
				t[k] = s[k]; t[k + 1] = 0;
				if (gfx_text_w(f, t) > CARD_W - 20) break;
				if (s[k] == ' ') sp = k;
			}
			if (s[k] && s[k] != ' ' && sp) k = sp;		// not in the middle of a word
			if (!k) k = 1;
			t[k] = 0; gfx_text(f, 14, y, t, C_TEXT, C_CARD);
			s += k; while (*s == ' ') s++;
		}
		gfx_text_c(&f_tiny, SAFE_W / 2, 288, "Back: the list", C_DIM, C_BG);
		return;
	}
	list_draw(&active_list, "Pager  (receive only)", "");	// (GitHub point 43: what it is, and how pages get to it)
	if (!npages) empty_card(IC_PAGER, C_PURPLE, "Receives POCSAG and FLEX", "Sent by a paging network (DAPNET)");	// 1.7: (it was a pixel too wide)
	pager_lines();
}
static void pager_lines(void)		// the channel and the capcode filter under the list: each line painted whole
{
	char t[80], *p;
	p = put_freq(t, rv.hz, 4); p = put_s(p, pager_hz[pager_i] == 439987500 ? " DAPNET  syncs " : pager_hz[pager_i] == 169650000 ? " FLEX   syncs " : !pager_hz[pager_i] ? " yours  syncs " : " MHz   syncs "); put_u(p, pager_hz[pager_i] == 169650000 ? flex_syncs : pocsag_syncs, 1, ' ');
	line_c(&f_tiny, 272, 16, 274, t, C_CYAN);
	if (pager_pfxn) {	// the capcode filter: the digits typed, the rest as x
		p = put_s(t, "Capcode ");
		uint32_t d = 1; for (int i = 1; i < pager_pfxn; i++) d *= 10;
		for (int i = 0; i < 7; i++) { if (i < pager_pfxn) { *p++ = (char)('0' + pager_pfx / d % 10); d = d > 1 ? d / 10 : 1; } else *p++ = 'x'; }
		*p = 0;
		put_s(p, "   *: del  #: all");
		line_c(&f_tiny, 288, 22, 290, t, C_ORANGE);
	} else line_c(&f_tiny, 288, 22, 290, "P1 P2: channel   OK: read   0-9: filter", C_DIM);	// 1.7: with colons
}
static void pager_open(void)
{
	page_view = -1; pfx_load();
	if (!pg_moved) { pg_moved = 1; pg_pv = radio_is_vfo(); pg_pz = radio_zone(); pg_pi = radio_index(); pg_ph = rv.hz; }
	radio_vfo(pager_freq(pager_i));
	radio_decoders(DEC_PAGER);
	list_set(&active_list, npages, 0, pager_row); list_tall(&active_list);
}


// ---- contacts (1.7: contacts.inc, a page for each mode) ----
// DMR privacy (crypt.h) in saved.x: [64] type, [65..66] basic key, [67] key ID, [68..99] key (the PC page), [100] encrypt TX
void ui_crypt_apply(void)
{
	crypt_set(saved.x[64], (uint16_t)(saved.x[65] << 8 | saved.x[66]), saved.x[67], &saved.x[68], saved.x[100]);
}
void ui_reapply(void) { analog_apply(); ui_crypt_apply(); }
static int key_present(void) { for (int i = 0; i < 32; i++) if (saved.x[68 + i]) return 1; return 0; }
// 1.2.1: the standard DCS code in a 23-bit word the chip read off the air (0x69 / 0x6A), which can sit at any
// rotation and either way up, as the stock firmware's code search takes it. An inverted code is also some other
// code the right way up (D023I = D047N): "own", the channel's code, is tried first so the answer is in its terms.
// Returns the code (octal digits as a number, 0 none), *inv = inverted
#include "legacy/wx11.inc"
static void wp_multitap(char *s, int max, int k) { multitap(s, max, k); }	// 1.7: the waypoints' names (extras.inc)
static void wp_tap_reset(void) { mt_tap = -1; }
#include "legacy/gw.inc"		// APRS+: Reflectors, the gateways of hotspots and repeaters (Copyright (C) 2026 Manuel - EA7JRS)
static uint8_t chat_from_ct; static void chats_with(uint32_t peer, int group);	// (chats.inc: PR #162, a contact's chat from Contacts)
#include "legacy/contacts.inc"	// 1.7: Contacts, a page for each mode
#include "legacy/chats.inc"	// DMR chats, by person or talk group (PR #162, David Arroyo)
#include "ssdv.h"

// ---- SSTV. The picture (sstv.c) is drawn line by line as it comes, 220 x 176 below the title; it isn't kept
// in RAM (there is no room), so it stays only while this app is open. Its frequency is kept in saved.x[60..63]
// (u32 Hz, 0: the default 145.800, the ISS). Digits type another one ("4340" or "434*0" = 434.000), OK keeps it.
// 1.5: # opens the send page (sstvtx.inc): a picture sent on this frequency
#define SSTV_Y 52
static char sstv_buf[12]; static int sstv_typing, sstv_fresh;
static uint8_t sx_on;			// 1.5: the send page is up (sstvtx.inc)
static void sx_open(void); static int sx_key(int k); static void sx_draw(int full);
static uint32_t sstv_hz(void)
{
	uint32_t v; memcpy(&v, &saved.x[60], 4);
	return v >= 16000000 && v <= rf_rx_max() ? v : 145800000u;
}
void sstv_row(const uint16_t *px, int y0, int y1)	// (sstv.c) rows of the picture, straight to the panel
{
	if (y0 >= 0 && y1 <= SSTV_H) net_sstv_row(px, y0, y1);	// the computer's page too (Network on the cable)
	if (screen != S_APP || app_id != A_SSTV || sx_on || y0 < 0 || y1 > SSTV_H) return;
	disp_window(SAFE_X, SAFE_Y + SSTV_Y + y0, SSTV_W, y1 - y0);
	for (int y = y0; y < y1; y++) disp_push(px, SSTV_W);
}
static void sstv_status(void)		// below the picture: the mode and progress, the frequency or the typing
{
	char t[80], *p;
	if (sx_on) return;			// (1.5: the send page has that place)
	gfx_fill(0, SSTV_Y + SSTV_H, SAFE_W, 277 - SSTV_Y - SSTV_H, C_BG);
	if (sstv_typing) {
		p = put_s(t, sstv_buf); put_s(p, "_ MHz");
		gfx_text_c(&f_med, SAFE_W / 2, 236, t, C_TEXT, C_BG);
		gfx_text_c(&f_tiny, SAFE_W / 2, 262, "*: point  OK: keep  Back: erase", C_DIM, C_BG);
		return;
	}
	if (sstv_busy()) { p = put_s(t, sstv_mode()); p = put_s(p, "  "); p = put_u(p, (uint32_t)sstv_pct(), 1, ' '); put_s(p, "%"); }
	else if (sstv_mode()[0]) { p = put_s(t, sstv_mode()); p = put_s(p, "  pictures "); put_u(p, sstv_count(), 1, ' '); }
	else put_s(t, "Waiting for a picture");
	gfx_text_c(&f_small, SAFE_W / 2, 236, t, sstv_busy() ? C_GREEN : C_TEXT, C_BG);
	p = put_freq(t, rv.hz, 4); put_s(p, " MHz   0-9: frequency");
	gfx_text_c(&f_tiny, SAFE_W / 2, 262, t, C_DIM, C_BG);
}
static void sstv_draw(void)
{
	if (sx_on) { sx_draw(0); return; }	// 1.5
	if (sstv_fresh) {			// on opening: the whole page (the picture area too)
		sstv_fresh = 0;
		app_title("SSTV");
		gfx_fill(0, SSTV_Y, SSTV_W, SSTV_H, RGB(0, 0, 0));
		gfx_text_c(&f_small, SAFE_W / 2, SSTV_Y + 70, "The picture shows here", C_DIM, RGB(0, 0, 0));
		gfx_text_c(&f_tiny, SAFE_W / 2, SSTV_Y + 96, "Martin, Scottie, PD, Robot, SC2, B&W", C_DIM, RGB(0, 0, 0));
	} else {				// later (a toast gone): all but the picture
		gfx_fill(0, 0, SAFE_W, SSTV_Y, C_BG); status_bar();
		gfx_text_c(&f_big, SAFE_W / 2, 19, "SSTV", C_TEXT, C_BG);
		gfx_fill(0, 277, SAFE_W, SAFE_H - 277, C_BG);
	}
	gfx_text_c(&f_tiny, SAFE_W / 2, 282, "#: send a picture", C_DIM, C_BG);	// 1.5
	sstv_status();
}
static uint8_t st_moved, st_pv; static int st_pz, st_pi; static uint32_t st_ph;	// (bug 29) where the radio was
static void sstv_restore(void)	// leaving SSTV: back to the channel or VFO it was on (it stayed on the VFO at 145.800)
{
	if (!st_moved) return;
	st_moved = 0;
	if (rf.hz != sstv_hz()) return;	// tuned elsewhere meanwhile: left there
	if (st_pv) radio_vfo(st_ph); else radio_select(st_pz, st_pi);
}
static void sstv_open(void)
{
	sstv_typing = 0; sstv_fresh = 1; sx_on = 0;
	if (!st_moved) { st_moved = 1; st_pv = (uint8_t)radio_is_vfo(); st_pz = radio_zone(); st_pi = radio_index(); st_ph = rv.hz; }
	vfo_clean();
	radio_vfo(sstv_hz());
	radio_force_fm(1);			// (EA7JRS: FM whatever the VFO's mode, no dual watch or scan)
	sstv_reset();
	radio_decoders(DEC_SSTV);
}
static int sstv_key(int k)		// 1: the key was taken (the typed frequency)
{
	int n = (int)strlen(sstv_buf);
	if (sx_on) return sx_key(k);		// 1.5: the send page
	if (!sstv_typing) {
		if (k == K_HASH) { sx_open(); return 1; }	// 1.5
		if (k < K_0 || k > K_9) return 0;
		sstv_typing = 1; sstv_buf[0] = 0; n = 0;
	}
	if (k >= K_0 && k <= K_9) { if (n < 10) { sstv_buf[n] = (char)('0' + k - K_0); sstv_buf[n + 1] = 0; } }
	else if (k == K_STAR) { int dot = 0; for (int i = 0; i < n; i++) dot |= sstv_buf[i] == '.'; if (!dot && n && n < 10) { sstv_buf[n] = '.'; sstv_buf[n + 1] = 0; } }
	else if (k == K_BACK) { if (n) sstv_buf[n - 1] = 0; else sstv_typing = 0; }
	else if (k == K_OK) {
		uint32_t hz = n ? ed_parse_mhz(sstv_buf) : 0;
		if (n && (hz < 16000000 || hz > rf_rx_max())) { toast("Out of the radio's range"); return 1; }
		sstv_typing = 0;
		memcpy(&saved.x[60], &hz, 4); settings_dirty();
		vfo_clean();
		radio_vfo(sstv_hz());
		sstv_status();
		toast(n ? "Frequency kept" : "Back to 145.800");
		return 1;
	}
	else return 1;
	sstv_status();
	return 1;
}
#include "legacy/sstvtx.inc"	// 1.5: the send page

static void app_draw(void)
{
	if (ui_app_draw(app_id, &active_list)) return;
	switch (app_id) {
	case A_TOOLS: tools_draw(); return;
	case A_RSSI: graph_draw(1); return;
	case A_TONE: tone_draw(1); return;
	case A_MORSE: morse_draw(1); return;
	case A_REF: ref_draw(); return;
	case A_CB: cb_draw(); return;
	case A_CLONE: clone_draw(); return;
	case A_SMETER: smeter_draw(1); return;
	case A_WAYPT: waypt_draw(1); return;
	case A_DTMF: dtmf_draw(1); return;
	case A_WIRESX: wiresx_draw(1); return;
	case A_GW: gw_open(); return;
	case A_MSGS: msgs_draw(); return;	// EA7JRS
	case A_INBOX: inbox_draw(1); return;
	case A_CHATS: chats_draw(); return;
	case A_DV: dvapps_draw(); return;	// EA7JRS
	case A_IMAGES: images_draw(); return;	// EA7JRS (PR #123)
	case A_NET: net_draw(1); return;
	case A_LIGHT: light_draw(); return;
	case A_KEYTEST: keytest_draw(); return;
	case A_CHANNELS: channels_draw(); return;
	case A_ZONES: zones_draw(); return;
	case A_SCAN: scan_draw_part(1); return;
	case A_SCOPE: scope_draw_part(1); return;
	case A_WEATHER: weather_draw(); return;
	case A_TEXT: text_draw(1); return;
	case A_CALL: call_open(); return;
	case A_HUNT: hunt_draw(1); return;
	case A_DUAL: dual_draw(); return;
	case A_REPEAT: repeaters_draw(); return;
	case A_RECENT: recent_draw(); return;
	case A_PAGER: pager_draw(); return;
	case A_SSTV: sstv_draw(); return;
	case A_CONTACTS: contacts_draw(); return;
	case A_CHEDIT: ched_draw(); return;
	case A_FIND: find_draw(); return;
	case A_VOR: vor_draw(1); return;
	case A_FCOUNT: fcount_draw(1); return;
	case A_TRACKAPP: trackapp_draw(); return;
	case A_WXALERT: wxalert_draw(); return;
	case A_NUMENT: nument_draw(); return;
	default: return;
	}
}

void open_app(ui_app_t id)
{
	fm_reset_view(); msg_from = 0;	// (EA7JRS: MESSAGES sets it again after)
	if (screen == S_APP && app_id == A_GW && id != A_GW) gw_leave();
	if (screen == S_APP && app_id == A_SSDV && id != A_SSDV) ssdv_leave();
	if (screen == S_APP && app_id == A_SSTV && id != A_SSTV) { radio_decoders(0); radio_force_fm(0); sstv_restore(); }	// (EA7JRS)
	screen = S_APP;
	app_id = id;
	if (id == A_CHANNELS) channels_open(radio_zone());
	if (id == A_ZONES) { zmap_build(); zdel_z = -1; zones_list_set(zmap_pos(radio_zone())); }
	ysf_wx_list = 0; if (id == A_WIRESX) wiresx_open();	// (EA7JRS: its rooms' list shares the scope's waterfall)
	if (id == A_SCOPE) scope_open();
	if (id == A_HUNT) { if (hunt_mode) fox_peak = -200; else hunt_start(); }
	if (id == A_TEXT) { radio_text_listen(1); led_unread &= (uint8_t)~2; unread_txt = 0; }
	if (id == A_CHATS) { if (!chat_keep) { chv = CHV_LIST; active_list.row = 0; chat_from_ct = 0; } chat_keep = 0; led_unread &= (uint8_t)~2; unread_txt = 0; }
	if (id == A_RECENT || id == A_CALL) { led_unread &= (uint8_t)~8; missed_calls = 0; }	// 1.6: the missed calls seen
	if (id == A_MSGS || id == A_INBOX) { led_unread &= (uint8_t)~2; unread_txt = 0; }	// 1.6: MESSAGES (PR #133) shows the DMR texts too: the top bar's message icon goes
	if (id == A_GAME) games_open();
	if (id == A_TOOLS) tools_list();
	if (id == A_CB) cb_open();
	if (id == A_TONE) tone_open();
	if (id == A_WEATHER) weather_open();
	if (id == A_REPEAT) repeaters_open();
	if (id == A_APRS) { aprs_open(); led_unread &= (uint8_t)~1; }
	if (id == A_PAGER) { pager_open(); led_unread &= (uint8_t)~4; }
	if (id == A_SSTV) sstv_open();
	if (id == A_CONTACTS) contacts_open();
	if (id == A_WAYPT) waypt_open();	// 1.7: the list of your waypoints
	if (id == A_SAT) sats_launch(&active_list);
	if (id == A_RECENT) { list_set(&active_list, recent_n, 0, recent_row); active_list.small = 1; }
	if (id == A_FIND) find_open();
	if (id == A_VOR) vor_open();
	if (id == A_FCOUNT) { fc_last = 0; fc_same = 0; rf_counter(1); }
	app_draw();
}

static void scope_off_for_tx(void) { if (screen == S_APP && (app_id == A_SCOPE || (app_id == A_HUNT && !hunt_mode))) { scope_stop(); screen = S_HOME; home_draw(); } }


static int light_home;		// the flashlight came from home (SK2): back there
static void home_live(void);
static void sk2_action(void)		// Settings > SK2 key
{
	switch (ui_setting(SET_SK2)->v) {
	case 1: light_home = screen == S_HOME; open_app(A_LIGHT); return;
	case 2: radio_monitor(!radio_monitoring()); toast(radio_monitoring() ? "Monitor on" : "Monitor off"); if (screen == S_HOME) home_pills(); return;
	case 3: if (screen != S_HOME) { screen = S_HOME; home_draw(); } radio_scan(!radio_scanning()); home_live(); return;
	case 4: open_app(A_CALL); return;
	case 5: open_app(A_SMETER); return;
	case 6: toast(radio_roam_now() ? "Looking for a repeater" : "Roaming: on a DMR repeater channel"); return;	// EA7JRS (#66)
	default: fm_button(); return;
	}
}
static void app_leave(void)
{
	radio_decoders(0);
	if (app_id == A_SSTV) { radio_force_fm(0); sstv_restore(); }	// (EA7JRS)
	if (app_id == A_APRS) aprs_restore();	// 1.1.3
	if (app_id == A_PAGER) pager_restore();	// 1.2
	if (app_id == A_SSDV) ssdv_leave();	// APRS+ (EA7JRS)
	if (app_id == A_HUNT) rf_atten(0);		// 1.5: the attenuator is Hunt's alone (before scope_stop retunes)
	if (app_id == A_SCOPE || app_id == A_HUNT) scope_stop();
	if (app_id == A_TEXT) radio_text_listen(0);
	screen = S_APPS; apps_draw();
}
#include "legacy/calls.inc"

static void app_key(int k)
{
	static uint32_t back_count;
	if (app_id == A_KEYTEST) {			// every key is a test key: Back three times leaves
		if (k == K_BACK && ++back_count >= 3) { back_count = 0; open_app(A_TOOLS); }
		else if (k != K_BACK) back_count = 0;
		return;
	}
	if (app_id == A_CALL) { call_key(k); return; }
	if (app_id == A_WXALERT) { radio_wx_alert_dismiss(); screen = S_HOME; home_draw(); return; }
	if (app_id == A_CHEDIT) { ched_key(k); return; }
	if (app_id == A_ZONES && zr_on) {		// 1.3: typing a zone's new name
		int n = (int)strlen(zr_buf);
		if (k >= K_0 && k <= K_9) multitap(zr_buf, 16, k);
		else if (k == K_HASH) { if (n) zr_buf[n - 1] = 0; mt_tap = -1; }
		else if (k == K_BACK) zr_on = 0;
		else if (k == K_OK) {
			zr_on = 0;
			int ok = n && chans_rename_zone(zone_mine_index(zr_z), zr_buf);
			zones_draw();
			if (n) toast(ok ? "Renamed" : "Not renamed");
			return;
		}
		else return;
		zones_draw();
		return;
	}
	if (app_id == A_NUMENT) { nument_key(k); return; }
	if (k == K_BACK && app_id == A_FIND && find_back()) return;
	if (k == K_BACK && app_id == A_VOR && vor_back()) return;
	if (k == K_BACK && app_id == A_WEATHER && weather_back()) return;
	if (k == K_BACK && (app_id == A_FIND || app_id == A_VOR || app_id == A_FCOUNT || app_id == A_TRACKAPP)) { if (app_id == A_VOR) radio_decoders(0); if (app_id == A_FCOUNT) rf_counter(0); open_app(A_TOOLS); return; }
	if (k == K_SK2 && !(app_id == A_GAME && games_playing())) { sk2_action(); return; }
	if (k == K_BACK && app_id == A_GAME && games_back()) return;
	if (k == K_BACK && app_id == A_FM && fm_back()) return;
	if (k == K_BACK && app_id == A_P25 && p25_back()) return;
	if (k == K_BACK && app_id == A_INBOX && inbox_back()) return;	// EA7JRS
	if (k == K_BACK && app_id == A_CHATS && chats_back()) return;
	if (k == K_BACK && app_id == A_CHANNELS && ch_edit) { int n = (int)strlen(ch_name); if (n) ch_name[n - 1] = 0; else ch_edit = 0; ch_tap = -1; channels_draw(); return; }
	if (k == K_BACK && app_id == A_CONTACTS && contacts_back()) return;
	if (k == K_BACK && app_id == A_SAT && sats_back(&active_list)) return;
	if (k == K_BACK && app_id == A_PAGER && page_view >= 0) { page_view = -1; pager_draw(); return; }
	if (app_id == A_SSTV && sstv_key(k)) return;	// typing its frequency
	if (k == K_BACK && app_id == A_APRS && aprs_back_key()) return;
	if (app_id == A_LIGHT) { gfx_clear(C_BG); backlight(1); if (light_home) { light_home = 0; screen = S_HOME; home_draw(); } else open_app(A_TOOLS); return; }	// any key: the light off (the white border too)
	if (app_id == A_CLOCK && clock_confirm_key(k)) return;
	if (k == K_BACK) {
		if (app_id == A_DMRCHK || app_id == A_P25) { dvapps_back(app_id); return; }	// EA7JRS: back to DV
		if (app_id == A_RADIOCHK || app_id == A_RSSI || app_id == A_TONE || app_id == A_REF || app_id == A_CLONE || app_id == A_SMETER) { if (app_id == A_TONE) tone_leave(0); open_app(A_TOOLS); return; }
		if (app_id == A_MORSE) { if (!morse_back()) open_app(A_TOOLS); return; }
		if (app_id == A_WAYPT) { if (!waypt_back()) open_app(A_TOOLS); return; }	// 1.7: a point, typing: back to the list first
		if (app_id == A_DTMF) { if (!dtmf_back()) open_app(A_TOOLS); return; }
		if (app_id == A_WIRESX) { if (!wiresx_back()) dvapps_back(A_WIRESX); return; }
		if (app_id == A_INBOX || app_id == A_CHATS || (msg_from && (app_id == A_APRS || app_id == A_PAGER || app_id == A_TEXT))) { msgs_back(app_id); return; }	// EA7JRS: back to MESSAGES
		if (app_id == A_GW) { if (!gw_back()) dvapps_back(A_GW); return; }
		if (app_id == A_SSDV || app_id == A_SSTV) { images_back(app_id); return; }	// EA7JRS (PR #123): back to IMAGES
		if (app_id == A_NET) { open_app(A_TOOLS); return; }
		if (app_id == A_CHANNELS && zone_count() > 1) { open_app(A_ZONES); return; }
		app_leave(); return;
	}
	if (ui_app_key(app_id, &active_list, k)) return;
	switch (app_id) {
	case A_INBOX: inbox_key(k); break;	// EA7JRS
	case A_CHATS: chats_key(k); break;
	case A_MSGS:
		if (k == K_UP || k == K_DOWN) { if (list_key(&active_list, k)) list_hint(&active_list, msg_apps[active_list.selected < NMSGAPPS ? active_list.selected : 0].what); break; }	// (only the rows and the line under them)
		if (k == K_OK || (k >= K_1 && k <= K_5)) { int i = k == K_OK ? active_list.selected : k - K_1; if (i < NMSGAPPS) msgs_open(i); }
		break;
	case A_IMAGES:			// EA7JRS (PR #123): SSTV and SSDV
		if (k == K_UP || k == K_DOWN) { if (list_key(&active_list, k)) list_hint(&active_list, img_apps[active_list.selected < 2 ? active_list.selected : 0].what); break; }
		if (k == K_OK || k == K_1 || k == K_2) { int i = k == K_OK ? active_list.selected : k - K_1; if (i < 2) open_app(img_apps[i].app); }
		break;
	case A_DV:			// EA7JRS: the DV tile's list
		if (k == K_UP || k == K_DOWN) { if (list_key(&active_list, k)) list_hint(&active_list, dv_apps[active_list.selected < 4 ? active_list.selected : 0].what); break; }	// (only the rows and the line under them)
		if (k == K_OK || (k >= K_1 && k <= K_4)) { int i = k == K_OK ? active_list.selected : k - K_1; if (i < 4) open_app(dv_apps[i].app); }
		break;
	case A_TOOLS:
		list_key(&active_list, k);
		tool_i = active_list.selected;
		if (k != K_OK) break;
		switch (tool_i) {
		case T_GRAPH: open_app(A_RSSI); return;
		case T_TONE: open_app(A_TONE); return;
		case T_MORSE: open_app(A_MORSE); return;
		case T_CHECK: open_app(A_RADIOCHK); return;
		case T_REF: open_app(A_REF); return;
		case T_LIGHT: open_app(A_LIGHT); return;
		case T_CLONE: open_app(A_CLONE); return;
		case T_SMETER: open_app(A_SMETER); return;
		case T_WAYPT: open_app(A_WAYPT); return;
		case T_DTMF: open_app(A_DTMF); return;
		case T_NET: open_app(A_NET); return;
		case T_TRACK: open_app(A_TRACKAPP); return;
		case T_FCOUNT: open_app(A_FCOUNT); return;
		case T_VOR: open_app(A_VOR); return;
		case T_FIND: open_app(A_FIND); return;
		case T_ABOUT: screen = S_ABOUT; ui_redraw(); return;
		case T_REV: case T_TALK: {
			int m = tool_i == T_REV ? 1 : 2;
			if (!radio_has_split()) { toast("No repeater split here"); return; }
			radio_repeater_mode(radio_repeater_mode_get() == m ? 0 : m);
			list_row(&active_list, tool_i);
			toast(radio_repeater_mode_get() == 1 ? "Reverse on" : radio_repeater_mode_get() == 2 ? "Talkaround on" : "Repeater normal");
			return;
		}
		case T_SAVE: {
			if (!radio_is_vfo()) { toast("Use VFO first (SK1)"); return; }
			int n = radio_save_vfo();
			if (n) { char t[80], *p = put_s(t, "In Memories as ch "); put_u(p, (uint32_t)n, 1, ' '); toast(t); }	// 1.1.3: says where it went
			else toast("Memories are full");
			return;
		}
		}
		break;
	case A_TONE:
		if (k == K_OK) { int f = tonefind.kind; tone_leave(1); toast(f ? "Kept: receive and transmit" : "Nothing found"); open_app(A_TOOLS); return; }
		tone_key(k);
		break;
	case A_RSSI:
		if (k == K_OK) { gr_scale_auto = !gr_scale_auto; if (!gr_scale_auto) { gr_lo = -130; gr_hi = -40; } graph_draw(1); }
		if (k == K_UP || k == K_DOWN) { gr_win = (gr_win + (k == K_UP ? 1 : 4)) % 5; graph_draw(1); }
		break;
	case A_MORSE: morse_key(k); return;
	case A_REF: ref_key(k); return;
	case A_CLONE: clone_key(k); return;
	case A_SMETER: if (k == K_OK) { sm_peak = -999; smeter_draw(0); }
		if (k == K_HASH) { if (sm_ref > -999) { sm_ref = -999; toast("Antenna check off"); } else { sm_ref = rf.dbm; toast("Antenna A saved: swap"); } smeter_draw(0); }
		return;
	case A_WAYPT: waypt_key(k); return;
	case A_DTMF: dtmf_key(k); return;
	case A_WIRESX: wiresx_key(k); return;
	case A_GW: gw_key(k); return;
	case A_NET: net_key(k); return;
	case A_FIND: find_key(k); return;
	case A_TRACKAPP: trackapp_key(k); return;
	case A_FCOUNT: if (k == K_OK && fc_last) { int was = vfo_clean(); rf_counter(0); radio_vfo(fc_last * 10u); screen = S_HOME; home_draw(); vfo_clean_note(was); } return;
	case A_VOR: vor_key(k); return;
	case A_CB:
		list_key(&active_list, k);
		cb_i = active_list.selected;
		if (k == K_OK) { int was = vfo_clean(); radio_vfo(cb_hz(cb_i)); screen = S_HOME; home_draw(); vfo_clean_note(was); return; }
		if (k == K_HASH) cb_mod_toggle();
		break;
	case A_CHANNELS:
		if (ch_edit) {				// renaming a memory: multi-tap letters
			int n = (int)strlen(ch_name);
			if (k >= K_0 && k <= K_9) {
				static const char *const nt[10] = { " 0", "-/1", "ABC2", "DEF3", "GHI4", "JKL5", "MNO6", "PQRS7", "TUV8", "WXYZ9" };
				int d = k - K_0, m = (int)strlen(nt[d]);
				if (d == ch_tap && ch_tap_ms < 1000 && n) { ch_tapi = (ch_tapi + 1) % m; ch_name[n - 1] = nt[d][ch_tapi]; }
				else if (n < 11) { ch_tapi = 0; ch_name[n] = nt[d][0]; ch_name[n + 1] = 0; }
				ch_tap = d; ch_tap_ms = 0;
			} else if (k == K_OK) { if (n) radio_rename(active_list.selected, ch_name); ch_edit = 0; channels_open(ZONE_MEM); toast("Renamed"); }
			channels_draw(); return;
		}
		if (channels_key11(k)) return;
		if (k == K_8 && ch_zone == ZONE_MEM && dmr_offer[0]) {	// save the channel someone shared
			char nm[17] = ""; uint32_t v[5] = { 0 }; int f = 0, n = 0; const char *s = dmr_offer;
			while (*s && *s != '|' && n < 12) nm[n++] = *s++;
			nm[n] = 0;
			while (*s && f < 5) { s++; uint32_t x = 0; while (*s >= '0' && *s <= '9') x = x * 10 + (uint32_t)(*s++ - '0'); v[f++] = x; }
			int w = *s == '|' ? s[1] == '1' : 1;
			if (f >= 2 && radio_mem_add(nm, v[0], v[1], (uint16_t)v[2], (uint16_t)v[3], w)) { dmr_offer[0] = 0; channels_open(ZONE_MEM); toast("Shared channel saved"); }
			else toast("Memories full or bad channel");
			channels_draw(); return;
		}
		if (k == K_0 && active_list.count) {			// share this channel over DMR (to the talk group you're on)
			const chan_t *c = zone_chan(ch_zone, active_list.selected);
			char t[80], *p = put_s(t, "#WXH ");
			for (int i = 0; i < 12 && c->name[i]; i++) *p++ = c->name[i] == '|' ? ' ' : c->name[i];
			*p++ = '|'; p = put_u(p, c->rx, 1, ' '); *p++ = '|'; p = put_u(p, c->tx, 1, ' '); *p++ = '|'; p = put_u(p, c->rx_tone, 1, ' ');
			*p++ = '|'; p = put_u(p, c->tx_tone, 1, ' '); *p++ = '|'; *p++ = c->wide ? '1' : '0'; *p = 0;
			if (rv.mode != 1) { toast("Sharing goes over DMR: switch to DMR"); return; }
			toast(radio_text_send(t) ? "Channel shared" : radio_tx_why());
			return;
		}
		if (k == K_HASH && ch_zone == ZONE_MEM && active_list.count) { ch_edit = 1; ch_name[0] = 0; ch_tap = -1; channels_draw(); return; }
		if (k == K_OK && active_list.count) { radio_select(ch_zone, active_list.selected); screen = S_HOME; home_draw(); return; }
		if (k == K_STAR && ch_zone == ZONE_MEM && active_list.count) {
			radio_delete(ZONE_MEM, active_list.selected);
			channels_open(ZONE_MEM); channels_draw(); toast("Deleted"); return;
		}
		if ((k == K_P1 || k == K_P2) && zone_count() > 1) {
			channels_open(zmap_step(ch_zone, k == K_P2 ? 1 : -1));	// 1.1.3: the shown zones only
			channels_draw(); return;
		}
		list_key(&active_list, k);
		break;
	case A_ZONES:
		if (zones_key11(k)) return;
		if (k == K_OK && active_list.count) { channels_open(zmap[active_list.selected]); app_id = A_CHANNELS; channels_draw(); return; }
		if (k == K_STAR && active_list.count && zone_is_mine(zmap[active_list.selected])) {	// 1.1.3: delete one of your zones (* twice)
			int z = zmap[active_list.selected];
			if (zdel_z != z || del_ms > 3000) { zdel_z = z; del_ms = 0; zones_draw(); return; }
			toast("Deleting...");
			int ok = radio_delete_zone(z);	// 1.2: the zone in use follows the numbers
			zdel_z = -1;
			zmap_build(); zones_list_set(active_list.selected < zmap_n ? active_list.selected : zmap_n - 1);
			toast(ok ? "Zone deleted" : "Couldn't delete it"); zones_draw(); return;
		}
		if (k == K_0 && active_list.count) {		// 1.3: in channel mode, or out of it
			int z = zmap[active_list.selected], on = !radio_zone_ch(z);
			zdel_z = -1;
			if (!radio_zone_ch_set(z, on)) { toast("Couldn't save that"); return; }
			// 1.3.1: ticked while the radio is on a zone that isn't ticked (or on the VFO): the radio goes to it, its
			// first channel, so home shows the zone just picked (it stayed on the old zone before)
			int moved = on && zone_len(z) && (radio_is_vfo() || !radio_zone_ch(radio_zone()));
			if (moved) radio_select(z, 0);
			zones_draw();
			toast(!on ? "Out of channel mode" : moved ? "In channel mode: on this zone now" : radio_zone_ch_count() > 1 ? "In channel mode with the others" : zone_len(z) ? "In channel mode" : "In channel mode (no channels yet)");
			return;
		}
		if (k == K_7 && active_list.count && zone_is_mine(zmap[active_list.selected])) {	// 1.3: rename one of your zones
			zr_z = zmap[active_list.selected]; zr_on = 1; mt_tap = -1;
			strncpy(zr_buf, zone_name(zr_z), 16); zr_buf[16] = 0;
			zones_draw(); return;
		}
		if (k == K_STAR && active_list.count) {		// 1.3: not one of yours: say why * does nothing here
			int z = zmap[active_list.selected];
			toast(z == 0 ? "Built in. Settings can hide it" : z == ZONE_MEM ? "Open it: * deletes a memory" : z == ZONE_RPT ? "Loaded from the PC page"
				: zone_is_codeplug(z) ? "Old zone: 5 copies it" : "Part of this firmware");
			return;
		}
		if (k == K_5 && active_list.count && zone_is_codeplug(zmap[active_list.selected])) {	// 1.1.3: an old radio zone into your zones
			toast("Copying...");
			int nz = radio_copy_zone(zmap[active_list.selected]);
			zmap_build(); zones_list_set(nz >= 0 ? zmap_pos(nz) : active_list.selected);
			toast(nz >= 0 ? "Copied to your zones" : "No room for another zone"); zones_draw(); return;
		}
		zdel_z = -1;
		list_key(&active_list, k);
		if (k == K_UP || k == K_DOWN) list_hint(&active_list, zone_hint());
		break;
	case A_SCAN:
		if (k == K_OK) radio_scan(!radio_scanning());
		else if (k == K_UP || k == K_DOWN) radio_step(k == K_UP ? 1 : -1);
		scan_draw_part(0);
		break;
	case A_SCOPE: if (scope_key(k)) return; break;
	case A_WEATHER: if (weather_key(k)) return; break;
	case A_TEXT: text_key(k); return;
	case A_HUNT:
		if (k == K_HASH) { hunt_mode = !hunt_mode; if (hunt_mode) { scope_stop(); fox_peak = -200; } else hunt_start(); hunt_draw(1); return; }
		if (k == K_STAR && hunt_mode) { fox_peak = -200; hunt_draw(0); return; }
		if (k == K_OK && !hunt_mode && hunt_found > -200) { vfo_clean(); scope_stop(); radio_vfo(hunt_found_hz); screen = S_HOME; home_draw(); detect_start(); return; }
		if (k >= K_1 && k <= K_6 && !hunt_mode && k - K_1 < hunt_n) { vfo_clean(); scope_stop(); radio_vfo(hunt_list[k - K_1].hz); screen = S_HOME; home_draw(); detect_start(); return; }	// 1.5
		if (k == K_STAR && !hunt_mode && hunt_n) { hunt_n = 0; hunt_draw(1); toast("List cleared"); return; }
		if (k == K_0) {				// 1.5 (Discord, Eric): the attenuator, for a strong transmitter close by
			rf_atten(!rf_atten_on());
			if (hunt_mode) rf_quick_tune(rv.hz);	// (the sweep takes it at its next step)
			fox_peak = -200;
			toast(rf_atten_on() ? "Attenuator on: for close by" : "Attenuator off");
			hunt_draw(1);
			return;
		}
		return;
	case A_REPEAT:
		if (k == K_OK && active_list.count) { radio_select(ZONE_RPT, active_list.selected); screen = S_HOME; home_draw(); return; }
		if (list_key(&active_list, k)) repeaters_draw_part(0);
		break;
	case A_RECENT:
		if (k == K_OK && active_list.count) {	// (bug 29) a channel of the zone in use on that frequency is chosen before the VFO
			uint32_t hz = recent[active_list.selected].hz; int z = radio_zone(), n = radio_is_vfo() ? 0 : zone_len(z), i = 0;
			for (; i < n; i++) if (zone_chan(z, i)->rx == hz) break;
			if (i < n) { if (i != radio_index()) radio_select(z, i); screen = S_HOME; home_draw(); return; }
			int was = vfo_clean(); radio_vfo(hz); screen = S_HOME; home_draw(); vfo_clean_note(was); return;
		}
		if (k == K_HASH && active_list.count && recent[active_list.selected].src) { uint32_t id = recent[active_list.selected].src; open_app(A_CALL); cl_num = id; cl_dial(id); return; }
		if (list_key(&active_list, k)) list_hint(&active_list, recent_hint());
		break;
	case A_CONTACTS: contacts_key(k); break;
	case A_PAGER:
		if (page_view >= 0) { if (k == K_BACK) { page_view = -1; pager_draw(); } return; }
		if ((k >= K_0 && k <= K_9) || k == K_STAR || k == K_HASH) { pfx_key(k); pager_lines(); return; }	// (only the lines that change)
		if (k == K_P1 || k == K_P2) { pager_i = (pager_i + (k == K_P2 ? 1 : NPAGER - 1)) % NPAGER; radio_vfo(pager_freq(pager_i)); pager_lines(); return; }
		if (k == K_OK && active_list.count) { page_view = active_list.selected; pager_draw(); return; }
		list_key(&active_list, k);
		break;
	case A_DUAL:
		dual_key(k);
		dual_part();	// (only what changed: the card and on / off)
		break;
	default: break;		// input for these screens was handled above
	}
}

// ---- dispatch ----
void ui_init(void)
{
	memset(&rv, 0, sizeof rv);
	rv.ts = 1; rv.cc = 1; rv.tg = 91; strcpy(rv.tg_name, "WORLDWIDE");
	settings_restore();
	ui_crypt_apply();
	aprs_ui_init(&active_list);
	ui_seed_contacts();
	waypts_load();			// 1.7: your waypoints (the three of 1.6 come over once)
	sats_init();
	fm_init();
	{ uint32_t sys[4]; int n = 0;			// P25 trunking: the systems to scan
	  for (int i = 0; i < 4; i++) { uint32_t h = 0; for (int b = 0; b < 4; b++) h = h << 8 | saved.x[4 + 4 * i + b]; if (h) sys[n++] = h; }
	  radio_trunk_systems(sys, n); }
	if (saved.v[0] != 0xFF && (saved.v[20] | saved.v[21] | saved.v[22] | saved.v[23]))	// P25 transmit: NAC, talk group
		radio_set_p25((uint16_t)(saved.v[20] << 8 | saved.v[21]), (uint16_t)(saved.v[22] << 8 | saved.v[23]));
	dual_b = saved.b_idx < 40 ? saved.b_idx : 11;
	radio_set_b_side(0, 0, dual_b, 0, 0);
	side_show_other();	// 1.1.2: the other side (A/B) on the home card
	rv.battery = 0; rv.battery_raw = -1; rv.hour = 12; rv.minute = 0;
	clock_init();	// (a time set before: the simulator's SIM_RTC)
	screen = S_HOME;
	launcher_reset_selection();
	if (pin_enabled()) { screen = S_PIN; pin_begin(0); }	// the power-on PIN first
}

ui_screen_t ui_screen_current(void) { return screen; }
int ui_is_app(ui_app_t app) { return screen == S_APP && app_id == app; }
void ui_home_update_name(void) { home_name(); }
void ui_repaint_app(void (*draw)(int full)) { redraw_soft = 1; draw(1); redraw_soft = 0; }
int ui_app_repainting(void) { return redraw_soft; }
void ui_open_home(void) { screen = S_HOME; home_draw(); }
void ui_open_apps(void) { screen = S_APPS; apps_draw(); }
void ui_open_settings(void) { screen = S_SETTINGS; settings_draw(); }
void ui_open_settings_root(void) { settings_reset_view(); ui_open_settings(); }
void ui_request_channel_tg(uint32_t first_digit) { ne_seed = first_digit; nument_want = 5; }
void ui_open_about(void) { screen = S_ABOUT; about_draw(); }

void ui_refresh(void) { if (screen == S_HOME) home_draw(); else ui_redraw(); }
// CAT (MD): the VFO's mode as Settings > Mode sets it (0 FM, 9 SSB, 10 AM); 0 if not on the VFO
int ui_cat_mode(int v) { if (!radio_is_vfo() || v < 0 || v > 10) return 0; if (ui_setting(SET_MODE)->v != v) { ui_setting(SET_MODE)->v = (uint8_t)v; settings_apply(SET_MODE); } return 1; }
void ui_redraw(void)
{
	switch (screen) {
	case S_HOME: home_draw(); break;
	case S_APPS: apps_draw(); break;
	case S_SETTINGS: settings_draw(); break;
	case S_ABOUT: about_draw(); break;
	case S_APP: app_draw(); break;
	case S_PIN: pin_draw(); break;
	case S_PC: pc_progress_redraw(); break;
	}
}

static void scope_off_for_tx(void);
static void home_live(void);
// PTT latch (Settings): one press starts, the next stops; only with a TX limit set, so it never talks for ever
static int latch_on(void) { return ui_setting(SET_LATCH)->v && ui_setting(SET_TOT)->v; }
void ui_ptt(int down)
{
	if (down) radio_wake();
	if (screen == S_PIN && pin_requires_unlock()) return;		// locked until the PIN
	if (latch_on()) { if (!down) return; down = !rv.tx; }
	if (down) {
		if (fm_playing()) fm_toggle();		// broadcast FM pauses for a transmission
		scope_off_for_tx();
		if (!radio_ptt(1)) { toast(radio_tx_why()); return; }
	} else {
		if (!rv.tx) return;
		radio_ptt(0);
	}
	if (screen == S_HOME) { home_live(); }
	else if (down && !(screen == S_APP && (app_id == A_CALL || app_id == A_DMRCHK))) toast("Transmitting");
	if (down) { const char *n = bandplan_note(ui_region(), radio_tx_hz(), radio_digital() ? BP_DV : BP_FM, radio_digital() ? 0 : rv.wide); if (n) toast(n); }	// the band plan: a note, it goes anyway
}
// 1.3: the first time a signal shows up muted by the tone or code on a frequency: what that is and how to hear it
static void blocked_note(void)
{
	static uint32_t told_hz;
	if (!rv.blocked || rv.scan || screen != S_HOME || told_hz == rv.hz || active_toast.remaining_ms) return;
	told_hz = rv.hz;
	char t[80], *p = put_s(t, radio_tone() & 0x8000 ? "Muted: signal without code " : "Muted: signal without tone ");
	p = put_tone(p, radio_tone());
	put_s(p, "\nHold * to hear it");
	toast(t);
}
// The band plan of the region as a note (bandplan.c; Copyright (C) 2026 Manuel - EA7JRS): once each time the transmit
// frequency comes into a segment that is not for this mode (FM voice, or digital voice on a digital channel), on the
// home screen, and again on PTT. Nothing is stopped: band plans are voluntary in most countries
static const char *plan_note_of(void)
{
	if (!rv.tx_hz || rv.am || rv.mode == 9) return 0;		// receive only, AM, SSB
	return bandplan_note(ui_region(), rv.tx_hz, radio_digital() ? BP_DV : BP_FM, radio_digital() ? 0 : rv.wide);
}
static void plan_note(void)
{
	static char told[96];
	if (rv.scan || rv.tx || screen != S_HOME || active_toast.remaining_ms) return;
	const char *n = plan_note_of();
	if (!n) { told[0] = 0; return; }
	if (!strcmp(n, told)) return;
	strcpy(told, n);
	toast(n);
}
static void home_live(void) { home_name(); home_freq(); home_pills(); home_meter(); home_info(); blocked_note(); plan_note(); }

// ---- which mode a signal is (after Hunt finds it): each digital mode tried for 0.8 s while the signal is on, the
// first whose frames are found is kept; none: FM ----
static const uint8_t det_modes[] = { 1, 3, 2, 6, 7, 8, 4 };	// Settings' Mode values: DMR, P25, NXDN, YSF, M17, D-STAR, NXDN96
static int det_i = -1; static uint32_t det_ms, det_proof0, det_bursts;
// 1.4 (GitHub uv32 #115): frames that passed their own check (an NID, a CRC, the FEC), not syncs: two syncs in 0.8 s
// were the test, and noise finds NXDN's short one that often, so Hunt landed on NXDN on an empty frequency
static uint32_t det_proof(int m)
{
	switch (m) {
	case 3: return p25.ldus;				// P25: LDUs whose NID decoded
	case 2: case 4: return nxdn.ids + nxdn.voice;		// NXDN: a VCALL (CRC) and the voice of a proven call
	case 6: return ysf.frames - ysf.bad;			// YSF: frames whose FICH passed its CRC
	case 7: return m17.lsf_ok * 2 + m17.voice / 8;		// M17: the LSF (CRC) or a run of voice (0.8 s holds 40)
	case 8: return dstar.headers * 2 + dstar.voice / 4;	// D-STAR: a header (FCS) or a run of voice (0.8 s holds 40)
	default: return 0;
	}
}
static void detect_try(void)
{
	ui_setting(SET_MODE)->v = det_modes[det_i]; settings_apply(SET_MODE);
	det_ms = 0; det_proof0 = det_proof(det_modes[det_i]); det_bursts = dmr_stats.bursts;
	if (screen == S_HOME) home_live();
}
static void detect_start(void) { det_i = 0; toast("Finding the mode..."); detect_try(); }
static void detect_tick(uint32_t ms)
{
	if (det_i < 0) return;
	uint32_t pr = det_proof(det_modes[det_i]);
	if (pr < det_proof0) det_proof0 = pr;		// the decoder started over after the mode change: its counts from 0
	if ((det_ms += ms) < 800) return;
	int got = det_modes[det_i] == 1 ? dmr_stats.bursts - det_bursts >= 4 || dmr_call.active : pr - det_proof0 >= 2;
	if (got) { char t[80], *p = put_s(t, "Found: "); put_s(p, v_mode[det_modes[det_i]]); toast(t); det_i = -1; return; }
	if (++det_i < (int)sizeof det_modes) { detect_try(); return; }
	det_i = -1; ui_setting(SET_MODE)->v = 0; settings_apply(SET_MODE); if (screen == S_HOME) home_live(); toast("No digital mode found: FM");
}

// 1.3: a frequency typed or jumped to, and the VFO entered from a channel, start clean: no offset, tone or code left
// over from the last repeater or satellite. They stayed on before: a typed 462.5625 was sent 5 MHz up, and a leftover
// tone kept the speaker shut on every frequency after it. What is set after arriving stays until the next jump
// (Up / Down keep it). A message says so when something was turned off.
int vfo_clean(void)		// what was on: 1 an offset, 2 a tone or code
{
	int was = radio_vfo_extras();
	static const uint8_t rows[] = { SET_OFFS, SET_TONE, SET_DCS, SET_RTONE, SET_RDCS };
	for (unsigned i = 0; i < sizeof rows; i++) if (ui_setting(rows[i])->v) { ui_setting(rows[i])->v = 0; settings_apply(rows[i]); }
	radio_set_offset(0); radio_set_tone(0); radio_set_rtone(0);	// (a satellite's split and tone are not in the rows)
	return was;
}
static void vfo_clean_note(int was)	// said once the screen is drawn
{
	if (was) toast(was == 3 ? "Offset and tone turned off" : was == 1 ? "Offset turned off" : "Tone turned off");
}
#ifdef WAVEX_NORPT
void ui_clean_start(void)	// a personal build kept clean (radio.c): the VFO's offset, tone and code off, no automatic offset
{
	vfo_clean();
	ui_setting(SET_AUTOOFS)->v = 0; settings_apply(SET_AUTOOFS);
}
#endif
// ARS, the automatic repeater shift: the usual repeater split of a VFO frequency, as an index of the Offset row's
// values (0: none), by the band plan of the region. Region 1 (the IARU plan): 2 m outputs 145.600-145.7875 MHz,
// -600 kHz; 70 cm outputs 438.650-439.425 MHz, -7.6 MHz, and 430.025-430.375 MHz, +1.6 MHz (where a country uses
// them). Region 2, the US plan: 145.1-145.5 and 146.61-147.0 MHz -600 kHz, 147.0-147.4 MHz +600 kHz, 442-445 MHz
// +5 MHz, 447-450 MHz -5 MHz. Region 3: only the 2 m splits it shares with the US plan (146.61-147.4 MHz, as in
// Australia and New Zealand); its 70 cm splits differ from country to country.
static int auto_offs(int region, uint32_t hz)
{
	if (region == 1) {
		if (hz >= 145600000 && hz < 145800000) return 2;	// -600k
		if (hz >= 438650000 && hz < 439437500) return 6;	// -7.6M
		if (hz >= 430025000 && hz < 430387500) return 7;	// +1.6M
		return 0;
	}
	if (hz >= 146610000 && hz < 147000000) return 2;	// -600k
	if (hz >= 147000000 && hz < 147400000) return 1;	// +600k
	if (region == 3) return 0;
	if (hz >= 145100000 && hz < 145500000) return 2;	// -600k
	if (hz >= 442000000 && hz < 445000000) return 3;	// +5M
	if (hz >= 447000000 && hz < 450000000) return 4;	// -5M
	return 0;
}
static uint8_t ars_set;		// the offset ARS put on the VFO (0: none): taken off again when the VFO leaves the repeater range
// ARS as the VFO moves with Up / Down: the split of the new frequency, or none past the repeater range when ARS put
// it (an offset set by hand stays). It says so when the offset changes
static void ars_step(void)
{
	if (!ui_setting(SET_AUTOOFS)->v || !radio_is_vfo()) return;
	int o = auto_offs(ui_region(), rv.hz), cur = ui_setting(SET_OFFS)->v;
	if (o == cur || (!o && cur != ars_set)) return;
	ui_setting(SET_OFFS)->v = (uint8_t)o; settings_apply(SET_OFFS); ars_set = (uint8_t)o;
	toast(o ? v_offs[o] : "Offset turned off");
}
static void entry_done(void)
{
	uint32_t v = 0; int n = 0;
	for (; home_entry.frequency[n]; n++) v = v * 10 + (uint32_t)(home_entry.frequency[n] - '0');
	for (int i = n; i < 7; i++) v *= 10;		// 146 -> 146.0000, 14652 -> 146.5200
	uint32_t hz = home_entry.wide ? v * 1000 : v * 100;	// (1296 -> 1296.000)
	home_entry.frequency[0] = 0; home_entry.wide = 0;
	if (hz >= 16000000 && hz <= rf_rx_max()) {
		int was = vfo_clean(), o = 0;
		radio_vfo(hz);
		if (ui_setting(SET_AUTOOFS)->v) {		// ARS, the automatic repeater shift: the usual split for where it is (the band plan of its region)
			o = auto_offs(ui_region(), hz);
			ui_setting(SET_OFFS)->v = (uint8_t)o; settings_apply(SET_OFFS); ars_set = (uint8_t)o;
			if (o) toast(v_offs[o]);
		}
		if (!o) vfo_clean_note(was);
	}
	else toast("Out of range");
	home_live();
}

// 1.1.3: a channel number typed in channel mode: it goes as soon as another digit couldn't make a channel of this zone
static int chn_value(void) { int v = 0; for (int i = 0; home_entry.channel[i]; i++) v = v * 10 + home_entry.channel[i] - '0'; return v; }
static int chn_full(void) { return (int)strlen(home_entry.channel) >= 4 || chn_value() * 10 > zone_len(radio_zone()); }
static void chn_done(void)
{
	int v = chn_value(), z = radio_zone();
	home_entry.channel[0] = 0;
	if (v >= 1 && v <= zone_len(z)) radio_select(z, v - 1);
	else { char t[80], *p = put_s(t, "No channel "); put_u(p, (uint32_t)v, 1, ' '); toast(t); }
	home_live();
}
static void home_key(int k)
{
	if (home_entry.channel[0]) {		// 1.1.3: typing a channel number
		int n = (int)strlen(home_entry.channel);
		if (k >= K_0 && k <= K_9 && n < 4) { home_entry.channel[n] = (char)('0' + k - K_0); home_entry.channel[n + 1] = 0; if (chn_full()) chn_done(); else home_freq(); }
		else if (k == K_HASH || k == K_OK) chn_done();
		else if (k == K_BACK) { home_entry.channel[n - 1] = 0; home_freq(); }
		else if (k == K_STAR) { strcpy(home_entry.frequency, home_entry.channel); home_entry.channel[0] = 0; home_freq(); }	// a frequency instead
		return;
	}
	if (home_entry.frequency[0]) {			// typing a frequency
		int n = (int)strlen(home_entry.frequency);
		if (k >= K_0 && k <= K_9 && n < 7) { home_entry.frequency[n] = (char)('0' + k - K_0); home_entry.frequency[n + 1] = 0; if (n + 1 == 7) entry_done(); else home_freq(); }
		else if (k == K_HASH || k == K_OK) entry_done();
		else if (k == K_BACK) { home_entry.frequency[n - 1] = 0; if (!home_entry.frequency[0]) home_entry.wide = 0; home_freq(); }
		else if (k == K_STAR && rf_rx_max() > 1000000000u && n <= 4) { home_entry.wide = !home_entry.wide; home_freq(); }	// 1000 MHz and up
		return;
	}
	switch (k) {
	case K_OK: screen = S_APPS; apps_draw(); return;
	case K_UP: case K_DOWN:
		if (rv.scan) { radio_scan_skip(k == K_UP ? 1 : -1); home_live(); return; }	// scanning: on to the next, this way
		{ int z0 = radio_zone(), v0 = radio_is_vfo();
		  radio_step(k == K_UP ? 1 : -1);
		  if (v0) ars_step();			// ARS follows the VFO (EA7JRS)
		  home_live();
		  if (!v0 && radio_zone() != z0) ch_note(); }	// 1.3: channel mode went on into the next ticked zone
		return;
	case K_P1: case K_P2:
		rv.sq = (uint8_t)(k == K_P2 ? (rv.sq < 9 ? rv.sq + 1 : 9) : (rv.sq ? rv.sq - 1 : 0));
		ui_setting(SET_SQ)->v = rv.sq; settings_apply(SET_SQ);	// 1.1.3: kept across power-off (it wasn't)
		home_pills();
		if (radio_sq_now() != rv.sq) toast("This channel has its own squelch");	// 1.1.3: per-channel squelch wins
		return;
	case K_HASH: radio_scan(!radio_scanning()); home_live(); return;	// # scans (the SCAN pill shows it), as on the UV-32
	case K_BACK: if (rv.scan) { radio_scan(0); home_live(); } return;	// 1.7 (PR #180, EA7JRS): Back stops the scan where it is, as PTT does
	case K_STAR:
		if (rv.scan) {		// *: this one out until power-off; * again within 3 s: for good (1.3)
			if (skip_ms < 3000) { skip_ms = 999999; toast(radio_scan_skip_last() ? "Left out of scans for good" : "Skipped until off only"); return; }
			skip_ms = 0;
			radio_scan_lockout(); home_live(); toast("Skipped. * again: for good");
			return;
		}
		star_wait = 1; star_fired = 0; return;		// * : A/B on release, monitor when held (star_tick)
	case K_SK1: mode_button(); return;
	case K_SK2:			// DMR, after a group call: talk back to that talk group (else the FM radio)
		if (rv.mode == 1 && dmr_call.dst && dmr_call.group && radio_is_vfo()) {
			int ts = dmr_call.ts ? dmr_call.ts : ui_setting(SET_TS)->v + 1;
			radio_set_dmr(1, ui_setting(SET_CC)->v, ts, dmr_call.dst);
			char t[80], *p = put_s(t, "Talking to TG "); put_u(p, dmr_call.dst, 1, ' '); toast(t); home_live(); return;
		}
		sk2_action(); return;
	case K_SK1 + 100: return;
	}
	if (k >= K_0 && k <= K_9) {
		if (rv.scan) radio_scan(0);
		if (!radio_is_vfo() && zone_len(radio_zone()) > 1) {	// 1.1.3: channel mode: a channel number (* turns it into MHz)
			home_entry.channel[0] = (char)('0' + k - K_0); home_entry.channel[1] = 0;
			if (chn_full()) chn_done(); else home_freq();
			return;
		}
		home_entry.frequency[0] = (char)('0' + k - K_0); home_entry.frequency[1] = 0; home_freq();
	}
}

static uint32_t burst_ms;
// The channel knob: Up / Down everywhere (the next channel, the VFO by its step, a list's row, a setting), except
// the FM radio, where it tunes 0.1 MHz a click as P1 / P2 do
void ui_knob(int dir)
{
	if (screen == S_APP && app_id == A_FM) ui_key(dir > 0 ? K_P2 : K_P1);
	else if (screen == S_APP && app_id == A_SCOPE) ui_key(dir > 0 ? K_HASH : K_STAR);	// the scope's marker
	else ui_key(dir > 0 ? K_UP : K_DOWN);
}

// 1.3: what a crash shows (board.c's trap calls it, the interrupts off): which exception and where, for a report.
// Nothing of the interface's state is used: the colours and places are fixed.
void ui_crash_screen(uint32_t vec, uint32_t pc)
{
	static const char hx[] = "0123456789ABCDEF";
	const color_t bk = RGB(0, 0, 0), dim = RGB(170, 180, 190);
	char t[80], *p;
	gfx_fill(0, 0, 240, 320, bk);
	gfx_text_c(&f_med, SAFE_W / 2, 56, "WaveX stopped", RGB(255, 69, 58), bk);
	p = put_s(t, "Error "); p = put_u(p, vec, 1, ' '); p = put_s(p, " at ");
	for (int i = 28; i >= 0; i -= 4) *p++ = hx[(pc >> i) & 15];
	*p = 0;
	gfx_text_c(&f_small, SAFE_W / 2, 104, t, RGB(255, 255, 255), bk);
	gfx_text_c(&f_tiny, SAFE_W / 2, 130, "WaveX " WAVEX_VERSION, dim, bk);
	gfx_text_c(&f_small, SAFE_W / 2, 170, "Turn the radio off", RGB(255, 255, 255), bk);
	gfx_text_c(&f_small, SAFE_W / 2, 192, "and on again", RGB(255, 255, 255), bk);
	gfx_text_c(&f_tiny, SAFE_W / 2, 240, "A photo of this screen helps", dim, bk);
	gfx_text_c(&f_tiny, SAFE_W / 2, 257, "us fix it: wavexradio.com", dim, bk);
}

void ui_key(int k)
{
	idle_key_ms = 0; led_emerg_rx = 0;
	radio_wake();
	if (screen == S_PIN) {
		switch (pin_key(k)) {
		case PIN_CANCEL: screen = S_SETTINGS; settings_draw(); break;
		case PIN_SAVED: screen = S_SETTINGS; settings_draw(); toast("PIN set"); break;
		case PIN_UNLOCKED: ui_open_home(); break;
		case PIN_STAY: break;
		}
		return;
	}
	if (screen == S_PC) { pc_progress_key(&screen); return; }	// 1.3.1: a key while the PC works does nothing; after, back
	if (k != K_PTT && !rv.tx && radio_on_b()) radio_b_back();	// dual watch had side B on the receiver: a key is for side A
	ui_key2(k);
	if (theme_redraw) { theme_redraw = 0; ui_redraw(); }
}
static void ui_key2(int k)
{
	if (rv.tx) {				// while transmitting: SK1 sends a 1750 Hz burst (repeater access)
		// 1.5 (video: talking hands-free in a call, P2 started it and nothing stopped it but the power knob): the
		// Call app keeps its keys while it transmits: P2 back to listening, P1 mute, Back / OK end the call
		if (screen == S_APP && app_id == A_CALL && (k == K_P1 || k == K_P2 || k == K_BACK || k == K_OK)) { call_key(k); return; }
		if (k == K_SK1) { radio_burst(1); burst_ms = 1000; toast("1750 Hz"); }
		else if ((k >= K_0 && k <= K_9) || k == K_STAR || k == K_HASH) {	// FM: the key's DTMF digit on the air
			char ch = k == K_STAR ? '*' : k == K_HASH ? '#' : (char)('0' + k - K_0);
			if (radio_dtmf(ch)) { char t[8] = "DTMF  "; t[5] = ch; toast(t); }
		}
		return;
	}
	if (key_lock) {				// 1.5: a key whose hold job is Key lock unlocks too, held again
		int ls = long_setting(k);
		if (ls >= 0 && ui_setting(ls)->v == 10 && keys11_key(k)) return;
		if (k != K_BACK) toast(ls >= 0 && ui_setting(ls)->v == 10 ? "Hold it to unlock" : "Hold Back to unlock");
		return;
	}
	if (keys11_key(k)) return;
	switch (screen) {
	case S_HOME: home_key(k); break;
	case S_APPS: apps_key(k); break;
	case S_SETTINGS: settings_key(k); break;
	case S_ABOUT: if (k == K_BACK) { screen = S_SETTINGS; settings_draw(); } break;
	case S_APP: app_key(k); break;
	case S_PIN: case S_PC: break;	// handled before normal key dispatch
	}
}

// A new text with the Text app closed: an iPhone-style banner across the top, as the UV-32 shows it (the
// Messages icon, MESSAGES, "now", the sender and the text); it goes after five seconds (the toast's redraw)
static void text_banner(const char *msg, uint32_t from, int dmr)	// (dmr: a DMR ID, shown with its callsign when known)
{
	const color_t bg = C_GROUP;
	char t[80], *p;
	gfx_round(2, 2, SAFE_W - 4, 76, 16, bg, C_BG);
	gfx_round(12, 10, 26, 26, 7, C_GREEN, bg);
	gfx_icon(15, 13, icons_small[IC_CHAT], ICON_SMALL, C_WHITE, C_GREEN);
	gfx_text(&f_tiny, 46, 15, "MESSAGES", C_DIM, bg);
	gfx_text_r(&f_tiny, SAFE_W - 14, 15, "now", C_DIM, bg);
	p = put_s(t, "From "); if (dmr) put_caller(p, from, 0); else put_u(p, from, 1, ' ');
	gfx_text(&f_small, 14, 36, t, C_TEXT, bg);
	text_fit(&f_small, 14, 55, msg, C_DIM, bg, SAFE_W - 14);
	active_toast.remaining_ms = 5000;
	chime();
}

void ui_demo_banner(void) { text_banner("HI FROM THE UV-32, HOW ARE YOU DOING TODAY", 167, 0); }	// the simulator's picture

void ui_tick_start(uint32_t ms)
{
	sats_check_tuning();
	pc_progress_tick(&screen);
	if (ui_setting(SET_THEME)->v == 10) { static int was_up = -1; static uint16_t t; if (++t >= 3000 || was_up < 0) { t = 0; int d = sun_up(); if (d != was_up) { was_up = d; gfx_theme(d ? 9 : 10); ui_redraw(); } } }	// APRS+ auto: every 30 s
	if (ui_setting(SET_THEME)->v == 8) { static int was_day = -1; int d = rv.hour >= 7 && rv.hour < 19; if (d != was_day) { was_day = d; gfx_theme(d ? 3 : 0); ui_redraw(); } }	// Auto theme
	{ static uint32_t up_ms; if (up_ms < 2000 && (up_ms += ms) >= 2000 && ui_setting(SET_SCANBOOT)->v && !radio_scanning() && screen == S_HOME) { radio_scan(1); home_live(); } }	// Scan at start
}

void ui_tick_input_and_inbox(uint32_t ms)
{
	tx_tap_ms += ms;
	if (nument_want && screen == S_SETTINGS) { int w = nument_want; nument_want = 0; nument_open(w); }
	{ static uint8_t once; if (!once) { once = 1; if (saved.x[136] == 1) radio_dual(1); } }	// 1.3: dual watch as it was at power-off
	{ static uint32_t up_ms, ib_seq; up_ms += ms; inbox_clock(rv.hour, rv.minute, up_ms / 60000u); dmr_clock_min = (uint16_t)(rv.hour * 60 + rv.minute);	// EA7JRS: the inbox's clock; a new message shows
	  if (inbox_seq != ib_seq) { ib_seq = inbox_seq; if (screen == S_APPS) apps_draw(); else if (screen == S_APP && (app_id == A_INBOX || app_id == A_MSGS) && inbox_seq != inbox_drawn_seq) app_draw(); } }	// (not again for what it showed when opened)
	keys11_tick(ms); star_tick(ms); gw_tick(ms); contacts_tick(ms); ssdv_tick(); mt_ms += ms; del_ms += ms; tr_clear_ms += ms; if (skip_ms < 999999) skip_ms += ms;
	wx_same_tick(ms); wxalert_tick(ms); sleep11_tick(ms); pass_alarm_tick(ms);
}

void ui_tick_activity(uint32_t ms)
{
	dmrchk_tick(ms, ui_is_app(A_DMRCHK) && !active_toast.remaining_ms);
	{ static uint32_t fc_t, vr_t; if (screen == S_APP && app_id == A_FCOUNT && (fc_t += ms) >= 250) { fc_t = 0; fcount_draw(0); }
	  if (screen == S_APP && app_id == A_VOR && (vr_t += ms) >= 300) { vr_t = 0; vor_draw(0); }
	  { static uint32_t tk_t, tk_n; if (screen == S_APP && app_id == A_TRACKAPP && !active_toast.remaining_ms && (tk_t += ms) >= 1000) { tk_t = 0; if (track_points() != tk_n) { tk_n = track_points(); trackapp_draw(); } } } }
	// 1.1.2: unlocking works on every screen (auto-lock can lock in a menu, where only Home took the hold: issue #54)
	if (raw_key == K_BACK && (screen == S_HOME || key_lock) && !lock_fired && (raw_ms += ms) >= 1500) {
		lock_fired = 1; key_lock = !key_lock;
		status_bar(); toast(key_lock ? "Keys locked" : "Keys unlocked");
	}
	if (screen == S_APP && app_id == A_GAME) games_tick(ms);
	if (screen == S_APP && app_id == A_TONE) tone_tick(ms); else radio_tone_find(0);	// (the finder only while its app is up)
	{ static uint32_t sm_t; if (screen == S_APP && app_id == A_SMETER && (sm_t += ms) >= 100) { sm_t = 0; smeter_draw(0); }
	  if (screen == S_APP && app_id == A_WAYPT) waypt_tick(ms);	// 1.7: the list's distances, the rose; second presses time out
	  if (screen == S_APP && app_id == A_WIRESX) wiresx_tick(ms);	// (PR #120: the node's answers and its rooms as they come)
	  if (screen == S_APP && app_id == A_NET && !active_toast.remaining_ms && (net_hits() != net_seen || net_up() != net_was)) net_draw(0); }
	call_tick(ms);
}

void ui_tick_radio_feedback(uint32_t ms)
{
	if (rf_atten_on() && !(screen == S_APP && app_id == A_HUNT)) { rf_atten(0); radio_retune(); }	// 1.5: Hunt's attenuator, Hunt's alone
	if (radio_rpt_fail_take()) { beep_tone(660, 180); beep_tone(0, 60); beep_tone(330, 320); beep_done(); }	// the repeater didn't answer: two falling tones
	{ static uint32_t ok_ms; if (radio_rpt_ok_take()) { beep_quick(1320, 60); ok_ms = 1; }	// it answered: one short high beep (in TX)
	  else if (ok_ms && (ok_ms += ms) >= 400) { ok_ms = 0; voice_idle_check(); } }	// then the speaker off (dmr_poll doesn't while sending)
	{	// End beep: a short tone when a signal heard for a second or more ends; and a warning 10 s before the TX limit
		static uint32_t rx_ms; static int warned;
		if (rv.rx && !rv.tx) rx_ms += ms;
		else { if (rx_ms >= 1000 && !rv.tx && ui_setting(SET_ENDBEEP)->v) { beep_tone(1200, 70); beep_done(); } rx_ms = 0; }
		uint32_t lim = tot_s[ui_setting(SET_TOT)->v];
		if (!rv.tx) warned = 0;
		else if (lim && !warned && radio_tx_seconds() + 10 >= lim) { warned = 1; toast("TX limit in 10 s"); }
	}
	{ static uint32_t off_seq; if (dmr_offer_seq != off_seq) { off_seq = dmr_offer_seq; if (dmr_offer[0]) { char w[80], *q = put_s(w, "Channel shared: "); for (int i = 0; i < 14 && dmr_offer[i] && dmr_offer[i] != '|'; i++) *q++ = dmr_offer[i]; *q = 0; toast(w); chime(); } } }
	{	// Share position: 1 s after a DMR transmission ends, at most every 2 minutes
		static int was_tx; static uint32_t wait_ms, since_ms = 120000;
		if (since_ms < 120000) since_ms += ms;
		if (rv.tx) { was_tx = rv.mode == 1; wait_ms = 0; }
		else if (was_tx && (wait_ms += ms) >= 1000) {
			was_tx = 0;
			if (ui_setting(SET_SHAREPOS)->v && since_ms >= 120000 && radio_share_position()) since_ms = 0;
		}
	}
}


void ui_tick_idle(uint32_t ms)
{
	detect_tick(ms);
	{	// Auto lock (Settings): the keys lock after this long without a key (PTT still works)
		static const uint32_t al[] = { 0, 60000, 120000, 300000, 600000 };
		idle_key_ms += ms;
		uint32_t lim = al[ui_setting(SET_AUTOLOCK)->v % 5];
		if (lim && !key_lock && idle_key_ms > lim && screen != S_PIN) { key_lock = 1; if (screen == S_HOME) { status_bar(); toast("Keys locked"); } }
	}
	mo_tap_ms += ms; ch_tap_ms += ms;
	cwb_tick(ms);		// the CW beacon and the fox (cwb.inc)
	{ static uint32_t ca; if (screen == S_APP && app_id == A_MORSE && mo_page && (ca += ms) >= 1000) { ca = 0; cwb_draw(0); } }
	{ static uint32_t ga; if (screen == S_APP && app_id == A_RSSI && (ga += ms) >= (uint32_t)gr_secs[gr_win] * 1000u / GR_W) { ga = 0; graph_draw(0); } }
#ifdef WAVEX_VOX
	settings_vox_tick(ms);
	{ static int vs = -1; int v = radio_vox_on() + (rv.vox ? 2 : 0); if (v != vs) { vs = v; if (screen != S_ABOUT && !active_toast.remaining_ms) status_bar(); } }	// 1.5: VOX in the top bar
#endif
	{	// texts: always while Text is up; on an FM channel or VFO also in the background when Settings > Text alerts is on
		int text_app = screen == S_APP && app_id == A_TEXT;
		int bg = ui_setting(SET_TEXTBG)->v && rv.mode == 0 && !rv.am && !rv.scan && !rv.dual && screen != S_APP;
		if (!text_app) radio_text_listen(bg ? 2 : 0);
	}
}

void ui_tick_location(uint32_t ms)
{
	{ static uint32_t rg; if ((rg += ms) >= 1000) { rg = 0; region_update(); } }	// the band plan follows the position
	if (screen == S_APP && app_id == A_SAT) sat_work();	// pass search, bit by bit (sat_ui.inc)
	if (gps.fix) {
		int32_t dla = gps.lat_e5 - saved.last_lat, dlo = gps.lon_e5 - saved.last_lon;
		if (saved.last_lat == 0x7FFFFFFF || dla > 2000 || dla < -2000 || dlo > 3000 || dlo < -3000) {
			saved.last_lat = gps.lat_e5; saved.last_lon = gps.lon_e5; settings_dirty();
		}
	}
}

void ui_tick_tx_display(uint32_t ms)
{
	if (burst_ms) { burst_ms = burst_ms > ms ? burst_ms - ms : 0; if (!burst_ms) radio_burst(0); }
	if (rv.tx && screen == S_HOME && !active_toast.remaining_ms) {	// the TX seconds counter
		static uint32_t txd; txd += ms;
		if (txd >= 1000) { txd = 0; home_info(); }
	}
}

void ui_tick_toast(uint32_t ms)
{
	if (!toast_expired(&active_toast, ms)) return;
	if (screen == S_APP && app_id == A_FM) fm_redraw();
	else if (screen == S_PIN) pin_part();
	else if (screen == S_APP) {
		if (active_list.hint_y >= 274 && active_list.hint_y < SAFE_H) {	// a list: its line of keys is painted whole again, so not cleared first
			int hb = active_list.hint_y + f_tiny.h + (active_list.hint_two_lines ? 15 : 0);	// (1.7: a hint can take two lines)
			gfx_fill(0, 274, SAFE_W, active_list.hint_y - 274, C_BG);
			if (hb < SAFE_H) gfx_fill(0, hb, SAFE_W, SAFE_H - hb, C_BG);
		} else gfx_fill(0, 274, SAFE_W, SAFE_H - 274, C_BG);
		redraw_soft = 1; app_draw(); redraw_soft = 0;
	}
	else ui_redraw();
}

void ui_tick_status(uint32_t ms)
{
	static uint8_t last_minute = 255, last_hour = 255, last_batt = 255;
	if (clock_update_time(ms)) last_minute = 255;
	if (rv.minute != last_minute || rv.hour != last_hour || rv.battery != last_batt) {	// 1.5: the hour too (a new time zone)
		last_minute = rv.minute; last_hour = rv.hour; last_batt = rv.battery;
		if (screen != S_ABOUT && !active_toast.remaining_ms) status_bar();
		if (screen == S_HOME && !active_toast.remaining_ms) home_gps();
	}
}

typedef struct {
	char name[17];
	uint32_t hz, src, tg, dmr_call_seq;
	uint8_t scan, dual, tx, mode, level, rx;
	int roaming;
} ui_receiver_display_t;

static void receiver_display_update(ui_receiver_display_t *seen)
{
	if (radio_changed()) {
		if (screen == S_HOME && !home_entry.frequency[0] && !home_entry.channel[0]) {
			if (rv.level != seen->level || rv.rx != seen->rx) { home_meter(); home_info(); home_name(); }
			{ int rk = radio_roam_kept();	// (EA7JRS: roaming keeps the TG: the label changes)
			  if (rv.mode == 1 && (rv.src != seen->src || rv.tg != seen->tg || rv.rx != seen->rx || dmr_call.seq != seen->dmr_call_seq || rk != seen->roaming)) { seen->dmr_call_seq = dmr_call.seq; seen->roaming = rk; home_side_b(); } }
			if (strcmp(rv.name, seen->name) || rv.hz != seen->hz || rv.scan != seen->scan || rv.dual != seen->dual || rv.mode != seen->mode) {
				home_live(); if (rv.dual != seen->dual || rv.mode != seen->mode) home_side_b();	// 1.4: and the lower card when the mode changes (the air band: AM)
			}
		}
		if (screen == S_APP && app_id == A_SCAN) scan_draw_part(0);
		if (rv.tx != seen->tx) {		// a transmission ended by itself (TX limit)
			if (!rv.tx && screen == S_HOME) { home_live(); if (radio_tx_why()[0]) toast(radio_tx_why()); }
			seen->tx = rv.tx;
		}
		seen->level = rv.level; seen->rx = rv.rx; seen->src = rv.src; seen->tg = rv.tg; strcpy(seen->name, rv.name); seen->hz = rv.hz;
		seen->scan = rv.scan; seen->dual = rv.dual; seen->mode = rv.mode;
	}
}

void ui_tick_live(uint32_t ms)
{
	// the radio: the home card follows the receiver; the live apps follow their data
	static uint32_t live_acc;
	static ui_receiver_display_t seen = { .level = 255, .rx = 255 };
	live_acc += ms;
	// 1.3: the meter and its line follow the signal while a message is up too (a message is on the bottom card): a newly
	// typed frequency showed the last one's signal until its message had gone
	{ static uint8_t t_lv, t_rx, t_bl;
	  if (active_toast.remaining_ms && screen == S_HOME && !home_entry.frequency[0] && !home_entry.channel[0] && (rv.level != t_lv || rv.rx != t_rx || rv.blocked != t_bl)) { home_meter(); home_info(); home_name(); }
	  t_lv = rv.level; t_rx = rv.rx; t_bl = rv.blocked; }
	if (live_acc >= 100 && !active_toast.remaining_ms) {
		live_acc = 0;
		home_update_mic(screen == S_HOME && !home_entry.frequency[0] && !home_entry.channel[0]);
		receiver_display_update(&seen);
		aprs_ui_tick(idle_key_ms);
		{	// a page came in (POCSAG or FLEX): light the screen (main.c) and, one tick later, the chime
			static uint32_t seen; int v = ui_setting(SET_PAGEALERT)->v;
			if (page_snd && !page_wake) { page_snd = 0; chime(); }
			if (pager_seq != seen) { seen = pager_seq; if (v != 2) { page_wake = 1; page_snd = v == 0; } }
		}
		{ int pn = pocsag_new(); if (pn && !(screen == S_APP && app_id == A_PAGER)) led_unread |= 4; if (pn && screen == S_APP && app_id == A_PAGER && page_view < 0) { list_set(&active_list, npages, 0, pager_row); list_tall(&active_list); pager_draw(); } }
		if (sstv_new() && screen == S_APP && app_id == A_SSTV) sstv_status();
		if (screen == S_APP && app_id == A_SCOPE && scope_pass() != scope_seen) { scope_seen = scope_pass(); scope_sweep(); }
		if (screen == S_APP && app_id == A_HUNT && !hunt_mode) hunt_tick();
		{ static int fx; if (screen == S_APP && app_id == A_HUNT && hunt_mode && ++fx >= 2) { fx = 0; hunt_draw(0); } }
	}
}

static void text_alerts_tick(void)
{
	{	// a text came in with Text not open: a banner, as the UV-32 shows it
		static int seen_n = -1;
		if (seen_n < 0) seen_n = wxt.n;
		if (wxt.n < seen_n) seen_n = wxt.n;
		if (wxt.n > seen_n) {
			const wx_msg_t *m = &wxt.log[wxt.n - 1];
			if (m->st == WX_GOT && !(screen == S_APP && app_id == A_TEXT)) {
				text_banner(m->t, (uint32_t)m->from, 0); led_unread |= 2;
			}
			seen_n = wxt.n;
		}
	}
	{	// 1.6 (GitHub bug 41, OE1PNN): a DMR text with Text not open: the banner too (it came for WaveX's own texts only,
		// so a received DMR text went unnoticed), the screen lit, and "TXT n" on the top bar until the Text app is opened
		static uint32_t dseq; static int dfirst = 1;
		if (dfirst) { dfirst = 0; dseq = dmr_msg_seq; }
		if (dmr_msg_seq != dseq) {
			dseq = dmr_msg_seq;
			const dmr_msg_t *m = dmr_nmsg ? &dmr_msgs[dmr_nmsg - 1] : 0;
			if (m && !m->mine && !(screen == S_APP && (app_id == A_TEXT || app_id == A_CHATS))) {
				if (unread_txt < 99) unread_txt++;
				led_unread |= 2; page_wake = 1;
				if (screen == S_HOME) status_bar();	// (first: the banner goes over its top)
				if (screen != S_PIN && screen != S_PC) text_banner(m->text, m->src, 1);
			}
		}
	}
}

static void missed_call_tick(void)
{
	// 1.6 (GitHub bug 42, OE1PNN): a DMR private call to this radio's ID lights the screen. Not answered (nothing sent
	// within 20 s of its end): "Missed call" with the caller, a chime, "CALL n" on the top bar until Recent calls or the
	// Call app is opened, and the caller in the Call app's recents (OK there calls back)
	static uint32_t pc_src, pc_ms; static uint8_t pc_on, pc_wait;
	uint32_t me = radio_dmr_id();
	int priv = rv.rx && rv.mode == 1 && !rv.group && rv.src && me && rv.tg == me;
	if (priv && !pc_on) { pc_on = 1; pc_wait = 0; pc_src = rv.src; page_wake = 1; }
	else if (pc_on && !rv.rx) { pc_on = 0; pc_wait = 1; pc_ms = 0; }
	if (pc_wait) {
		if (rv.tx) pc_wait = 0;			// answered
		else if ((pc_ms += 1000) >= 20000) {
			pc_wait = 0;
			if (missed_calls < 99) missed_calls++;
			led_unread |= 8; page_wake = 1;
			cl_recent(pc_src, 2, 0);
			if (screen == S_HOME) status_bar();	// (first: the banner goes over its top)
			if (screen != S_PIN && screen != S_PC) {
				char w[80], *q = put_s(w, "From "); q = put_caller(q, pc_src, 0); q = put_s(q, "   "); time_text(q);
				gfx_round(2, 2, SAFE_W - 4, 60, 16, C_GROUP, C_BG);
				gfx_round(12, 10, 26, 26, 7, C_ORANGE, C_GROUP);
				gfx_icon(15, 13, icons_small[IC_PHONE], ICON_SMALL, C_WHITE, C_ORANGE);
				gfx_text(&f_tiny, 46, 15, "MISSED PRIVATE CALL", C_DIM, C_GROUP);
				text_fit(&f_small, 14, 38, w, C_TEXT, C_GROUP, SAFE_W - 14);
				active_toast.remaining_ms = 5000;
			}
			chime();
		}
	}
}

static void message_and_monitor_refresh(void)
{
	if (screen == S_APP && app_id == A_RADIOCHK) radiochk_draw(0);
	if (screen == S_APP && app_id == A_SAT) sats_refresh(&active_list);
	p25_track();
	if (screen == S_APP && app_id == A_P25) p25_draw(0);
	{ static uint32_t ts1, ts2; if (screen == S_APP && app_id == A_TEXT && (wxt.seq != ts1 || dmr_msg_seq != ts2)) { ts1 = wxt.seq; ts2 = dmr_msg_seq; text_draw(0); } }
	if (screen == S_APP && app_id == A_CHATS && dmr_msg_seq != chat_drawn_seq && chv != CHV_NEW) { if (chv == CHV_CHAT) chat_draw(0); else chats_draw(); }	// Chats: a text in, or yours sent
	{ static uint32_t vs; if (screen == S_APP && app_id == A_CHATS && chv == CHV_CHAT && chat_via_sig() != vs) { vs = chat_via_sig(); chat_via(); } }	// another channel: says where texts go now
	signals_refresh();
}

static void gps_clock_refresh(void)
{
	static uint8_t last_fix = 255;
	if (screen == S_APP && app_id == A_GPS) gps_draw_part(0);
	clock_second_refresh();
	if (gps.fix != last_fix) { last_fix = gps.fix; if (screen == S_HOME && !active_toast.remaining_ms) { home_gps(); status_bar(); } }
	else if (screen == S_HOME && !active_toast.remaining_ms) home_gps();
}

void ui_tick_second(uint32_t ms)
{
	static uint32_t redraw_acc;
	redraw_acc += ms;
	if (redraw_acc < 1000) return;
	text_alerts_tick();
	missed_call_tick();
	message_and_monitor_refresh();
	home_digital_refresh(screen == S_HOME && !home_entry.frequency[0] && !home_entry.channel[0] && !active_toast.remaining_ms);
	fm_status_refresh();
	redraw_acc = 0;
	gps_clock_refresh();
}
