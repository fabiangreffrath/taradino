/*
Copyright (C) 1994-1995 Apogee Software, Ltd.
Copyright (C) 2025 Fabian Greffrath

 This package is free software; you can redistribute it and/or modify
 it under the terms of the GNU General Public License as published by
 the Free Software Foundation; either version 2 of the License, or
 (at your option) any later version.
 .
 This package is distributed in the hope that it will be useful,
 but WITHOUT ANY WARRANTY; without even the implied warranty of
 MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 GNU General Public License for more details.
 .
 You should have received a copy of the GNU General Public License
 along with this package. If not, see <https://www.gnu.org/licenses/>.
*/

#include "music.h"

char *soundfont_cfg = "soundfont.sf2";

#if defined(HAVE_FLUIDSYNTH)

#include <SDL3/SDL.h>
#include <fluidsynth.h>

#include "i_glob.h"
#include "m_misc.h"

#if !defined(_WIN32)
static const char *UserHomeDir(void)
{
	const char *home_dir = M_getenv("HOME");

	if (home_dir == NULL)
	{
		home_dir = "/";
	}

	return home_dir;
}

static const char *UserDataDir(void)
{
	static char *data_dir;

	if (data_dir == NULL)
	{
		data_dir = M_getenv("XDG_DATA_HOME");

		if (data_dir == NULL || *data_dir == '\0')
		{
			const char *home_dir = UserHomeDir();
			data_dir = M_StringJoin(home_dir, "/.local/share", NULL);
		}
	}

	return data_dir;
}

static const char *ScanDir(const char *dir)
{
	const char *ret = NULL;

	glob_t *glob = I_StartMultiGlob(dir, GLOB_FLAG_NOCASE | GLOB_FLAG_SORTED,
									"*.sf2", "*.sf3", NULL);

	const char *filename = I_NextGlob(glob);
	if (filename)
	{
		ret = M_StringDuplicate(filename);
	}

	I_EndGlob(glob);

	return ret;
}

static const char *GetSoundFont(void)
{
	const char *ret = NULL;

	const struct
	{
		const char *(*func)(void);
		const char *dir;
	} dirs[] = {
		// RedHat/Fedora/Arch
		{ NULL, "/usr/share/soundfonts" },
		{ UserDataDir, "soundfonts" },
		// Debian/Ubuntu/OpenSUSE
		{ NULL, "/usr/share/sounds/sf2" },
		{ UserDataDir, "sounds/sf2" },
		{ NULL, "/usr/share/sounds/sf3" },
		{ UserDataDir, "sounds/sf3" },
	};

	for (int i = 0; i < arrlen(dirs); ++i)
	{
		if (dirs[i].func && dirs[i].dir)
		{
			char *dir = M_StringJoin(dirs[i].func(), DIR_SEPARATOR_S,
									 dirs[i].dir, NULL);
			ret = ScanDir(dir);
			free(dir);
		}
		else if (dirs[i].func)
		{
			ret = ScanDir(dirs[i].func());
		}
		else if (dirs[i].dir)
		{
			ret = ScanDir(dirs[i].dir);
		}

		if (ret)
		{
			break;
		}
	}

	return ret;
}
#endif

#if defined(_WIN32)
#define SOUNDFONT_SEPARATOR ";"
#else
#define SOUNDFONT_SEPARATOR ":"
#endif

static fluid_settings_t *settings;
static fluid_synth_t *synth;
static fluid_player_t *player;
static int num_soundfonts;
static int is_paused;
static int pending_position;
static int fade_total, fade_left; // fade-out length and remainder in frames
static float applied_gain = -1.0f;

// Loads all soundfonts of a list separated like in SDL_SOUNDFONTS.
static int load_soundfonts(const char *list)
{
	char *const copy = M_StringDuplicate(list);
	char *save;
	int count = 0;

	for (const char *path = SDL_strtok_r(copy, SOUNDFONT_SEPARATOR, &save);
		 path; path = SDL_strtok_r(NULL, SOUNDFONT_SEPARATOR, &save))
	{
		if (fluid_synth_sfload(synth, path, 1) != FLUID_FAILED)
		{
			count++;
		}
	}

	free(copy);

	return count;
}

// Renders the song into the mixer, applying volume and fade-out to the gain.
static void fluid_callback(short *buffer, int frames)
{
	if (!player || is_paused ||
		fluid_player_get_status(player) != FLUID_PLAYER_PLAYING)
	{
		return;
	}

	float gain = ((music_volume + 1) >> 1) / 128.0f;

	if (fade_total)
	{
		gain *= (float)fade_left / fade_total;
		fade_left -= frames;

		if (fade_left <= 0)
		{
			fluid_player_stop(player);
			fade_total = 0;
		}
	}

	if (gain != applied_gain)
	{
		fluid_synth_set_gain(synth, gain);
		applied_gain = gain;
	}

	// The player can only seek after it has loaded the song while rendering.
	if (pending_position && fluid_player_get_total_ticks(player) > 0)
	{
		fluid_player_seek(player, pending_position);
		pending_position = 0;
	}

	fluid_synth_write_s16(synth, frames, buffer, 0, 2, buffer, 1, 2);
}

static void FLUID_Log_Error(int level, const char *message, void *data)
{
	(void)level;
	(void)data;

	fprintf(stderr, " FluidSynth: \"%s\"\n", message);
}

