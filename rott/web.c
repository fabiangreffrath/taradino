/*
Copyright (C) 1994-1995 Apogee Software, Ltd.

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.

You should have received a copy of the GNU General Public License
along with this program; if not, write to the Free Software
Foundation, Inc., 59 Temple Place - Suite 330, Boston, MA  02111-1307, USA.

*/

#ifdef __EMSCRIPTEN__

#include <math.h>
#include <string.h>

#include <emscripten.h>
#include <SDL3/SDL.h>

#include "rt_def.h"
#include "rt_cfg.h"
#include "rt_in.h"
#include "rt_main.h"
#include "rt_map.h"
#include "rt_menu.h"
#include "rt_playr.h"
#include "rt_net.h"
#include "fx_man.h"
#include "bench.h"
#include "i_timer.h"
#include "web.h"

extern boolean sdl_fullscreen;
extern int inverse_mouse;
extern int handlewhich;
extern int mapscale;
extern int MenuNum;
extern boolean MenuBufStarted;
extern int music_gaps;

//******************************************************************************
//
// Waiting
//
// The game is suspended in these functions (JSPI), everywhere else the browser
// has to wait for the game. They must not be called by functions that the page
// calls, because only main() can be suspended.
//
//******************************************************************************

// clang-format off
EM_ASYNC_JS(void, js_wait_for_frame, (void), {
	await new Promise(requestAnimationFrame);
});

EM_ASYNC_JS(void, js_sleep, (int ms), {
	await new Promise((resolve) => setTimeout(resolve, ms));
});
// clang-format on

// Hidden pages do not get any frames. The game shall not notice that.
#define MAX_WAIT 1000 // ms
// Something is wrong if the game does not wait for so long, or it is loading.
#define MAX_BUSY 30 // ms

static double lastwait;

static void update_layout(void);

static void begin_wait(void)
{
	FX_UpdateMusic();
	update_layout();
}

static void end_wait(const double start, const int expected)
{
	const double now = emscripten_get_now();

	if (now - start > expected + MAX_WAIT)
		I_SkipTime((int)(now - start) - expected);

	lastwait = now;
}

void WEB_WaitForFrame(void)
{
	const double start = emscripten_get_now();

	if (benchmark)
		return;

	begin_wait();
	js_wait_for_frame();
	end_wait(start, 0);
}

void WEB_WaitIfDue(void)
{
	if (emscripten_get_now() - lastwait > MAX_BUSY)
		WEB_WaitForFrame();
}

void WEB_Sleep(int ms)
{
	const double start = emscripten_get_now();

	begin_wait();
	js_sleep(ms);
	end_wait(start, ms);
}

//******************************************************************************
//
// Touch buttons
//
//******************************************************************************

// What the page shows: keep in sync with web/touch.js
typedef enum
{
	LAYOUT_ANY_KEY,
	LAYOUT_GAME,
	LAYOUT_MENU,
	LAYOUT_MAP,
	LAYOUT_UNKNOWN
} layout_t;

// Keep in sync with web/touch.js
enum
{
	BUTTON_UP,
	BUTTON_DOWN,
	BUTTON_LEFT,
	BUTTON_RIGHT,
	BUTTON_RUN,	 // the edge of the pad
	BUTTON_FIRE, // OK in menus, zoom in on the map
	BUTTON_USE,
	BUTTON_WEAPON, // zoom out on the map
	BUTTON_MAP,
	BUTTON_MENU, // Back in menus and on the map
	NUM_TOUCHBUTTONS
};

// The game looks at its input 35 times per second, menus do it less often.
// A shorter tap shall not get lost.
#define MIN_PRESS 80 // ms

static struct
{
	// What the button does, or -1 and SDL_SCANCODE_UNKNOWN. That can change
	// while it is held.
	int action;
	SDL_Scancode key;
	Uint64 since;
	boolean held;
} touchbuttons[NUM_TOUCHBUTTONS];

static unsigned wanted_buttons, new_buttons;
static boolean is_touch, map_shown;
static layout_t layout = LAYOUT_UNKNOWN;

static float look_x, look_y;

static boolean escape_wanted, escape_held;
static Uint64 escape_since;

static char typed_text[64];
static enum
{
	TEXT_TYPING,
	TEXT_DONE,
	TEXT_CANCELLED
} text_state;

static void update_layout(void)
{
	layout_t new_layout = LAYOUT_ANY_KEY;

	if (map_shown)
		new_layout = LAYOUT_MAP;
	else if (MenuBufStarted)
		new_layout = LAYOUT_MENU;
	else if (ingame && playstate == ex_stillplaying && !demoplayback)
		new_layout = LAYOUT_GAME;

	if (new_layout != layout)
	{
		layout = new_layout;
		EM_ASM({ Module["page"]["setLayout"]($0); }, layout);
	}
}

