/*
Copyright (C) 1994-1995 Apogee Software, Ltd.
Copyright (C) 2023 Fabian Greffrath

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
#include <sndfile.h>

#include "rt_cfg.h"
#include "rt_def.h"
#include "w_wad.h"
#include "z_zone.h"

#include "fx_man.h"
#include "rt_sound.h"

#include "music.h"
#include "snd_tables.h"

#define MAX_CHANNELS 32

static struct
{
	sound_t *sfx;
	int x, y;
} channels[MAX_CHANNELS];

// Counts the uses of each channel, so that stale handles can be told apart.
static int generation[MAX_CHANNELS];

static int FX_Installed = 0;
static int reverse_stereo;

typedef struct
{
	Sint16 *samples; // mono, at the sample rate of the audio device
	Uint32 frames;
	Uint32 loop_start, loop_end;
	int loops; // -1 for endless
} sample_t;

static struct
{
	const sample_t *sample;
	double pos, step;
	int loops;
	float pan_left, pan_right;
} voices[MAX_CHANNELS];

static SDL_AudioStream *audio_stream;
static int snd_samplerate = 44100;
static float master_gain = 1.0f;
static void (*music_hook)(short *buffer, int frames);

void FX_LockAudio(void)
{
	if (audio_stream)
	{
		SDL_LockAudioStream(audio_stream);
	}
}

void FX_UnlockAudio(void)
{
	if (audio_stream)
	{
		SDL_UnlockAudioStream(audio_stream);
	}
}

int FX_GetSampleRate(void)
{
	return audio_stream ? snd_samplerate : 0;
}

void FX_SetMusicHook(void (*hook)(short *buffer, int frames))
{
	FX_LockAudio();
	music_hook = hook;
	FX_UnlockAudio();
}

// Renders music and all active voices into interleaved stereo samples.
static void mix_frames(Sint16 *buffer, const int frames)
{
	memset(buffer, 0, frames * 2 * sizeof(*buffer));

	if (music_hook)
	{
		music_hook(buffer, frames);
	}

	for (int i = 0; i < MAX_CHANNELS; i++)
	{
		const sample_t *const sample = voices[i].sample;

		if (!sample || !sample->frames)
		{
			continue;
		}

		const float gain_left = master_gain * voices[i].pan_left;
		const float gain_right = master_gain * voices[i].pan_right;

		for (int j = 0; j < frames; j++)
		{
			const Uint32 end =
				voices[i].loops ? sample->loop_end : sample->frames;
			const Uint32 index = (Uint32)voices[i].pos;
			const Uint32 next = index + 1 < end	  ? index + 1
								: voices[i].loops ? sample->loop_start
												  : index;
			const float frac = (float)(voices[i].pos - index);
			const float value =
				sample->samples[index] +
				frac * (sample->samples[next] - sample->samples[index]);

			buffer[2 * j] = SDL_clamp(buffer[2 * j] + (int)(value * gain_left),
									  SDL_MIN_SINT16, SDL_MAX_SINT16);
			buffer[2 * j + 1] =
				SDL_clamp(buffer[2 * j + 1] + (int)(value * gain_right),
						  SDL_MIN_SINT16, SDL_MAX_SINT16);

			voices[i].pos += voices[i].step;

			if (voices[i].pos >= end)
			{
				if (!voices[i].loops)
				{
					voices[i].sample = NULL;
					break;
				}

				if (voices[i].loops > 0)
				{
					voices[i].loops--;
				}

				voices[i].pos =
					sample->loop_start +
					SDL_fmod(voices[i].pos - end, end - sample->loop_start);
			}
		}
	}
}

static void SDLCALL audio_callback(void *userdata, SDL_AudioStream *stream,
								   int additional_amount, int total_amount)
{
	Sint16 buffer[2 * 512];

	(void)userdata;
	(void)total_amount;

	while (additional_amount >= (int)(2 * sizeof(*buffer)))
	{
		const int frames =
			SDL_min(additional_amount / (int)(2 * sizeof(*buffer)), 512);

		mix_frames(buffer, frames);
		SDL_PutAudioStreamData(stream, buffer, frames * 2 * sizeof(*buffer));
		additional_amount -= frames * 2 * sizeof(*buffer);
	}
}

/**********************************************************************
   module: MULTIVOC.C

   author: James R. Dose
   date:   December 20, 1993

   Routines to provide multichannel digitized sound playback for
   Sound Blaster compatible sound cards.

   (c) Copyright 1993 James R. Dose.  All Rights Reserved.
**********************************************************************/

