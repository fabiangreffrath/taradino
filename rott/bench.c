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

#include <SDL3/SDL.h>

#include <stdio.h>
#include <stdlib.h>

#include "rt_def.h"
#include "bench.h"
#include "rt_actor.h"
#include "rt_game.h"
#include "rt_main.h"
#include "rt_playr.h"
#include "rt_rand.h"
#include "rt_util.h"

boolean benchmark = false;

static int bench_tics = 700;
static int now = 1, queries;
static int start_tic;
static int frames;
static boolean running;
static Uint64 frame_start, show_start;
static Uint64 game_time, show_time, longest;
static Uint64 show_in_frame;
static Uint32 picture_sum = 1, state_sum = 1;

extern int startlevel;

void BENCH_Init(const char *level, const char *tics)
{
	const int number = level ? atoi(level) : 0;

	if (number < 1)
		Error("Usage: bench LEVEL [TICS]");

	benchmark = true;
	startlevel = number - 1;

	if (tics && atoi(tics) > 0)
		bench_tics = atoi(tics);
}

int BENCH_GetTime(void)
{
	// For loops which wait without sleeping
	if (++queries > 10000)
		BENCH_Sleep();

	return now;
}

void BENCH_SetTime(int time)
{
	now = time;
}

void BENCH_Sleep(void)
{
	queries = 0;
	now++;
}

static void add(Uint32 *sum, const Uint32 value)
{
	*sum = (*sum ^ value) * 16777619u;
	*sum ^= *sum >> 15;
}

void BENCH_StartLevel(void)
{
	running = true;
	start_tic = gamestate.TimeCount;
	frame_start = SDL_GetPerformanceCounter();
	// The player has to survive
	godmode = 1;
}

void BENCH_PollButtons(void)
{
	// Runs into walls often enough to see something else from time to time
	const int step = gamestate.TimeCount / 12;
	const Uint32 random = (Uint32)step * 2654435761u >> 16;

	if (!running)
		return;

	memset(buttonpoll, 0, sizeof(boolean) * NUMBUTTONS);
	buttonpoll[di_north] = (random & 7) != 0;
	buttonpoll[di_east] = (random & 0x70) == 0x10;
	buttonpoll[di_west] = (random & 0x60) == 0x40;
	buttonpoll[bt_run] = (random & 0x80) != 0;
	buttonpoll[bt_attack] = (random & 0x300) == 0x100;
	buttonpoll[bt_use] = gamestate.TimeCount % 10 == 0;
	buttonpoll[bt_swapweapon] = (random & 0x3c00) == 0;
}

void BENCH_StartShow(void)
{
	show_start = SDL_GetPerformanceCounter();
}

void BENCH_EndShow(const byte *pixels, int size)
{
	const Uint64 end = SDL_GetPerformanceCounter();

	if (!running)
		return;

	show_time += end - show_start;

	for (int i = 0; i + 4 <= size; i += 4)
	{
		Uint32 value;

		memcpy(&value, pixels + i, 4);
		add(&picture_sum, value);
	}

	// The checksum doesn't count
	show_in_frame += SDL_GetPerformanceCounter() - show_start;
}

void BENCH_EndFrame(void)
{
	const Uint64 end = SDL_GetPerformanceCounter();
	const Uint64 time = end - frame_start - show_in_frame;
	const double ms = 1000.0 / SDL_GetPerformanceFrequency();

	if (!running)
		return;

	frames++;
	game_time += time;
	longest = SDL_max(longest, time);

	for (const objtype *ob = firstactive; ob; ob = ob->nextactive)
	{
		add(&state_sum, ob->x);
		add(&state_sum, ob->y);
		add(&state_sum, ob->z);
		add(&state_sum, ob->angle);
		add(&state_sum, ob->hitpoints);
		add(&state_sum, ob->obclass);
	}
	add(&state_sum, GetRNGindex());
	add(&state_sum, gamestate.score);

	if (gamestate.TimeCount - start_tic >= bench_tics ||
		playstate != ex_stillplaying)
	{
		printf("\nbench level %d: %d pictures, game %.3f ms, show %.3f ms, "
			   "longest %.2f ms, state %d, pictures %08x, game %08x\n",
			   startlevel + 1, frames, game_time * ms / frames,
			   show_time * ms / frames, longest * ms, playstate, picture_sum,
			   state_sum);
		fflush(stdout);
		ShutDown(0);
	}

	show_in_frame = 0;
	frame_start = SDL_GetPerformanceCounter();
}