static void send_key(const SDL_Scancode key, const boolean down)
{
	SDL_Event event;

	SDL_zero(event);
	event.type = down ? SDL_EVENT_KEY_DOWN : SDL_EVENT_KEY_UP;
	event.key.down = down;
	event.key.scancode = key;
	event.key.key = SDL_GetKeyFromScancode(key, SDL_KMOD_NONE, false);
	SDL_PushEvent(&event);
}

// The next weapon that the player has, they have four keys.
static int next_weapon(void)
{
	const playertype *const pstate = locplayerstate;
	int i;

	for (i = bt_pistol; i < bt_missileweapon; i++)
	{
		if (pstate->weapon == i - bt_pistol + wp_pistol)
			break;
	}

	for (int n = 0; n < 4; n++)
	{
		i = i == bt_missileweapon ? bt_pistol : i + 1;

		if (i == bt_missileweapon ? pstate->missileweapon != -1
			: i == bt_pistol
				? true
				: pstate->HASBULLETWEAPON[i - bt_pistol + wp_pistol])
			return i;
	}

	return bt_pistol;
}

static void press(const int button)
{
	static const int game_actions[NUM_TOUCHBUTTONS] = {
		di_north,  di_south, di_west, di_east, bt_run,
		bt_attack, bt_use,	 -1,	  bt_map,  -1
	};
	static const SDL_Scancode menu_keys[NUM_TOUCHBUTTONS] = {
		[BUTTON_UP] = SDL_SCANCODE_UP,
		[BUTTON_DOWN] = SDL_SCANCODE_DOWN,
		[BUTTON_LEFT] = SDL_SCANCODE_LEFT,
		[BUTTON_RIGHT] = SDL_SCANCODE_RIGHT,
		[BUTTON_FIRE] = SDL_SCANCODE_RETURN,
		[BUTTON_MENU] = SDL_SCANCODE_ESCAPE
	};
	int action = -1;
	SDL_Scancode key = menu_keys[button];

	if (layout == LAYOUT_GAME)
	{
		action = button == BUTTON_WEAPON ? next_weapon() : game_actions[button];
		if (button != BUTTON_MENU)
			key = SDL_SCANCODE_UNKNOWN;
	}
	else if (layout == LAYOUT_MAP)
	{
		if (button == BUTTON_FIRE)
			key = SDL_SCANCODE_PAGEDOWN;
		else if (button == BUTTON_WEAPON)
			key = SDL_SCANCODE_PAGEUP;
	}

	touchbuttons[button].held = true;
	touchbuttons[button].since = SDL_GetTicks();
	touchbuttons[button].action = action;
	touchbuttons[button].key = key;

	if (key != SDL_SCANCODE_UNKNOWN)
		send_key(key, true);
}

static void release(const int button)
{
	touchbuttons[button].held = false;

	if (touchbuttons[button].key != SDL_SCANCODE_UNKNOWN)
		send_key(touchbuttons[button].key, false);
}

void WEB_UpdateTouch(void)
{
	const Uint64 now = SDL_GetTicks();

	for (int i = 0; i < NUM_TOUCHBUTTONS; i++)
	{
		const boolean wanted = (wanted_buttons >> i) & 1;

		if (touchbuttons[i].held)
		{
			if (!wanted && now - touchbuttons[i].since >= MIN_PRESS)
				release(i);
		}
		else if (wanted || ((new_buttons >> i) & 1))
		{
			press(i);
		}
	}
	new_buttons = 0;

	if (escape_wanted && !escape_held)
	{
		send_key(SDL_SCANCODE_ESCAPE, true);
		escape_held = true;
		escape_since = now;
	}
	else if (escape_held && now - escape_since >= MIN_PRESS)
	{
		send_key(SDL_SCANCODE_ESCAPE, false);
		escape_held = escape_wanted = false;
	}
}

void WEB_PollButtons(void)
{
	for (int i = 0; i < NUM_TOUCHBUTTONS; i++)
	{
		if (touchbuttons[i].held && touchbuttons[i].action >= 0)
			buttonpoll[touchbuttons[i].action] = true;
	}
}

void WEB_AddMouseDelta(float *x, float *y)
{
	*x += look_x;
	*y += look_y;
	look_x = look_y = 0;
}

boolean WEB_IsTouch(void)
{
	return is_touch;
}

void WEB_ShowMap(boolean shown)
{
	map_shown = shown;
}