#define MV_MaxPanPosition 31
#define MV_NumPanPositions (MV_MaxPanPosition + 1)

#define MIX_VOLUME(volume) \
	((max(0, min((volume), 255)) * (MV_MaxVolume + 1)) >> 8)

typedef struct
{
	unsigned char left;
	unsigned char right;
} Pan;

static Pan MV_PanTable[MV_NumPanPositions][63 + 1];
static int MV_MaxVolume = 63;

/*---------------------------------------------------------------------
   Function: MV_CalcPanTable

   Create the table used to determine the stereo volume level of
   a sound located at a specific angle and distance from the listener.
---------------------------------------------------------------------*/

static void MV_CalcPanTable(void)
{
	int level;
	int angle;
	int distance;
	int HalfAngle;
	int ramp;

	HalfAngle = (MV_NumPanPositions / 2);

	for (distance = 0; distance <= MV_MaxVolume; distance++)
	{
		level = (255 * (MV_MaxVolume - distance)) / MV_MaxVolume;
		for (angle = 0; angle <= HalfAngle / 2; angle++)
		{
			ramp = level - ((level * angle) / (MV_NumPanPositions / 4));

			MV_PanTable[angle][distance].left = ramp;
			MV_PanTable[HalfAngle - angle][distance].left = ramp;
			MV_PanTable[HalfAngle + angle][distance].left = level;
			MV_PanTable[MV_MaxPanPosition - angle][distance].left = level;

			MV_PanTable[angle][distance].right = level;
			MV_PanTable[HalfAngle - angle][distance].right = level;
			MV_PanTable[HalfAngle + angle][distance].right = ramp;
			MV_PanTable[MV_MaxPanPosition - angle][distance].right = ramp;
		}
	}
}

/*---------------------------------------------------------------------
   Function: MV_SetPan

   Sets the stereo and mono volume level of the voice associated
   with the specified handle.
---------------------------------------------------------------------*/

static int MV_SetPan(int channel, int vol, int left, int right)
{

	FX_LockAudio();
	voices[channel].pan_left = (reverse_stereo ? right : left) / 255.0f;
	voices[channel].pan_right = (reverse_stereo ? left : right) / 255.0f;
	FX_UnlockAudio();

	return FX_Ok;
}

/*---------------------------------------------------------------------
   Function: MV_Pan3D

   Set the angle and distance from the listener of the voice associated
   with the specified handle.
---------------------------------------------------------------------*/

static int MV_Pan3D(int channel, int angle, int distance)
{
	int left;
	int right;
	int mid;
	int volume;


	if (distance < 0)
	{
		distance = -distance;
		angle += MV_NumPanPositions / 2;
	}

	volume = MIX_VOLUME(distance);

	// Ensure angle is within 0 - 31
	angle &= MV_MaxPanPosition;

	left = MV_PanTable[angle][volume].left;
	right = MV_PanTable[angle][volume].right;
	mid = max(0, 255 - distance);

	return MV_SetPan(channel, mid, left, right);
}

/**********************************************************************
   module: FX_MAN.C

   author: James R. Dose
   date:   March 17, 1994

   Device independant sound effect routines.

   (c) Copyright 1994 James R. Dose.  All Rights Reserved.
**********************************************************************/

void FX_SetReverb(int reverb)
{
}

void FX_SetVolume(int volume)
{
	FX_LockAudio();
	master_gain = (volume >> 1) / 128.0f;
	FX_UnlockAudio();
}

char *FX_ErrorString(int ErrorNumber)
{
	return (char *)SDL_GetError();
}

static int make_handle(const int channel)
{
	return generation[channel] * MAX_CHANNELS + channel;
}

// Returns the channel of a handle, or -1 if the channel has been reused.
static int get_channel(const int handle)
{
	if (handle < 0 ||
		handle / MAX_CHANNELS != generation[handle % MAX_CHANNELS])
	{
		return -1;
	}

	return handle % MAX_CHANNELS;
}