static int FLUID_Init(int samplerate)
{
	if (!synth)
	{
		const char *env_soundfont = M_getenv("SDL_SOUNDFONTS");
		const char *soundfont = env_soundfont;

		if (soundfont == NULL || *soundfont == '\0')
		{
			soundfont = M_FileCaseExists(soundfont_cfg);
		}

		if (soundfont == NULL)
		{
#if defined(_WIN32)
			const char *sys = M_getenv("SystemRoot");
			char *path = M_StringJoin(sys ? sys : "C:\\Windows",
									  "\\System32\\drivers\\gm.dls", NULL);
			soundfont = M_FileCaseExists(path);
			free(path);
#else
			soundfont = GetSoundFont();
#endif
		}

		fluid_set_log_function(FLUID_PANIC, FLUID_Log_Error, NULL);
		fluid_set_log_function(FLUID_ERR, FLUID_Log_Error, NULL);
		fluid_set_log_function(FLUID_WARN, NULL, NULL);
		fluid_set_log_function(FLUID_INFO, NULL, NULL);
		fluid_set_log_function(FLUID_DBG, NULL, NULL);

		settings = new_fluid_settings();
		fluid_settings_setnum(settings, "synth.sample-rate", samplerate);
		synth = new_fluid_synth(settings);

		if (soundfont)
		{
			num_soundfonts = load_soundfonts(soundfont);
		}

		if (num_soundfonts > 0)
		{
			printf(" Using Soundfont %s\n", soundfont);
		}
		else
		{
			printf(" No Soundfont found!\n");
		}
	}

	if (num_soundfonts == 0)
	{
		return MUSIC_Error;
	}

	FX_SetMusicHook(fluid_callback);

	return MUSIC_Ok;
}

static int FLUID_SongPlaying(void)
{
	return (player && (is_paused ||
					   fluid_player_get_status(player) == FLUID_PLAYER_PLAYING))
			   ? __FX_TRUE
			   : __FX_FALSE;
}

static void FLUID_Pause(void)
{
	FX_LockAudio();

	if (player && !is_paused &&
		fluid_player_get_status(player) == FLUID_PLAYER_PLAYING)
	{
		fluid_player_stop(player);
		is_paused = 1;
	}

	FX_UnlockAudio();
}

static int FLUID_StopSong(void)
{
	FX_LockAudio();

	if (player)
	{
		delete_fluid_player(player);
		player = NULL;
	}

	is_paused = 0;
	fade_total = 0;
	pending_position = 0;

	FX_UnlockAudio();

	return MUSIC_Ok;
}

static int FLUID_Shutdown(void)
{
	FX_SetMusicHook(NULL);

	return FLUID_StopSong();
}

static int FLUID_PlaySong(unsigned char *song, int size, int loopflag)
{
	if (!synth || num_soundfonts == 0)
	{
		return MUSIC_Error;
	}

	FLUID_StopSong();

	FX_LockAudio();

	fluid_synth_system_reset(synth);
	player = new_fluid_player(synth);

	if (!player || fluid_player_add_mem(player, song, size) != FLUID_OK)
	{
		if (player)
		{
			delete_fluid_player(player);
			player = NULL;
		}

		FX_UnlockAudio();
		return MUSIC_Error;
	}

	fluid_player_set_loop(player, (loopflag == MUSIC_PlayOnce) ? 1 : -1);
	fluid_player_play(player);

	FX_UnlockAudio();

	return MUSIC_Ok;
}

static void FLUID_Continue(void)
{
	if (is_paused)
	{
		FX_LockAudio();
		fluid_player_play(player);
		is_paused = 0;
		FX_UnlockAudio();
	}
	else if (music_songdata)
	{
		FLUID_PlaySong(music_songdata, music_songdatasize, music_loopflag);
	}
}

static int FLUID_FadeVolume(int tovolume, int milliseconds)
{
	(void)tovolume;

	if (FLUID_SongPlaying() && milliseconds > 0)
	{
		FX_LockAudio();
		fade_total = fade_left =
			(int)((Sint64)milliseconds * FX_GetSampleRate() / 1000);
		FX_UnlockAudio();
	}

	return MUSIC_Ok;
}

static int FLUID_FadeActive(void)
{
	// A fade only advances while the song is being rendered.
	return (fade_total > 0 && player && !is_paused &&
			fluid_player_get_status(player) == FLUID_PLAYER_PLAYING)
			   ? __FX_TRUE
			   : __FX_FALSE;
}

static void FLUID_SetPosition(int position)
{
	FX_LockAudio();
	pending_position = position;
	FX_UnlockAudio();
}

static int FLUID_GetPosition(void)
{
	int position = 0;

	FX_LockAudio();

	if (player)
	{
		position = pending_position ? pending_position
									: fluid_player_get_current_tick(player);
	}

	FX_UnlockAudio();

	return position;
}

music_module_t fluid_music_module = {
	FLUID_Init,		  FLUID_Shutdown,	 FLUID_SongPlaying, FLUID_Continue,
	FLUID_Pause,	  FLUID_StopSong,	 FLUID_PlaySong,	FLUID_FadeVolume,
	FLUID_FadeActive, FLUID_SetPosition, FLUID_GetPosition,
};

#endif
