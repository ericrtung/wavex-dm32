// SPDX-License-Identifier: GPL-3.0-or-later
// ---- the channel editor (your zones): Up/Down field, P1 P2 / OK change, digits type, Back saves, * cancels ----
// 1.7: the rows follow the channel's mode, each digital mode with its own settings (chmode.h). "Default" is the
// radio's own setting (Contacts, Settings), so a field left alone works as before (the UI pass: "Default" read badly). Included by wx11.inc
#include "chmode.h"
#include "dstar_refl.h"
#include "m17_refl.h"

enum { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_WIDE, EF_RXT, EF_TXT, EF_TG, EF_CC, EF_TS, EF_GRP, EF_RXG, EF_SQ, EF_POW, EF_SCAN,
	EF_ID, EF_NAC, EF_TNAC, EF_SEL, EF_RAN, EF_TRAN, EF_DCC, EF_DGTX, EF_DGRX, EF_ROOM,
	EF_CAN, EF_CANONLY, EF_M17TO, EF_M17REF, EF_M17MOD, EF_DSROUTE, EF_DSRPT, EF_DSUR, EF_DSREF, EF_DSNUM, EF_DSMOD, EF_YSFVW, EF_N };
static const char *const ef_label[EF_N] = { "Name", "Receive", "Transmit", "Mode", "Width", "RX tone", "TX tone", "Talk group", "Color code",
	"Timeslot", "Call", "RX list", "Squelch", "Power", "Scan",
	"My ID", "NAC", "TX NAC", "Hear", "RAN", "TX RAN", "Color code", "DG-ID TX", "DG-ID RX", "Room",
	"CAN", "Hear", "Talk to", "Reflector", "Module", "Route", "Repeater", "To (UR)", "Reflector", "Ref number", "Ref module", "Voice" };
// 1.1.3: every mode (dPMR was missing), and AM / SSB receive (100 / 101 here: the record's flags, chan_t.am)
static const uint8_t ed_modes[] = { 0, 100, 101, 1, 2, 3, 4, 5, 6, 7, 8 };
#define ED_NMODES ((int)sizeof ed_modes)
static const char *ed_mode_txt(int m) { static const char *const n[] = { "FM", "DMR", "NXDN", "P25", "NXDN96", "dPMR", "YSF", "M17", "D-STAR" }; return m == 100 ? "AM (RX)" : m == 101 ? "SSB (RX)" : n[m >= 0 && m <= 8 ? m : 0]; }
static int ed_mode_of(const chan_t *c) { return c->digital ? c->digital : c->am == 1 ? 100 : c->am == 2 ? 101 : 0; }
static chan_t ed_c; static int ed_mz, ed_i, ed_typing; static char ed_buf[16];
static int ed_back_app;
static uint8_t ed_rows[20]; static int ed_nr;	// 1.7: the rows of this channel's mode
static chan_t ed_o;		// the channel as it was opened: its mode's settings come back if the mode is stepped away and back
static const char *ed_msg;	// a message for after the screen is drawn again (a toast drawn first would be drawn over)
static void ed_say(const char *s) { ed_msg = s; }
static int ed_dsk;	// the D-STAR reflector kind picked while its number isn't set yet
static void ed_row(int i, char *a, char *b);
static uint16_t tone_step(uint16_t t, int dir)	// Off, the 50 CTCSS tones, then the 208 DCS codes (normal, inverted)
{
	int i = 0;
	if (t & 0x8000) { for (int k = 0; k < 104; k++) if (dcs_codes[k] == (t & 0x1FF)) i = 51 + k + (t & 0x4000 ? 104 : 0); }
	else for (int k = 0; k < 51; k++) if (ctcss[k] == t) i = k;
	i = (i + dir + 259) % 259;
	if (i < 51) return ctcss[i];
	i -= 51; return (uint16_t)(0x8000 | (i >= 104 ? 0x4000 : 0) | dcs_codes[i % 104]);
}
static uint32_t ed_parse_mhz(const char *b)	// "14652" -> 146.520 MHz; "*" is the decimal point; 3 digits of MHz otherwise
{
	uint32_t mhz = 0, frac = 0; int fd = 0, dot = -1, nd = 0;
	for (int i = 0; b[i]; i++) if (b[i] == '.') dot = i;
	for (int i = 0; b[i]; i++) {
		if (b[i] == '.') continue;
		int d = b[i] - '0';
		int in_mhz = dot >= 0 ? i < dot : nd < 3;
		if (in_mhz) mhz = mhz * 10 + (uint32_t)d; else if (fd < 6) { frac = frac * 10 + (uint32_t)d; fd++; }
		nd++;
	}
	while (fd < 6) { frac *= 10; fd++; }
	return mhz * 1000000u + frac;
}