static int channel_active(const int channel)
{
	FX_LockAudio();
	const int active = (voices[channel].sample != NULL);
	FX_UnlockAudio();

	return active;
}

static void stop_channel(const int channel)
{
	if (channels[channel].sfx)
	{
		FX_LockAudio();
		voices[channel].sample = NULL;
		FX_UnlockAudio();

		memset(&channels[channel], 0, sizeof(channels[channel]));
	}
}

int FX_StopSound(int handle)
{
	const int channel = get_channel(handle);

	if (channel < 0)
	{
		return FX_Error;
	}

	stop_channel(channel);

	return FX_Ok;
}

// Calculate slice size, the result must be a power of two.

static int GetSliceSize(void)
{
	int limit;
	int n;

	limit = snd_samplerate / 35; // VBLCOUNTER

	// Try all powers of two, not exceeding the limit.

	for (n = 0;; ++n)
	{
		// 2^n <= limit < 2^n+1 ?

		if ((1 << (n + 1)) > limit)
		{
			return (1 << n);
		}
	}

	// Should never happen?

	return 1024;
}

int FX_SetupCard(void)
{
	SDL_AudioSpec spec = { SDL_AUDIO_S16, 2, snd_samplerate };
	SDL_AudioSpec device_spec;
	char hint[16];

	if (!SDL_InitSubSystem(SDL_INIT_AUDIO))
	{
		fprintf(stderr, "\n Couldn't initialize SDL audio: %s", SDL_GetError());
		return FX_Error;
	}

	// Follow the sample rate of the audio device.
	if (SDL_GetAudioDeviceFormat(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
								 &device_spec, NULL) &&
		device_spec.freq > 0)
	{
		// FluidSynth supports at most 96 kHz, SDL resamples for faster devices.
		snd_samplerate = spec.freq = SDL_min(device_spec.freq, 96000);
	}

	SDL_snprintf(hint, sizeof(hint), "%d", GetSliceSize());
	SDL_SetHint(SDL_HINT_AUDIO_DEVICE_SAMPLE_FRAMES, hint);

	audio_stream = SDL_OpenAudioDeviceStream(SDL_AUDIO_DEVICE_DEFAULT_PLAYBACK,
											 &spec, audio_callback, NULL);

	if (!audio_stream)
	{
		fprintf(stderr, "\n Couldn't open audio with desired format: %s",
				SDL_GetError());
		return FX_Error;
	}

	printf("\n Configured audio device with %.1f kHz (S16), %d channels.",
		   (float)snd_samplerate / 1000, spec.channels);

	SDL_ResumeAudioStreamDevice(audio_stream);

	FX_Installed = true;

	return FX_Ok;
}

int FX_Shutdown(void)
{
	if (FX_Installed)
	{
		SDL_DestroyAudioStream(audio_stream);
		audio_stream = NULL;
		music_hook = NULL;
		FX_Installed = 0;
	}

	return FX_Ok;
}

extern int SoundNumber(int x);

typedef struct
{
	const unsigned char *data;
	sf_count_t size, pos;
} memfile_t;

static sf_count_t memfile_length(void *user)
{
	return ((memfile_t *)user)->size;
}

static sf_count_t memfile_seek(sf_count_t offset, int whence, void *user)
{
	memfile_t *const file = user;
	sf_count_t pos = offset;

	if (whence == SEEK_CUR)
	{
		pos += file->pos;
	}
	else if (whence == SEEK_END)
	{
		pos += file->size;
	}

	file->pos = SDL_clamp(pos, 0, file->size);

	return file->pos;
}

static sf_count_t memfile_read(void *ptr, sf_count_t count, void *user)
{
	memfile_t *const file = user;
	const sf_count_t n = SDL_min(count, file->size - file->pos);

	memcpy(ptr, file->data + file->pos, n);
	file->pos += n;

	return n;
}

static sf_count_t memfile_tell(void *user)
{
	return ((memfile_t *)user)->pos;
}

// Returns the number of sample frames in a VOC sound data block.
static Uint32 block_frames(const unsigned char *block, const int length)
{
	if (block[0] == 1 && length > 6)
	{
		return length - 6;
	}

	if (block[0] == 2)
	{
		return length - 4;
	}

	if (block[0] == 9 && length > 16)
	{
		const int frame_size = block[8] / 8 * block[9];

		return frame_size ? (length - 16) / frame_size : 0;
	}

	return 0;
}

