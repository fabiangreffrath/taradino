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

/*
============================================================================

													 TIMER INTERRUPT

============================================================================
*/
#include <stdlib.h>
#include <stdio.h>

#include "rt_def.h"
#include "isr.h"
#include "rt_in.h"
#include "rt_util.h"
#include "profile.h"
#include "develop.h"
#include "rt_main.h"

// Global Variables

int Keyboard[MAXKEYBOARDSCAN];
int Keystate[MAXKEYBOARDSCAN];

boolean PausePressed = false;
boolean PanicPressed = false;

#include <SDL3/SDL.h>

static Uint64 ticoffset; /* offset for SDL_GetTicks() */
static int ticbase;		 /* game-supplied base */

int GetTicCount(void)
{
	return ((SDL_GetTicks() - ticoffset) * VBLCOUNTER) / 1000 + ticbase;
}

void I_Sleep(int ms)
{
	SDL_Delay(ms);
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

	delay = (VBLCOUNTER * delay) / 10;
	IN_ClearKeysDown();
	time = GetTicCount();
	while (!LastScan && !IN_GetMouseButtons() && GetTicCount() < time + delay)
	{
		IN_UpdateKeyboard();
	}
}