// ---- the rows of each mode ----
#define END 0xFF
static const uint8_t er_fm[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_WIDE, EF_RXT, EF_TXT, EF_SQ, EF_POW, EF_SCAN, END };
static const uint8_t er_rx[] = { EF_NAME, EF_RX, EF_MODE, EF_WIDE, EF_SQ, EF_SCAN, END };	// AM, SSB: receive only
static const uint8_t er_dmr[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_CC, EF_TS, EF_TG, EF_GRP, EF_RXG, EF_ID, EF_POW, EF_SCAN, END };
static const uint8_t er_p25[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_NAC, EF_TNAC, EF_TG, EF_GRP, EF_RXG, EF_SEL, EF_ID, EF_POW, EF_SCAN, END };
static const uint8_t er_nxdn[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_RAN, EF_TRAN, EF_TG, EF_GRP, EF_RXG, EF_SEL, EF_ID, EF_POW, EF_SCAN, END };
static const uint8_t er_dpmr[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_DCC, EF_TG, EF_GRP, EF_RXG, EF_SEL, EF_ID, EF_POW, EF_SCAN, END };
static const uint8_t er_ysf[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_YSFVW, EF_DGTX, EF_DGRX, EF_ROOM, EF_POW, EF_SCAN, END };	// 1.7: Voice DN / VW
static const uint8_t er_m17[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_CAN, EF_CANONLY, EF_M17TO, EF_M17REF, EF_M17MOD, EF_POW, EF_SCAN, END };
static const uint8_t er_ds[] = { EF_NAME, EF_RX, EF_TX, EF_MODE, EF_DSROUTE, EF_DSRPT, EF_DSUR, EF_DSREF, EF_DSNUM, EF_DSMOD, EF_POW, EF_SCAN, END };
static int ed_shown(int f)	// a row that only matters with another's value
{
	char nm[8];
	switch (f) {
	case EF_DSRPT: { int r = chm_ds_route(&ed_c); return r >= 1 && r <= 26; }
	case EF_DSNUM: case EF_DSMOD: return DSREFL_KIND(chm_ds_refl(&ed_c)) != DSR_NONE || ed_dsk;
	case EF_M17MOD: return chm_m17_refl(&ed_c, nm, 0);
	}
	return 1;
}
static void ed_build(void)	// the mode's rows; the row in use stays the same field where it can
{
	int cur = active_list.count > 0 && active_list.selected < ed_nr ? ed_rows[active_list.selected] : EF_NAME, m = ed_mode_of(&ed_c);
	const uint8_t *r = m == 100 || m == 101 ? er_rx : m == CHM_DMR ? er_dmr : m == CHM_P25 ? er_p25 : m == CHM_NXDN || m == CHM_NXDN96 ? er_nxdn :
		m == CHM_DPMR ? er_dpmr : m == CHM_YSF ? er_ysf : m == CHM_M17 ? er_m17 : m == CHM_DSTAR ? er_ds : er_fm;
	ed_nr = 0;
	for (; *r != END; r++) if (ed_shown(*r)) ed_rows[ed_nr++] = *r;
	int sel = 0, top = active_list.top, had = active_list.count > 0; for (int i = 0; i < ed_nr; i++) if (ed_rows[i] == cur) sel = i;
	list_set(&active_list, ed_nr, sel, ed_row);
	if (had) {			// the same view where it can be (a row that comes or goes moves only the rows below it)
		if (top > ed_nr - list_visible(&active_list)) top = ed_nr - list_visible(&active_list);
		if (top < 0) top = 0;
		if (sel >= top && sel < top + list_visible(&active_list)) active_list.top = top;
	}
}
static int ed_kind(void)	// the talk group names that go with the mode (chans.h)
{
	switch (ed_c.digital) { case CHM_DMR: return TGN_DMR; case CHM_P25: return TGN_P25; case CHM_NXDN: case CHM_NXDN96: return TGN_NXDN; case CHM_DPMR: return TGN_DPMR; }
	return 0;
}
static int ed_dec(uint32_t hz) { return hz % 100 == 0 ? 4 : hz % 10 == 0 ? 5 : 6; }	// 1.7: 446.10625 shows whole (it showed 446.1062)
static char *put_hex3(char *p, int v) { static const char hx[] = "0123456789ABCDEF"; *p++ = hx[(v >> 8) & 15]; *p++ = hx[(v >> 4) & 15]; *p++ = hx[v & 15]; *p = 0; return p; }
static char *put_named(char *p, int kind, uint32_t n)	// "3100 USA" (the saved name, if any)
{
	p = kind == TGN_DPMR ? dpmr_id_put(p, n) : put_u(p, n, 1, ' ');	// (1.7: dPMR's as a dPMR radio shows it, "123456*")
	const char *nm = kind ? chans_tg_name(kind, n) : 0;
	if (nm) { *p++ = ' '; p = put_s(p, nm); }
	return p;
}
static void ed_row(int i, char *a, char *b)
{
	int f = i < ed_nr ? ed_rows[i] : EF_NAME, m = ed_c.digital;
	const char *lab = ef_label[f];
	if (f == EF_TG) lab = m == CHM_DPMR ? "Talk to" : ed_c.group ? "Talk group" : "Private ID";	// 1.7: one word for each, every mode
	put_s(a, lab);
	if (ed_typing && i == active_list.selected) { char *p = put_s(b, ed_buf); put_s(p, "_"); return; }
	char nm[8]; int v;
	if (f == EF_ID && m == CHM_DPMR && chm_own_id(&ed_c)) { dpmr_id_put(b, chm_own_id(&ed_c)); return; }	// 1.7: 7 digits, as a dPMR radio shows it (0000042)
	switch (f) {
	case EF_NAME: put_s(b, ed_c.name); break;
	case EF_RX: put_freq(b, ed_c.rx, ed_dec(ed_c.rx)); break;
	case EF_TX: if (!ed_c.tx) put_s(b, "RX only"); else if (ed_c.tx == ed_c.rx) put_s(b, "Same"); else put_freq(b, ed_c.tx, ed_dec(ed_c.tx)); break;
	case EF_MODE: put_s(b, ed_mode_txt(ed_mode_of(&ed_c))); break;
	case EF_WIDE: put_s(b, ed_c.wide ? "Wide" : "Narrow"); break;
	case EF_RXT: put_tone(b, ed_c.rx_tone); break;
	case EF_TXT: put_tone(b, ed_c.tx_tone); break;
	case EF_TG:
		if (!ed_c.tg) put_s(b, m == CHM_DMR ? "-" : "Default");
		else if (m == CHM_DPMR && ed_c.tg == 0xFFFFFF) put_s(b, "All call");
		else if ((m == CHM_P25 || m == CHM_NXDN || m == CHM_NXDN96) && ed_c.tg == 65535 && ed_c.group) put_s(b, "All call");
		else if (ed_c.group || m == CHM_DPMR) put_named(b, ed_kind(), ed_c.tg);
		else put_u(b, ed_c.tg, 1, ' ');
		break;
	case EF_CC: put_u(b, ed_c.cc, 1, ' '); break;
	case EF_TS: put_s(b, ed_c.ts == 2 ? "2" : "1"); break;
	case EF_GRP: put_s(b, ed_c.group ? "Group" : "Private"); break;
	case EF_RXG: if (!ed_c.rxg) put_s(b, "None"); else { char n9[9] = ""; char *p = put_u(b, ed_c.rxg, 1, ' '); chans_rxg(ed_c.rxg, n9, 0); if (n9[0]) { *p++ = ' '; put_s(p, n9); } } break;
	case EF_SQ: if (!ed_c.sq) put_s(b, "Default"); else put_u(b, (uint32_t)(ed_c.sq - 1), 1, ' '); break;
	case EF_POW: put_s(b, ed_c.power == 1 ? "Low" : ed_c.power == 2 ? "Mid" : ed_c.power == 3 ? "High" : "Default"); break;
	case EF_SCAN: put_s(b, ed_c.skip ? "Skip" : "On"); break;
	case EF_ID: if (!chm_own_id(&ed_c)) put_s(b, "Default"); else put_u(b, chm_own_id(&ed_c), 1, ' '); break;
	case EF_NAC: v = chm_nac_rx(&ed_c); if (v < 0) put_s(b, "Default"); else if (v >= 0xF7E) put_s(b, "Any (F7E)"); else put_hex3(b, v); break;
	case EF_TNAC: v = chm_nac_tx(&ed_c); if (v < 0) put_s(b, "Same"); else put_hex3(b, v); break;
	case EF_SEL: put_s(b, chm_selective(&ed_c) ? "My calls" : "Every call"); break;
	case EF_RAN: v = chm_ran_rx(&ed_c); if (v < 0) put_s(b, "Default"); else if (!v) put_s(b, "Any (0)"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_TRAN: v = chm_ran_tx(&ed_c); if (v < 0) put_s(b, "Same"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_DCC: v = chm_dpmr_cc(&ed_c); if (v < 0) put_s(b, "Default"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_DGTX: v = chm_dgid_tx(&ed_c); if (v < 0) put_s(b, "Default"); else put_u(b, (uint32_t)v, 2, '0'); break;
	case EF_DGRX: v = chm_dgid_rx(&ed_c); if (!v) put_s(b, "Open (all)"); else put_u(b, (uint32_t)v, 2, '0'); break;
	case EF_ROOM: if (!chm_room(&ed_c)) put_s(b, "None"); else put_named(b, TGN_YSF, chm_room(&ed_c)); break;
	case EF_YSFVW: v = chm_ysf_vw(&ed_c); put_s(b, v < 0 ? (radio_ysf_vw_default() ? "Default (VW)" : "Default (DN)") : v ? "VW" : "DN"); break;
	case EF_CAN: v = chm_can(&ed_c); if (v < 0) put_s(b, "Default"); else put_u(b, (uint32_t)v, 1, ' '); break;
	case EF_CANONLY: put_s(b, chm_can_only(&ed_c) ? "This CAN" : "Every CAN"); break;
	case EF_M17TO: v = chm_m17_to(&ed_c); put_s(b, v == M17TO_ALL ? "@ALL" : v == M17TO_ECHO ? "ECHO" : "Default"); break;
	case EF_M17REF: if (chm_m17_refl(&ed_c, nm, 0)) put_s(b, nm); else put_s(b, "None"); break;
	case EF_M17MOD: { char md; chm_m17_refl(&ed_c, nm, &md); b[0] = md ? md : '-'; b[1] = 0; break; }
	case EF_DSROUTE: v = chm_ds_route(&ed_c); if (!v) put_s(b, "Default"); else if (v == DS_DIRECT) put_s(b, "Direct"); else { char *p = put_s(b, "Repeater "); *p++ = (char)('A' + v - 1); *p = 0; } break;
	case EF_DSRPT: if (!chm_ds_rpt(&ed_c, nm)) put_s(b, "Default"); else put_s(b, nm); break;
	case EF_DSUR: v = chm_ds_ur(&ed_c); put_s(b, v == DSUR_CQ ? "CQCQCQ" : v == DSUR_ECHO ? "Echo" : "Default"); break;
	case EF_DSREF: { uint32_t r = chm_ds_refl(&ed_c); int k = r ? DSREFL_KIND(r) : ed_dsk; put_s(b, k == DSR_REF ? "REF" : k == DSR_XRF ? "XRF" : k == DSR_DCS ? "DCS" : "None"); break; }
	case EF_DSNUM: { uint32_t r = chm_ds_refl(&ed_c); if (!r) put_s(b, "-"); else put_u(b, (uint32_t)DSREFL_NUM(r), 3, '0'); break; }
	case EF_DSMOD: { uint32_t r = chm_ds_refl(&ed_c); b[0] = r ? (char)('A' + DSREFL_MOD(r) - 1) : '-'; b[1] = 0; break; }
	}
}
// the keys line follows the typing (1.7 test2: dPMR's '*' in Talk to was found by nobody: the line kept saying
// "*: cancel", which it does only before typing starts)
static const char *ched_keys(void)
{
	int f = active_list.selected < ed_nr ? ed_rows[active_list.selected] : EF_NAME;
	// (1.7 test2: where the lists themselves are made and changed was found by nobody: Contacts' RX lists page)
	if (!ed_typing && f == EF_RXG) return "OK P1 P2: pick a list   Back: save   *: cancel   Lists: Contacts > RX lists";
	if (!ed_typing) return "OK P1 P2: change   0-9: type   Back: save   *: cancel";
	if (f == EF_TG && ed_c.digital == CHM_DPMR) return "OK: done   Back: delete   *: any digit from here (765432*)";
	if (f == EF_RX || f == EF_TX) return "OK: done   Back: delete   *: the point";
	return "OK: done   Back: delete";
}
static void ched_draw(void) { list_draw(&active_list, ed_i < 0 ? "New channel" : "Edit channel", ched_keys()); }
static void ched_open(int z, int i, const chan_t *src)		// i < 0: a new channel (src: what to start from)
{
	ed_mz = zone_mine_index(z); ed_i = i; ed_typing = 0; ed_dsk = 0;
	ed_c = *src; ed_o = ed_c; ed_msg = 0;
	if (i < 0) { if (!ed_c.cc) ed_c.cc = 1; if (!ed_c.ts) ed_c.ts = 1; ed_c.group = 1; }
	open_app(A_CHEDIT);
	active_list.count = 0; ed_build();
	ched_draw();
}
// the typed text: letters for names and callsigns (multi-tap), hex for a NAC, digits otherwise
static int ed_letters(int f) { return f == EF_NAME || f == EF_M17REF || f == EF_DSRPT; }
static int ed_typable(int f)
{
	return ed_letters(f) || f == EF_RX || f == EF_TX || f == EF_TG || f == EF_CC || f == EF_ID || f == EF_NAC || f == EF_TNAC || f == EF_RAN || f == EF_TRAN ||
		f == EF_DCC || f == EF_DGTX || f == EF_DGRX || f == EF_ROOM || f == EF_CAN || f == EF_DSNUM;
}
static uint32_t ed_num(void) { uint32_t v = 0; for (int i = 0; ed_buf[i]; i++) if (ed_buf[i] >= '0' && ed_buf[i] <= '9') v = v * 10 + (uint32_t)(ed_buf[i] - '0'); return v; }
static int ed_hex(void) { int v = 0; for (int i = 0; ed_buf[i]; i++) { char ch = ed_buf[i]; v = v * 16 + (ch >= 'A' ? ch - 'A' + 10 : ch - '0'); } return v; }
static void ched_commit_typing(void)
{
	if (!ed_typing) return;
	ed_typing = 0;
	int f = active_list.selected < ed_nr ? ed_rows[active_list.selected] : EF_NAME;
	if (f == EF_NAME) { if (ed_buf[0]) { memset(ed_c.name, 0, sizeof ed_c.name); strncpy(ed_c.name, ed_buf, 14); } return; }
	if (f == EF_M17REF) { if (!chm_set_m17_refl(&ed_c, ed_buf, 0)) ed_say("Not a reflector name"); else if (!ed_buf[0]) ed_say("No reflector"); ed_build(); return; }
	if (f == EF_DSRPT) { if (!chm_set_ds_rpt(&ed_c, ed_buf)) ed_say("7 letters at most"); return; }
	if (!ed_buf[0]) { if (f == EF_TX) ed_c.tx = ed_c.rx; return; }
	if (f == EF_RX || f == EF_TX) {
		uint32_t hz = ed_parse_mhz(ed_buf);
		if (hz < 16000000 || hz > 1300000000) { ed_say("Not a frequency"); return; }
		if (f == EF_RX) { int same = ed_c.tx == ed_c.rx; ed_c.rx = hz; if (same) ed_c.tx = hz; } else ed_c.tx = hz;
		return;
	}
	if (f == EF_TG && ed_c.digital == CHM_DPMR) {	// 1.7: a dPMR ID as a dPMR radio has it: 7 digits, or '*' for the rest
		uint32_t id = dpmr_id_parse(ed_buf);
		if (id == 0xFFFFFFFFu) ed_say("Not a dPMR ID: * can follow\n1 digit or 3 to 6");
		else { ed_c.tg = id; if (id >= 10000000u) ed_c.group = 1; }	// (a '*': a talk group)
		return;
	}
	if (f == EF_ID && ed_c.digital == CHM_DPMR && ed_num() > 9999999u) { ed_say("dPMR IDs have 7 digits"); return; }
	uint32_t v = ed_num();
	switch (f) {
	case EF_TG: {
		uint32_t mx = ed_c.digital == CHM_DMR ? 16777215 : ed_c.digital == CHM_P25 && !ed_c.group ? 16777215 : 65535;
		ed_c.tg = v > mx ? mx : v; break; }
	case EF_CC: ed_c.cc = (uint8_t)(v > 15 ? 15 : v); break;
	case EF_ID: chm_set_own_id(&ed_c, v); if (v && !chm_own_id(&ed_c)) ed_say("NXDN unit IDs: 1 to 65519"); break;
	case EF_NAC: chm_set_nac_rx(&ed_c, ed_hex() & 0xFFF); break;
	case EF_TNAC: chm_set_nac_tx(&ed_c, ed_hex() & 0xFFF); break;
	case EF_RAN: chm_set_ran_rx(&ed_c, v > 63 ? 63 : (int)v); break;
	case EF_TRAN: chm_set_ran_tx(&ed_c, v > 63 ? 63 : (int)v); break;
	case EF_DCC: chm_set_dpmr_cc(&ed_c, v > 63 ? 63 : (int)v); break;
	case EF_DGTX: chm_set_dgid_tx(&ed_c, v > 99 ? 99 : (int)v); break;
	case EF_DGRX: chm_set_dgid_rx(&ed_c, v > 99 ? 99 : (int)v); break;
	case EF_ROOM: chm_set_room(&ed_c, v > 99999 ? 99999 : v); break;
	case EF_CAN: chm_set_can(&ed_c, v > 15 ? 15 : (int)v); break;
	case EF_DSNUM: {
		uint32_t r = chm_ds_refl(&ed_c); int k = r ? DSREFL_KIND(r) : ed_dsk ? ed_dsk : DSR_REF, md = r ? DSREFL_MOD(r) : 3;
		if (v < 1 || v > 999) { ed_say("001 to 999"); break; }
		chm_set_ds_refl(&ed_c, DSREFL(k, v, md)); ed_dsk = 0; break; }
	}
}
static void ed_mode_set(int nm)		// a new mode: the old mode's own settings go (they mean something else in the new one)
{
	int was = ed_c.digital;
	ed_c.digital = (uint8_t)(nm >= 100 ? 0 : nm); ed_c.am = (uint8_t)(nm == 100 ? 1 : nm == 101 ? 2 : 0);
	if (ed_c.digital == ed_o.digital && ed_c.am == ed_o.am) {	// back on the mode it had: its settings as they were
		ed_c.tg = ed_o.tg; ed_c.group = ed_o.group; ed_c.rxg = ed_o.rxg; ed_c.rx_tone = ed_o.rx_tone; ed_c.tx_tone = ed_o.tx_tone;
		memcpy(ed_c.xt, ed_o.xt, sizeof ed_c.xt); memcpy(ed_c.xb, ed_o.xb, sizeof ed_c.xb); ed_c.x28 = ed_o.x28; ed_dsk = 0;
	} else if (ed_c.digital != was) {
		chm_reset(&ed_c); ed_dsk = 0;
		if (!(chm_has_tg(was) && chm_has_tg(ed_c.digital))) ed_c.tg = 0;	// (YSF's DG-ID, a DMR talk group: not the same thing)
		if (!chm_has_rxg(ed_c.digital)) ed_c.rxg = 0;
		if (ed_c.digital) ed_c.rx_tone = ed_c.tx_tone = 0;
		if (!ed_c.tg) ed_c.group = 1;
	}
	ed_build();
}
// a value that steps: -1 "the radio's" first, then lo..hi, round
static int step_r(int v, int dir, int lo, int hi) { v += dir; if (v > hi) return -1; if (v < -1) return hi; if (v >= 0 && v < lo) return dir > 0 ? lo : -1; return v; }
static void ed_change(int f, int dir)	// OK (dir 1) and P1 / P2 on a row that steps through its values
{
	int v; char nm[8], md;
	switch (f) {
	case EF_MODE: { int i = 0, cur = ed_mode_of(&ed_c); for (int m = 0; m < ED_NMODES; m++) if (ed_modes[m] == cur) i = m;
		ed_mode_set(ed_modes[(i + dir + ED_NMODES) % ED_NMODES]); return; }
	case EF_RXG: ed_c.rxg = (uint8_t)((ed_c.rxg + dir + CH_RXG + 1) % (CH_RXG + 1)); break;	// 1.1.3
	case EF_SQ: ed_c.sq = (uint8_t)((ed_c.sq + dir + 11) % 11); break;
	case EF_POW: ed_c.power = (uint8_t)((ed_c.power + dir + 4) % 4); break;
	case EF_SCAN: ed_c.skip = !ed_c.skip; break;
	case EF_WIDE: ed_c.wide = !ed_c.wide; break;
	case EF_RXT: ed_c.rx_tone = tone_step(ed_c.rx_tone, dir); break;
	case EF_TXT: ed_c.tx_tone = tone_step(ed_c.tx_tone, dir); break;
	case EF_CC: ed_c.cc = (uint8_t)((ed_c.cc + dir + 16) % 16); break;
	case EF_TS: ed_c.ts = ed_c.ts == 2 ? 1 : 2; break;
	case EF_GRP: ed_c.group = !ed_c.group; break;
	case EF_TG: {			// the mode's saved talk groups (Contacts), in number order
		uint32_t n = chans_tg_step(ed_kind(), ed_c.tg, dir);
		if (n) { ed_c.tg = n; ed_c.group = 1; }
		else if (ed_c.digital == CHM_DPMR) ed_c.tg = ed_c.tg == 0xFFFFFF ? 0 : 0xFFFFFF;	// (dPMR: the all call)
		else ed_say("Type it, or save talk groups\nin Contacts");
		break; }
	case EF_ID: chm_set_own_id(&ed_c, 0); ed_say("Type an ID, or 0 for the radio's"); break;
	case EF_NAC: v = chm_nac_rx(&ed_c); chm_set_nac_rx(&ed_c, v < 0 ? (dir > 0 ? 0xF7E : 0x293) : v == 0xF7E || v == 0xF7F ? (dir > 0 ? 0x293 : -1) : v == 0x293 ? (dir > 0 ? -1 : 0xF7E) : -1); break;
	case EF_TNAC: v = chm_nac_tx(&ed_c); chm_set_nac_tx(&ed_c, v < 0 ? 0x293 : -1); break;
	case EF_SEL: chm_set_selective(&ed_c, !chm_selective(&ed_c)); break;
	case EF_RAN: chm_set_ran_rx(&ed_c, step_r(chm_ran_rx(&ed_c), dir, 0, 63)); break;
	case EF_TRAN: chm_set_ran_tx(&ed_c, step_r(chm_ran_tx(&ed_c), dir, 0, 63)); break;
	case EF_DCC: chm_set_dpmr_cc(&ed_c, step_r(chm_dpmr_cc(&ed_c), dir, 0, 63)); break;
	case EF_DGTX: chm_set_dgid_tx(&ed_c, step_r(chm_dgid_tx(&ed_c), dir, 0, 99)); break;
	case EF_DGRX: v = chm_dgid_rx(&ed_c) + dir; chm_set_dgid_rx(&ed_c, v < 0 ? 99 : v > 99 ? 0 : v); break;
	case EF_ROOM: { uint32_t n = chans_tg_step(TGN_YSF, chm_room(&ed_c), dir); if (n) chm_set_room(&ed_c, n); else ed_say("Type a room number"); break; }
	case EF_YSFVW: v = chm_ysf_vw(&ed_c) + 1 + dir; chm_set_ysf_vw(&ed_c, (v + 3) % 3 - 1); break;	// Default, DN, VW
	case EF_CAN: chm_set_can(&ed_c, step_r(chm_can(&ed_c), dir, 0, 15)); break;
	case EF_CANONLY: chm_set_can_only(&ed_c, !chm_can_only(&ed_c)); if (chm_can_only(&ed_c) && chm_can(&ed_c) < 0) ed_say("Set the channel's CAN first"); break;
	case EF_M17TO: chm_set_m17_to(&ed_c, (chm_m17_to(&ed_c) + dir + 3) % 3); break;
	case EF_M17REF: {		// the M17 Project's reflectors, in order (m17_refl.h); OK types one
		int i = -1; chm_m17_refl(&ed_c, nm, &md);
		for (int k = 0; k < M17REF_N && nm[0] && i < 0; k++) { char s[9]; memcpy(s, m17_refl[k], 8); s[8] = 0; if (!strcmp(s, nm)) i = k; }
		i = (i + dir + M17REF_N + 1) % (M17REF_N + 1);	// (the step past the last: none; from none, the first or the last)
		if (i == M17REF_N) chm_set_m17_refl(&ed_c, 0, 0); else { char s[9]; memcpy(s, m17_refl[i], 8); s[8] = 0; chm_set_m17_refl(&ed_c, s, md ? md : 'A'); }
		ed_build(); return; }
	case EF_M17MOD: chm_m17_refl(&ed_c, nm, &md); md = (char)(md ? md + dir : 'A'); if (md > 'Z') md = 'A'; if (md < 'A') md = 'Z'; chm_set_m17_refl(&ed_c, nm, md); break;
	case EF_DSROUTE: {		// Default, Direct, then a repeater's module A..Z
		static const uint8_t order[] = { 0, DS_DIRECT, 2, 3, 1, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26 };	// (B, C, A first: 70 cm, 2 m, 23 cm)
		int r = chm_ds_route(&ed_c), i = 0; for (int k = 0; k < (int)sizeof order; k++) if (order[k] == r) i = k;
		chm_set_ds_route(&ed_c, order[(i + dir + (int)sizeof order) % (int)sizeof order]); ed_build(); return; }
	case EF_DSRPT: chm_set_ds_rpt(&ed_c, 0); ed_say("The gateway's callsign\n(OK types one)"); break;
	case EF_DSUR: chm_set_ds_ur(&ed_c, (chm_ds_ur(&ed_c) + dir + 3) % 3); break;
	case EF_DSREF: {		// None, REF, XRF, DCS: a reflector of that kind (the number and module stay)
		uint32_t r = chm_ds_refl(&ed_c); int k = r ? DSREFL_KIND(r) : ed_dsk; k = (k + dir + 4) % 4;
		if (!k) { chm_set_ds_refl(&ed_c, 0); ed_dsk = 0; }
		else if (r) chm_set_ds_refl(&ed_c, DSREFL(k, DSREFL_NUM(r), DSREFL_MOD(r)));
		else { int first = k == DSR_REF ? 0 : k == DSR_XRF ? DREF_N_REF : DREF_N_REF + DREF_N_XRF; const char *s = dstar_refl[first]; int n = (s[0] - '0') * 100 + (s[1] - '0') * 10 + (s[2] - '0');
			chm_set_ds_refl(&ed_c, DSREFL(k, n ? n : 1, 3)); }
		ed_build(); return; }
	case EF_DSNUM: {		// the gateways' list of that kind (dstar_refl.h), in order
		uint32_t r = chm_ds_refl(&ed_c); if (!r) return;
		int k = DSREFL_KIND(r), first = k == DSR_REF ? 0 : k == DSR_XRF ? DREF_N_REF : DREF_N_REF + DREF_N_XRF, n = k == DSR_REF ? DREF_N_REF : k == DSR_XRF ? DREF_N_XRF : DREF_N_DCS;
		int i = 0, cur = DSREFL_NUM(r);
		for (int j = 0; j < n; j++) { const char *s = dstar_refl[first + j]; if ((s[0] - '0') * 100 + (s[1] - '0') * 10 + (s[2] - '0') == cur) i = j; }
		for (int t = 0; t < n; t++) {
			i = (i + dir + n) % n; const char *s = dstar_refl[first + i]; int num = (s[0] - '0') * 100 + (s[1] - '0') * 10 + (s[2] - '0');
			if (num >= 1) { chm_set_ds_refl(&ed_c, DSREFL(k, num, DSREFL_MOD(r))); break; }
		}
		break; }
	case EF_DSMOD: { uint32_t r = chm_ds_refl(&ed_c); if (!r) return; int md = (DSREFL_MOD(r) - 1 + dir + 26) % 26 + 1; chm_set_ds_refl(&ed_c, DSREFL(DSREFL_KIND(r), DSREFL_NUM(r), md)); break; }
	default: break;
	}
}
static void ched_leave(int save)
{
	ched_commit_typing();
	int ok = 1, z = ed_mz + 3;
	if (save) {
		if (!ed_c.rx) { ed_msg = "No receive frequency: not saved"; save = 0; }
		else ok = ed_i < 0 ? chans_add(ed_mz, active_list.count >= 0 ? ed_back_app : -1, &ed_c) : chans_set(ed_mz, ed_i, &ed_c);
	}
	channels_open(z);
	if (save && ed_i >= 0) { active_list.selected = ed_i; active_list.top = active_list.selected >= list_visible(&active_list) ? active_list.selected - list_visible(&active_list) + 1 : 0; }
	if (save && ed_i < 0 && ok) { int n = zone_len(z), at = ed_back_app < 0 || ed_back_app > n - 1 ? n - 1 : ed_back_app; active_list.selected = at; active_list.top = active_list.selected >= list_visible(&active_list) ? active_list.selected - list_visible(&active_list) + 1 : 0; }
	app_id = A_CHANNELS; channels_draw();
	if (save) toast(!ok ? "Not saved: flash full or busy" : ed_msg ? ed_msg : "Saved");
	else if (ed_msg) toast(ed_msg);
	ed_msg = 0;
}
static void ed_show(int all)	// the screen after a change: the rows (or only this one), then any message
{
	if (all) ched_draw(); else { list_row(&active_list, active_list.selected); list_hint(&active_list, ched_keys()); }	// (the keys: typing may have ended)
	if (ed_msg) { toast(ed_msg); ed_msg = 0; }
}
static void ched_key(int k)
{
	int f = active_list.selected < ed_nr ? ed_rows[active_list.selected] : EF_NAME;
	if (k == K_BACK) { if (ed_typing) { int n = (int)strlen(ed_buf); if (n) ed_buf[n - 1] = 0; else { ed_typing = 0; list_hint(&active_list, ched_keys()); } list_row(&active_list, active_list.selected); return; } ched_leave(1); return; }
	if (k == K_STAR && !ed_typing) { ched_leave(0); toast("Not changed"); return; }
	if (k == K_UP || k == K_DOWN) {
		if (ed_typing) {
			int n = ed_nr; uint8_t was[20]; memcpy(was, ed_rows, sizeof was);
			ched_commit_typing(); ed_build();
			if (n != ed_nr || memcmp(was, ed_rows, sizeof was)) ched_draw(); else { list_row(&active_list, active_list.selected); list_hint(&active_list, ched_keys()); }
		}
		{ const char *h0 = ched_keys(); list_key(&active_list, k); if (ched_keys() != h0) list_hint(&active_list, ched_keys()); }	// (the RX list row's own line)
		if (ed_msg) { toast(ed_msg); ed_msg = 0; }
		return;
	}
	if (ed_typing && k == K_OK) { ched_commit_typing(); ed_build(); ed_show(1); return; }
	if (k >= K_0 && k <= K_9 && ed_typable(f)) {
		if (!ed_typing) { ed_typing = 1; ed_buf[0] = 0; mt_tap = -1; list_hint(&active_list, ched_keys()); }
		int n = (int)strlen(ed_buf), d = k - K_0;
		if (ed_letters(f)) multitap(ed_buf, f == EF_NAME ? 13 : 7, k);
		else if (f == EF_NAC || f == EF_TNAC) {	// hex: 2 also A B C, 3 also D E F (pressed again in a second)
			static const char *const hx[10] = { "0", "1", "2ABC", "3DEF", "4", "5", "6", "7", "8", "9" };
			if (d == mt_tap && mt_ms < 1000 && n && hx[d][1]) { const char *s = hx[d]; int j = 0; while (s[j] && s[j] != ed_buf[n - 1]) j++; ed_buf[n - 1] = s[s[j] && s[j + 1] ? j + 1 : 0]; }
			else if (n < 3) { ed_buf[n] = (char)('0' + d); ed_buf[n + 1] = 0; }
			mt_tap = d; mt_ms = 0;
		}
		else if (n < 11) { ed_buf[n] = (char)('0' + d); ed_buf[n + 1] = 0; }
		list_row(&active_list, active_list.selected); return;
	}
	if (k == K_STAR && ed_typing && (f == EF_RX || f == EF_TX)) { int n = (int)strlen(ed_buf); if (n < 11) { ed_buf[n] = '.'; ed_buf[n + 1] = 0; } list_row(&active_list, active_list.selected); return; }
	if (k == K_STAR && ed_typing && f == EF_TG && ed_c.digital == CHM_DPMR) {	// 1.7: dPMR's '*', any digit from here on
		int n = (int)strlen(ed_buf); if (n < 7 && (!n || ed_buf[n - 1] != '*')) { ed_buf[n] = '*'; ed_buf[n + 1] = 0; } list_row(&active_list, active_list.selected); return;
	}
	if (k == K_HASH && f == EF_TX) { ed_c.tx = ed_c.tx ? 0 : ed_c.rx; list_row(&active_list, active_list.selected); return; }	// #: receive only / back
	if (k == K_OK || k == K_P1 || k == K_P2) {
		int dir = k == K_P1 ? -1 : 1;
		if (ed_typing) ched_commit_typing();	// (P1 / P2 while typing: what was typed first)
		if (k == K_OK && (f == EF_NAME || f == EF_RX || f == EF_TX || f == EF_TG || f == EF_ID || f == EF_ROOM || f == EF_M17REF || f == EF_DSRPT || f == EF_DSNUM)) {
			ed_typing = 1; ed_buf[0] = 0; mt_tap = -1; list_row(&active_list, active_list.selected); list_hint(&active_list, ched_keys()); return;	// OK types these (P1 / P2 step)
		}
		int n = ed_nr; uint8_t was[20]; memcpy(was, ed_rows, sizeof was);
		if (f != EF_NAME && f != EF_RX && f != EF_TX) ed_change(f, dir);
		ed_build();
		ed_show(n != ed_nr || memcmp(was, ed_rows, sizeof was));
	}
}