// Removes VOC repeat blocks in place, as libsndfile reads them as sample data,
// and stores the loop they describe.
static int strip_repeat_blocks(unsigned char *data, const int size,
							   sample_t *const loop)
{
	Uint32 frames = 0;
	int src = size > 21 ? data[20] | (data[21] << 8) : size;
	int dst = src;

	while (src + 4 <= size && data[src] != 0)
	{
		const int type = data[src];
		const int length =
			4 + (data[src + 1] | (data[src + 2] << 8) | (data[src + 3] << 16));

		if (src + length > size)
		{
			break;
		}

		if (type == 6 && length >= 6)
		{
			const int count = data[src + 4] | (data[src + 5] << 8);

			loop->loops = count == 0xffff ? -1 : count;
			loop->loop_start = frames;
		}
		else if (type == 7)
		{
			loop->loop_end = frames;
		}

		if (type != 6 && type != 7)
		{
			frames += block_frames(data + src, length);
			memmove(data + dst, data + src, length);
			dst += length;
		}

		src += length;
	}

	if (dst < size)
	{
		data[dst++] = 0;
	}

	return dst;
}

// Decodes a sound lump with libsndfile into mono samples at the device rate.
static sample_t *load_sample(unsigned char *data, int size)
{
	sample_t loop = { 0 };

	size = strip_repeat_blocks(data, size, &loop);

	memfile_t memfile = { data, size, 0 };
	SF_VIRTUAL_IO io = { memfile_length, memfile_seek, memfile_read, NULL,
						 memfile_tell };
	SF_INFO info = { 0 };
	SNDFILE *const file = sf_open_virtual(&io, SFM_READ, &info, &memfile);

	if (!file)
	{
		return NULL;
	}

	const int channels = info.channels;
	short *const raw = SDL_malloc(info.frames * channels * sizeof(*raw));
	Sint16 *samples = SDL_malloc(info.frames * sizeof(*samples));
	sample_t *sample = SDL_malloc(sizeof(*sample));

	if (!raw || !samples || !sample)
	{
		sf_close(file);
		SDL_free(raw);
		SDL_free(samples);
		SDL_free(sample);
		return NULL;
	}

	Uint32 frames = sf_readf_short(file, raw, info.frames);
	sf_close(file);

	for (Uint32 i = 0; i < frames; i++)
	{
		int sum = 0;

		for (int c = 0; c < channels; c++)
		{
			sum += raw[i * channels + c];
		}

		samples[i] = sum / channels;
	}

	SDL_free(raw);

	if (info.samplerate != snd_samplerate)
	{
		const SDL_AudioSpec src = { SDL_AUDIO_S16, 1, info.samplerate };
		const SDL_AudioSpec dst = { SDL_AUDIO_S16, 1, snd_samplerate };
		Uint8 *converted;
		int converted_len;

		if (!SDL_ConvertAudioSamples(&src, (const Uint8 *)samples,
									 frames * sizeof(*samples), &dst,
									 &converted, &converted_len))
		{
			SDL_free(samples);
			SDL_free(sample);
			return NULL;
		}

		SDL_free(samples);
		samples = (Sint16 *)converted;
		frames = converted_len / sizeof(*samples);
	}

	sample->samples = samples;
	sample->frames = frames;

	// Loop points are given at the sample rate of the lump.
	sample->loop_start = SDL_min(
		(Uint64)loop.loop_start * snd_samplerate / info.samplerate, frames);
	sample->loop_end = SDL_min(
		(Uint64)loop.loop_end * snd_samplerate / info.samplerate, frames);
	sample->loops = sample->loop_end > sample->loop_start ? loop.loops : 0;

	return sample;
}

int FX_Init(void)
{
	int i;

	printf("\n Precaching all sound effects... ");
	for (i = 0; i < SD_LASTSOUND; i++)
	{
		int snd = SoundNumber(i);

		if (snd >= 0)
		{
			unsigned char *data;
			int size;

			data = W_CacheLumpNum(snd, PU_STATIC, CvtNull, 1);
			size = W_LumpLength(snd);

			if (!(sounds[i].chunk = load_sample(data, size)))
			{
				fprintf(stderr, "FX_Init: %s (%s)\n", sf_strerror(NULL),
						W_GetNameForNum(snd));
			}

			Z_Free(data);
		}
	}
	printf("done.");

	printf("\n Calculating stereo panning... ");
	MV_CalcPanTable();
	printf("done.");

	return FX_Ok;
}

