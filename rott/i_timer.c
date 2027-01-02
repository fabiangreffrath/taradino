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

#include <SDL3/SDL.h>

#include "i_timer.h"
#include "rt_def.h"
#include "rt_in.h"
#include "bench.h"
#include "web.h"

static Uint64 ticoffset; /* offset for SDL_GetTicks() */
static int ticbase;		 /* game-supplied base */

int GetTicCount(void)
{
	if (benchmark)
		return BENCH_GetTime();

	return ((SDL_GetTicks() - ticoffset) * VBLCOUNTER) / 1000 + ticbase;
}

void I_Sleep(int ms)
{
	if (benchmark)
	{
		BENCH_Sleep();
		return;
	}

#ifdef __EMSCRIPTEN__
	WEB_Sleep(ms);
#else
	SDL_Delay(ms);
#endif
}

// Leave out a time in which the game could not run.
void I_SkipTime(int ms)
{
	ticoffset += ms;
}

/*
================
=
= ISR_SetTime
=
================
*/
void ISR_SetTime(int settime)
{
	if (benchmark)
	{
		BENCH_SetTime(settime);
		return;
	}

	ticoffset = SDL_GetTicks();
	ticbase = settime;
}

/*
================
=
= I_Delay
=
================
*/

void I_Delay(int delay)
{
	int time;

	if (benchmark)
		return;

	delay = (VBLCOUNTER * delay) / 10;
	IN_ClearKeysDown();
	time = GetTicCount();
	while (!IN_LastKey() && !IN_GetMouseButtons() &&
		   GetTicCount() < time + delay)
	{
		IN_UpdateKeyboard();
	}
}