boolean WEB_AskText(char *text, int maxchars)
{
	text_state = TEXT_TYPING;
	EM_ASM(
		{ Module["page"]["askText"](UTF8ToString($0), $1); }, text, maxchars);

	while (text_state == TEXT_TYPING)
		WEB_WaitForFrame();

	IN_ClearKeysDown();

	if (text_state == TEXT_CANCELLED)
		return false;

	SDL_strlcpy(text, typed_text, maxchars + 1);

	return true;
}

//******************************************************************************
//
// Files
//
//******************************************************************************

// clang-format off
// Closure renames the functions of the file system, so the page gets these.
EM_JS(void, js_files, (const char *name, const char *dir), {
	const files = {};
	files["readdir"] = (path) => FS.readdir(path);
	files["readFile"] = (path) => FS.readFile(path);
	files["writeFile"] = (path, data) => FS.writeFile(path, data);
	Module["page"][UTF8ToString(name)](files, UTF8ToString(dir));
})
// clang-format on

void WEB_StoreFiles(const char *dir)
{
	js_files("storeFiles", dir);
}

void WEB_RestoreFiles(const char *dir)
{
	js_files("restoreFiles", dir);
}

//******************************************************************************
//
// The page
//
//******************************************************************************

void WEB_ToggleFullScreen(void)
{
	EM_ASM({ Module["page"]["toggleFullScreen"](); });
}

void WEB_End(const char *error)
{
	EM_ASM({ Module["page"]["ended"]($0 ? UTF8ToString($0) : ""); }, error);
	emscripten_force_exit(error != NULL);
}

// The functions below are called by the page. They must not wait.

// Bits of the buttons that are held
EMSCRIPTEN_KEEPALIVE void Web_Touch(unsigned held)
{
	new_buttons |= held & ~wanted_buttons;
	wanted_buttons = held;
}

EMSCRIPTEN_KEEPALIVE void Web_SetTouch(int touch)
{
	is_touch = touch;
}

// Mouse movement, or a finger that is dragged over the picture
EMSCRIPTEN_KEEPALIVE void Web_Look(float x, float y)
{
	if (layout != LAYOUT_GAME && is_touch)
		return;

	look_x += x;
	// Nobody moves a finger exactly to the side.
	if (!is_touch)
		look_y += y;
	else if (fabsf(y) > fabsf(x))
		look_y += y * inverse_mouse; // never inverted
}

// The page is hidden, or the browser has released the mouse.
EMSCRIPTEN_KEEPALIVE void Web_OpenMenu(void)
{
	if (layout == LAYOUT_GAME)
		escape_wanted = true;
}

EMSCRIPTEN_KEEPALIVE void Web_SetFullScreen(int full)
{
	sdl_fullscreen = full;
}

EMSCRIPTEN_KEEPALIVE void Web_SetText(const char *text, int ok)
{
	int n = 0;

	// The fonts have nothing else.
	for (; *text && n < (int)sizeof(typed_text) - 1; text++)
	{
		if (*text >= ' ' && *text <= '~')
			typed_text[n++] = *text;
	}
	typed_text[n] = '\0';
	text_state = ok ? TEXT_DONE : TEXT_CANCELLED;
}

// For web/test.mjs: things that are hard to reach by playing
EMSCRIPTEN_KEEPALIVE void Web_Test(int what)
{
	switch (what)
	{
		case 0: // die
			locplayerstate->health = 0;
			player->flags &= ~(FL_GODMODE | FL_DOGMODE);
			DamageThing(player, 1000);
			Collision(player, player, 0, 0);
			break;
		case 1: // finish the level
			playstate = ex_completed;
			break;
		case 2: // all weapons
			locplayerstate->HASBULLETWEAPON[wp_twopistol] = 1;
			locplayerstate->HASBULLETWEAPON[wp_mp40] = 1;
			break;
		case 3: // guards can't hurt the player
			godmode = 1;
			break;
	}
}

EMSCRIPTEN_KEEPALIVE int Web_Get(int what)
{
	if (what == 0)
		return layout;
	if (what == 1)
		return handlewhich;
	if (what == 2)
		return GetTicCount();
	if (what == 15)
		return MenuNum;
	if (what == 16)
		return music_gaps;
	if (!player || !ingame)
		return -1;

	switch (what)
	{
		case 3:
			return player->x;
		case 4:
			return player->y;
		case 5:
			return player->angle;
		case 6:
			return locplayerstate->horizon;
		case 7:
			return locplayerstate->weapon;
		case 8:
			return locplayerstate->health;
		case 9:
			return gamestate.mapon;
		case 10:
			return locplayerstate->lives;
		case 11:
			return gamestate.score;
		case 12:
			return mapscale;
		case 13:
			return locplayerstate->missileweapon;
		case 14:
			return locplayerstate->ammo;
	}

	return -1;
}

#endif