void FX_SetReverseStereo(int setting)
{
	reverse_stereo = setting;
}

int FX_GetReverseStereo(void)
{
	return reverse_stereo;
}

int FX_SoundActive(int handle)
{
	const int channel = get_channel(handle);

	return channel >= 0 && channel_active(channel);
}

// Tells whether the handle is still valid and plays the given sound.
int VoiceIsPlaying(int handle, int sndnum)
{
	const int channel = get_channel(handle);

	return channel >= 0 && channel_active(channel) &&
		   channels[channel].sfx == &sounds[sndnum];
}

// Returns the number of channels to use, as set in the sound config.
static int num_voices(void)
{
	return SDL_clamp(NumVoices, 1, MAX_CHANNELS);
}

int AllChannelsBusy(void)
{
	for (int i = 0; i < num_voices(); i++)
	{
		if (!channel_active(i))
		{
			return false;
		}
	}

	return true;
}

int FX_VoiceAvailable(int priority)
{
	int i;
	int min_prio = 255, min_chan = -1;

	for (i = 0; i < num_voices(); i++)
	{
		if (!channels[i].sfx || !channel_active(i))
		{
			return i;
		}

		if (channels[i].sfx->priority < min_prio)
		{
			min_prio = channels[i].sfx->priority;
			min_chan = i;
		}
	}

	if (priority > min_prio)
	{
		return min_chan;
	}

	return -1;
}

// Converts a pitch offset in cents to a playback rate.
static double pitch_step(const int pitchoffset)
{
	return PitchShift ? SDL_pow(2.0, pitchoffset / 1200.0) : 1.0;
}

int FX_Play(int channel, int sndnum, int pitchoffset, int angle, int distance,
			int priority)
{
	if (channel < 0 || channel >= MAX_CHANNELS)
	{
		return -1;
	}

	stop_channel(channel);

	if (sounds[sndnum].chunk)
	{
		channels[channel].sfx = &sounds[sndnum];

		MV_Pan3D(channel, angle, distance);

		FX_LockAudio();
		voices[channel].sample = sounds[sndnum].chunk;
		voices[channel].pos = 0;
		voices[channel].step = pitch_step(pitchoffset);
		voices[channel].loops = voices[channel].sample->loops;
		FX_UnlockAudio();

		generation[channel] =
			(generation[channel] + 1) % (SDL_MAX_SINT32 / MAX_CHANNELS);

		return make_handle(channel);
	}

	return -1;
}

int FX_SetXY(int handle, int x, int y)
{
	const int channel = get_channel(handle);

	if (channel < 0)
	{
		return FX_Error;
	}

	channels[channel].x = x;
	channels[channel].y = y;

	return FX_Ok;
}

int FX_SetPitch(int handle, int pitchoffset)
{
	const int channel = get_channel(handle);

	if (channel < 0)
	{
		return FX_Error;
	}

	FX_LockAudio();
	voices[channel].step = pitch_step(pitchoffset);
	FX_UnlockAudio();

	return FX_Ok;
}

int FX_Pan3D(int handle, int angle, int distance)
{
	const int channel = get_channel(handle);

	if (channel < 0)
	{
		return FX_Error;
	}

	return MV_Pan3D(channel, angle, distance);
}

int FX_SetPan(int handle, int vol, int left, int right)
{
	const int channel = get_channel(handle);

	if (channel < 0)
	{
		return FX_Error;
	}

	return MV_SetPan(channel, vol, left, right);
}

int FX_StopAllSounds(void)
{
	int i;

	for (i = 0; i < MAX_CHANNELS; i++)
	{
		stop_channel(i);
	}

	return FX_Ok;
}

int FX_AllSoundsRTP(void)
{
	int i;

	for (i = 0; i < MAX_CHANNELS; i++)
	{
		if (channel_active(i))
		{
			if (channels[i].x | channels[i].y)
			{
				SD_PanRTP(make_handle(i), channels[i].x, channels[i].y);
			}
		}
		else
		{
			stop_channel(i);
		}
	}

	return FX_Ok;
}
