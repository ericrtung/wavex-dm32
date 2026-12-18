// SPDX-License-Identifier: GPL-3.0-or-later
#include "app_views.h"
#include "aprs_app.h"
#include "clock.h"
#include "diagnostics.h"
#include "fm.h"
#include "games.h"
#include "monitors.h"
#include "navigation.h"
#include "receiver_tools.h"
#include "ssdv_app.h"
#include "sweep_tools.h"
#include "weather_view.h"

static void fm_draw(void) { fm_draw_part(1); }
static void radio_check_draw(void) { radiochk_draw(1); }
static void dmr_check_draw(void) { dmrchk_draw(1); }
static void p25_monitor_draw(void) { p25_draw(1); }
static void signals_full_draw(void) { signals_draw(1); }

typedef struct {
	void (*draw)(void);
	void (*key)(int);
} ui_app_view_t;

static const ui_app_view_t views[A_NONE] = {
	[A_APRS] = { aprs_draw, aprs_key },
	[A_CLOCK] = { clock_draw, clock_key },
	[A_DMRCHK] = { dmr_check_draw, dmrchk_key },
	[A_FCOUNT] = { fcount_draw, fcount_key },
	[A_FM] = { fm_draw, fm_key },
	[A_GAME] = { games_draw, games_key },
	[A_GPS] = { gps_draw, gps_key },
	[A_HUNT] = { hunt_draw, hunt_key },
	[A_P25] = { p25_monitor_draw, p25_key },
	[A_RADIOCHK] = { radio_check_draw, radiochk_key },
	[A_SCOPE] = { scope_app_draw, scope_app_key },
	[A_SIGNALS] = { signals_full_draw, signals_key },
	[A_SSDV] = { ssdv_open, ssdv_key },
	[A_WEATHER] = { weather_draw, weather_key },
	[A_WXALERT] = { weather_alert_draw, 0 },
};

int ui_app_draw(ui_app_t app, ui_list_t *list)
{
	if (app == A_SAT) { sats_draw(list); return 1; }
	if (app == A_VOR) { vor_draw(list); return 1; }
	if ((unsigned)app >= A_NONE || !views[app].draw) return 0;
	views[app].draw();
	return 1;
}

int ui_app_key(ui_app_t app, ui_list_t *list, int key)
{
	if (app == A_SAT) { sats_key(list, key); return 1; }
	if (app == A_VOR) { vor_key(list, key); return 1; }
	if ((unsigned)app >= A_NONE || !views[app].key) return 0;
	views[app].key(key);
	return 1;
}
