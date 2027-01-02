/*
Copyright (C) 2027 midzer

This program is free software; you can redistribute it and/or
modify it under the terms of the GNU General Public License
as published by the Free Software Foundation; either version 2
of the License, or (at your option) any later version.

This program is distributed in the hope that it will be useful,
but WITHOUT ANY WARRANTY; without even the implied warranty of
MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.

See the GNU General Public License for more details.
*/
#ifndef _bench_public
#define _bench_public

#include "develop.h"
#include "rt_def.h"

// The parameter "bench LEVEL [TICS]" plays a level always in the same way, with
// its own clock and artificial input. It prints how long that took, and
// checksums of all pictures and of the state of the game.

extern boolean benchmark;

void BENCH_Init(const char *level, const char *tics);

// The clock only advances when the game waits for it.
int BENCH_GetTime(void);
void BENCH_SetTime(int time);
void BENCH_Sleep(void);

void BENCH_StartLevel(void);
void BENCH_PollButtons(void);
// Called after each picture. Ends the program when the time is over.
void BENCH_EndFrame(void);
// Before and after showing a picture, which is measured separately.
void BENCH_StartShow(void);
void BENCH_EndShow(const byte *pixels, int size);

#endif
