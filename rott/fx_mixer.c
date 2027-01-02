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

#include <AL/al.h>
#include <AL/alc.h>
#include <AL/alext.h>
#include <SDL3/SDL.h>
#if defined(HAVE_SNDFILE)
#include <sndfile.h>
#endif

#include "rt_cfg.h"
#include "rt_def.h"
#include "w_wad.h"
#include "z_zone.h"

#include "fx_man.h"
#include "rt_sound.h"

#include "music.h"
#include "snd_tables.h"

#define MAX_CHANNELS 16

static struct
{
	sound_t *sfx;
	boolean positioned, panned;
	int x, y, z;
	float left, right;
} channels[MAX_CHANNELS];

// Counts the uses of each channel, so that stale handles can be told apart.
static int generation[MAX_CHANNELS];

static int FX_Installed = 0;
static int reverse_stereo;
#ifndef __EMSCRIPTEN__
static boolean has_radius;
#endif

static ALCdevice *device;
static ALCcontext *context;
// Two sources per channel, hard left and right for 2D sounds.
static ALuint sources[MAX_CHANNELS][2], music_source;
#ifdef __EMSCRIPTEN__
// Browsers have no callback buffers. The more is queued, the longer can the
// game be busy without a gap in the music. That is 0.2 s with 48 kHz.
#define NUM_MUSIC_BUFFERS 10
#define MUSIC_BUFFER_FRAMES 1024
static ALuint music_buffers[NUM_MUSIC_BUFFERS];
static Uint64 music_time;
int music_gaps; // for web/test.mjs
#else
static ALuint music_buffer;
#endif
static ALuint buffers[MAXSOUNDS];
static boolean endless[MAXSOUNDS];
static SDL_Mutex *music_mutex;
static int snd_samplerate = 44100;
static float master_gain = 1.0f;
static const char *error_string = "";
static void (*music_hook)(short *buffer, int frames);

void FX_LockAudio(void)
{
	SDL_LockMutex(music_mutex);
}

void FX_UnlockAudio(void)
{
	SDL_UnlockMutex(music_mutex);
}

int FX_GetSampleRate(void)
{
	return FX_Installed ? snd_samplerate : 0;
}

void FX_SetMusicHook(void (*hook)(short *buffer, int frames))
{
	FX_LockAudio();
	music_hook = hook;
	FX_UnlockAudio();
}

// Fills the streaming buffer of the music source, called from the mixer thread.
#ifdef __EMSCRIPTEN__
#define AL_APIENTRY
#endif
static ALsizei AL_APIENTRY music_callback(void *userdata, void *data,
										  ALsizei bytes)
{
	short *buffer = data;
	int frames = bytes / (2 * sizeof(*buffer));

	(void)userdata;
	memset(data, 0, bytes);

	FX_LockAudio();

	while (music_hook && frames > 0)
	{
		const int count = SDL_min(frames, 512);

		music_hook(buffer, count);
		buffer += 2 * count;
		frames -= count;
	}

	FX_UnlockAudio();

	return bytes;
}

#ifdef __EMSCRIPTEN__

static void queue_music(const ALuint buffer)
{
	static short data[2 * MUSIC_BUFFER_FRAMES];

	music_callback(NULL, data, sizeof(data));
	alBufferData(buffer, AL_FORMAT_STEREO16, data, sizeof(data),
				 snd_samplerate);
	alSourceQueueBuffers(music_source, 1, &buffer);
}

// Called while the game waits, as there is no mixer thread.
void FX_UpdateMusic(void)
{
	const Uint64 now = SDL_GetTicks();
	ALint processed = 0, state = AL_STOPPED;

	if (!FX_Installed)
	{
		return;
	}

	alGetSourcei(music_source, AL_BUFFERS_PROCESSED, &processed);

	while (processed-- > 0)
	{
		ALuint buffer = 0;

		alSourceUnqueueBuffers(music_source, 1, &buffer);
		queue_music(buffer);
		music_time = now;
	}

	alGetSourcei(music_source, AL_SOURCE_STATE, &state);

	if (state != AL_PLAYING)
	{
		alSourcePlay(music_source);
		music_gaps++;
	}

	// Browsers can suspend the sound. The game waits for music to fade out, so
	// that has to go on.
	if (now - music_time > 2000)
	{
		music_time = now - 2000; // the page was hidden
	}

	while (now - music_time > 500)
	{
		short unheard[2 * MUSIC_BUFFER_FRAMES];

		music_callback(NULL, unheard, sizeof(unheard));
		music_time += 1000 * MUSIC_BUFFER_FRAMES / snd_samplerate;
	}
}

#endif

// Sets the volume of both stereo sides, from 0 to 1 each.
static void set_pan(const int channel, const float left, const float right)
{
	channels[channel].panned = true;
	channels[channel].left = reverse_stereo ? right : left;
	channels[channel].right = reverse_stereo ? left : right;

	for (int i = 0; i < 2; i++)
	{
		const ALuint source = sources[channel][i];

		alSourcei(source, AL_SOURCE_RELATIVE, AL_TRUE);
		alSource3f(source, AL_POSITION, i ? 1.0f : -1.0f, 0.0f, 0.0f);
		alSourcef(source, AL_ROLLOFF_FACTOR, 0.0f);
		alSourcef(source, AL_GAIN,
				  master_gain *
					  (i ? channels[channel].right : channels[channel].left));
	}
}

// Gives the sound of a channel a spatial extent.
static void set_radius(const int channel, const float radius)
{
#ifndef __EMSCRIPTEN__
	if (has_radius)
	{
		alSourcef(sources[channel][0], AL_SOURCE_RADIUS, radius);
	}
#endif
}

// Applies the panning law of the original mixer, with 32 angles.
static void pan_3d(const int channel, int angle, const int distance)
{
	const int volume = SDL_clamp(distance, 0, 255) >> 2;
	const int level = 255 * (63 - volume) / 63;

	angle &= 31;

	const int half = angle & 15;
	const int ramp = level - level * SDL_min(half, 16 - half) / 8;

	set_radius(channel, 0.0f);

	set_pan(channel, (angle < 16 ? ramp : level) / 255.0f,
			(angle < 16 ? level : ramp) / 255.0f);
}

/**********************************************************************
   module: FX_MAN.C

   author: James R. Dose
   date:   March 17, 1994

   Device independant sound effect routines.

   (c) Copyright 1994 James R. Dose.  All Rights Reserved.
**********************************************************************/

void FX_SetVolume(int volume)
{
	master_gain = (volume >> 1) / 128.0f;

	for (int i = 0; i < MAX_CHANNELS; i++)
	{
		if (channels[i].panned)
		{
			alSourcef(sources[i][0], AL_GAIN, master_gain * channels[i].left);
			alSourcef(sources[i][1], AL_GAIN, master_gain * channels[i].right);
		}
		else
		{
			alSourcef(sources[i][0], AL_GAIN, master_gain);
		}
	}
}

char *FX_ErrorString(int ErrorNumber)
{
	return (char *)error_string;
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
	ALint state = AL_STOPPED;

	alGetSourcei(sources[channel][0], AL_SOURCE_STATE, &state);

	return state == AL_PLAYING;
}

static void stop_channel(const int channel)
{
	if (channels[channel].sfx)
	{
		alSourceStopv(2, sources[channel]);
		alSourcei(sources[channel][0], AL_BUFFER, 0);
		alSourcei(sources[channel][1], AL_BUFFER, 0);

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

static int setup_error(const char *message)
{
	error_string = message;
	fprintf(stderr, "\n %s", message);
	FX_Shutdown();

	return FX_Error;
}

// Fills in the context attributes for the current 3D audio settings.
static void get_attribs(ALCint attribs[5])
{
	attribs[0] = ALC_HRTF_SOFT;
	attribs[1] = audio3d && hrtf;
#ifdef __EMSCRIPTEN__
	attribs[2] = 0;
#else
	attribs[2] = ALC_OUTPUT_MODE_SOFT;
	attribs[3] = audio3d ? ALC_ANY_SOFT : ALC_STEREO_BASIC_SOFT;
	attribs[4] = 0;
#endif
}

void FX_Set3DAudio(void)
{
	if (!context || !alcIsExtensionPresent(device, "ALC_SOFT_HRTF"))
	{
		return;
	}

	ALCint attribs[5];
	get_attribs(attribs);
#ifdef __EMSCRIPTEN__
	ALCboolean (*const reset_device)(ALCdevice *, const ALCint *) =
		(ALCboolean (*)(ALCdevice *, const ALCint *))alcGetProcAddress(
			device, "alcResetDeviceSOFT");
#else
	const LPALCRESETDEVICESOFT reset_device =
		(LPALCRESETDEVICESOFT)alcGetProcAddress(device, "alcResetDeviceSOFT");
#endif

	reset_device(device, attribs);
}

int FX_SetupCard(void)
{
	ALCint attribs[5];
	get_attribs(attribs);
	ALCint frequency = 0;

	device = alcOpenDevice(NULL);

	if (!device)
	{
		return setup_error("Couldn't open audio device.");
	}

	const boolean has_hrtf = alcIsExtensionPresent(device, "ALC_SOFT_HRTF");

	context = alcCreateContext(device, has_hrtf ? attribs : NULL);

	if (!context || !alcMakeContextCurrent(context))
	{
		return setup_error("Couldn't create OpenAL context.");
	}

#ifndef __EMSCRIPTEN__
	if (!alIsExtensionPresent("AL_SOFT_callback_buffer") ||
		!alIsExtensionPresent("AL_SOFT_loop_points"))
	{
		return setup_error("OpenAL Soft 1.22 or newer is required.");
	}

	has_radius = alIsExtensionPresent("AL_EXT_SOURCE_RADIUS");
#endif

	alcGetIntegerv(device, ALC_FREQUENCY, 1, &frequency);

	if (frequency > 0)
	{
		// FluidSynth supports at most 96 kHz.
		snd_samplerate = SDL_min(frequency, 96000);
	}

	// Full volume at distance 0, silence at distance 255.
	alDistanceModel(AL_LINEAR_DISTANCE_CLAMPED);

	alGenSources(2 * MAX_CHANNELS, &sources[0][0]);

	for (int i = 0; i < 2 * MAX_CHANNELS; i++)
	{
		const ALuint source = sources[i / 2][i % 2];

		alSourcef(source, AL_REFERENCE_DISTANCE, 0.0f);
		alSourcef(source, AL_MAX_DISTANCE, 255.0f);
	}

	music_mutex = SDL_CreateMutex();

	alGenSources(1, &music_source);
#ifdef __EMSCRIPTEN__
	alGenBuffers(NUM_MUSIC_BUFFERS, music_buffers);

	for (int i = 0; i < NUM_MUSIC_BUFFERS; i++)
	{
		queue_music(music_buffers[i]);
	}

	music_time = SDL_GetTicks();
#else
	const LPALBUFFERCALLBACKSOFT buffer_callback =
		(LPALBUFFERCALLBACKSOFT)alGetProcAddress("alBufferCallbackSOFT");

	alGenBuffers(1, &music_buffer);
	buffer_callback(music_buffer, AL_FORMAT_STEREO16, snd_samplerate,
					music_callback, NULL);
	alSourcei(music_source, AL_BUFFER, music_buffer);
	alSourcei(music_source, AL_DIRECT_CHANNELS_SOFT, AL_TRUE);
#endif
	alSourcePlay(music_source);

	if (alGetError() != AL_NO_ERROR)
	{
		return setup_error("Couldn't set up OpenAL sources.");
	}

	ALCint refresh = 0;
	alcGetIntegerv(device, ALC_REFRESH, 1, &refresh);

	const ALCenum name = alcIsExtensionPresent(device, "ALC_ENUMERATE_ALL_EXT")
							 ? ALC_ALL_DEVICES_SPECIFIER
							 : ALC_DEVICE_SPECIFIER;

	printf("\n OpenAL version: %s", alGetString(AL_VERSION));
	printf("\n OpenAL device: %s", alcGetString(device, name));
	printf("\n Sample rate: %.1f kHz", (float)snd_samplerate / 1000);
	// ALC_REFRESH is rounded down, so the buffer size is approximate.
	printf("\n Samples per update: ~%d", refresh > 0 ? frequency / refresh : 0);

	FX_Installed = true;

	return FX_Ok;
}

int FX_Shutdown(void)
{
	if (context)
	{
		alDeleteSources(1, &music_source);
#ifdef __EMSCRIPTEN__
		alDeleteBuffers(NUM_MUSIC_BUFFERS, music_buffers);
#else
		alDeleteBuffers(1, &music_buffer);
#endif

		for (int i = 0; i < MAX_CHANNELS; i++)
		{
			stop_channel(i);
		}

		alDeleteSources(2 * MAX_CHANNELS, &sources[0][0]);
		alDeleteBuffers(MAXSOUNDS, buffers);
		memset(buffers, 0, sizeof(buffers));
		memset(sources, 0, sizeof(sources));

		alcMakeContextCurrent(NULL);
		alcDestroyContext(context);
		context = NULL;
	}

	if (device)
	{
		alcCloseDevice(device);
		device = NULL;
	}

	music_hook = NULL;
	SDL_DestroyMutex(music_mutex);
	music_mutex = NULL;
	FX_Installed = 0;

	return FX_Ok;
}

extern int SoundNumber(int x);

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

typedef struct
{
	Uint32 loop_start, loop_end;
	boolean endless;
} loop_t;

// Removes VOC repeat blocks in place, as libsndfile reads them as sample data,
// and stores the loop they describe.
static int strip_repeat_blocks(unsigned char *data, const int size,
							   loop_t *const loop)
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
			loop->endless = (data[src + 4] & data[src + 5]) == 0xff;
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

#define FADETIME 1000 // microseconds

// Fades a sound in and out if it starts or ends at a non-zero amplitude.
static void fade_in_out(short *data, const int len, const int freq)
{
	const int fadelen = freq * FADETIME / 1000000;

	if (len < fadelen)
	{
		return;
	}

	if (data[0])
	{
		for (int i = 0; i < fadelen; i++)
		{
			data[i] = data[i] * i / fadelen;
		}
	}

	if (data[len - 1])
	{
		for (int i = 0; i < fadelen; i++)
		{
			data[len - 1 - i] = data[len - 1 - i] * i / fadelen;
		}
	}
}

#if defined(HAVE_SNDFILE)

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

// Decodes a VOC file with libsndfile, mixed to mono. The result belongs to the
// caller.
static short *decode(const unsigned char *data, const int size, Uint32 *count,
					 int *samplerate)
{
	memfile_t memfile = { data, size, 0 };
	SF_VIRTUAL_IO io = { memfile_length, memfile_seek, memfile_read, NULL,
						 memfile_tell };
	SF_INFO info = { 0 };
	SNDFILE *const file = sf_open_virtual(&io, SFM_READ, &info, &memfile);

	if (!file)
	{
		error_string = sf_strerror(NULL);
		return NULL;
	}

	const int channels = info.channels;
	short *samples = SDL_malloc(info.frames * channels * sizeof(*samples));

	if (!samples)
	{
		sf_close(file);
		return NULL;
	}

	const Uint32 frames = sf_readf_short(file, samples, info.frames);
	sf_close(file);

	for (Uint32 i = 0; i < frames; i++)
	{
		int sum = 0;

		for (int c = 0; c < channels; c++)
		{
			sum += samples[i * channels + c];
		}

		samples[i] = sum / channels;
	}

	*count = frames;
	*samplerate = info.samplerate;

	return samples;
}

#else

// The same without libsndfile, for uncompressed sounds. Repeat blocks have to
// be removed before.
static short *decode(const unsigned char *data, const int size, Uint32 *count,
					 int *samplerate)
{
	int channels = 0, bytes = 0;
	Uint32 frames = 0;

	if (size < 26 || memcmp(data, "Creative Voice File\x1a", 20))
	{
		error_string = "not a VOC file";
		return NULL;
	}

	short *const samples = SDL_malloc(size * sizeof(*samples));
	int pos = data[20] | (data[21] << 8);

	while (samples && pos + 4 <= size && data[pos] != 0)
	{
		const unsigned char *const block = data + pos;
		const int length = 4 + (block[1] | (block[2] << 8) | (block[3] << 16));
		const Uint32 n = block_frames(block, length);

		if (length > size - pos)
		{
			break;
		}

		const unsigned char *in = block + 4;

		if (n && block[0] == 1)
		{
			if (block[5] != 0 && block[5] != 4)
			{
				break;
			}

			*samplerate = 1000000 / (256 - block[4]);
			channels = 1;
			bytes = block[5] == 4 ? 2 : 1;
			in = block + 6;
		}
		else if (n && block[0] == 9)
		{
			if (block[10] != 0 && block[10] != 4)
			{
				break;
			}

			*samplerate = block[4] | (block[5] << 8) | (block[6] << 16);
			bytes = block[8] / 8;
			channels = block[9];
			in = block + 16;
		}

		if (n && bytes)
		{
			const Uint32 blockframes =
				(block + length - in) / (bytes * channels);

			for (Uint32 i = 0; i < blockframes; i++)
			{
				int sum = 0;

				for (int c = 0; c < channels; c++, in += bytes)
				{
					sum += bytes == 1 ? (in[0] - 128) * 256
									  : (Sint16)(in[0] | (in[1] << 8));
				}

				samples[frames++] = sum / channels;
			}
		}

		pos += length;
	}

	if (!frames)
	{
		error_string = "unsupported VOC file";
		SDL_free(samples);
		return NULL;
	}

	*count = frames;

	return samples;
}

#endif

// Decodes a sound lump into a mono OpenAL buffer.
static ALuint load_sample(unsigned char *data, int size, boolean *const endless)
{
	loop_t loop = { 0 };
	Uint32 frames = 0;
	int samplerate = 0;

	size = strip_repeat_blocks(data, size, &loop);

	short *const samples = decode(data, size, &frames, &samplerate);

	if (!samples)
	{
		return 0;
	}

	const Uint32 start = SDL_min(loop.loop_start, frames);
	const Uint32 end = SDL_min(loop.loop_end, frames);

	*endless = loop.endless && end > start;

	if (!*endless)
	{
		fade_in_out(samples, frames, samplerate);
	}

	ALuint buffer = 0;

	alGetError();
	alGenBuffers(1, &buffer);
	alBufferData(buffer, AL_FORMAT_MONO16, samples, frames * sizeof(*samples),
				 samplerate);
	SDL_free(samples);

	if (*endless)
	{
		const ALint points[2] = { start, end };

		alBufferiv(buffer, AL_LOOP_POINTS_SOFT, points);
	}

	if (alGetError() != AL_NO_ERROR)
	{
		alDeleteBuffers(1, &buffer);
		return 0;
	}

	return buffer;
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

			if (!(buffers[i] = load_sample(data, size, &endless[i])))
			{
				fprintf(stderr, "FX_Init: %s (%s)\n", error_string,
						W_GetNameForNum(snd));
			}

			Z_Free(data);
		}
	}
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

int AllChannelsBusy(void)
{
	for (int i = 0; i < MAX_CHANNELS; i++)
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

	for (i = 0; i < MAX_CHANNELS; i++)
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
static float pitch_step(const int pitchoffset)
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

	if (buffers[sndnum])
	{
		channels[channel].sfx = &sounds[sndnum];

		for (int i = 0; i < 2; i++)
		{
			const ALuint source = sources[channel][i];

			alSourcei(source, AL_BUFFER, buffers[sndnum]);
			alSourcei(source, AL_LOOPING, endless[sndnum]);
			alSourcef(source, AL_PITCH, pitch_step(pitchoffset));
		}

		pan_3d(channel, angle, distance);
		alSourcePlayv(2, sources[channel]);

		generation[channel] =
			(generation[channel] + 1) % (SDL_MAX_SINT32 / MAX_CHANNELS);

		return make_handle(channel);
	}

	return -1;
}

// Converts map coordinates, with z pointing down, to mirrored OpenAL space.
static void convert(ALfloat *out, const int x, const int y, const int z)
{
	out[0] = (reverse_stereo ? -x : x) / 4096.0f;
	out[1] = -z / 4.0f;
	out[2] = y / 4096.0f;
}

void FX_SetXY(int handle, int x, int y, int z)
{
	const int channel = get_channel(handle);

	if (channel >= 0)
	{
		channels[channel].positioned = true;
		channels[channel].x = x;
		channels[channel].y = y;
		channels[channel].z = z;
	}
}

void FX_SetPosition(int handle, int x, int y, int z)
{
	const int channel = get_channel(handle);
	ALfloat position[3];

	if (channel < 0)
	{
		return;
	}

	channels[channel].panned = false;

	convert(position, x, y, z);
	alSourcei(sources[channel][0], AL_SOURCE_RELATIVE, AL_FALSE);
	alSourcefv(sources[channel][0], AL_POSITION, position);
	alSourcef(sources[channel][0], AL_ROLLOFF_FACTOR, 1.0f);
	alSourcef(sources[channel][0], AL_GAIN, master_gain);
	alSourcef(sources[channel][1], AL_GAIN, 0.0f);
}

void FX_SetRadius(int handle, float radius)
{
	const int channel = get_channel(handle);

	if (channel >= 0)
	{
		set_radius(channel, radius);
	}
}

void FX_SetListener(int x, int y, int z, int angle)
{
	const float radians = angle * (2.0f * SDL_PI_F / FINEANGLES);
	const float forward_x = SDL_cosf(radians);
	const ALfloat orientation[] = { reverse_stereo ? -forward_x : forward_x,
									0.0f,
									-SDL_sinf(radians),
									0.0f,
									1.0f,
									0.0f };
	ALfloat position[3];

	convert(position, x, y, z);
	alListenerfv(AL_POSITION, position);
	alListenerfv(AL_ORIENTATION, orientation);
}

int FX_SetPitch(int handle, int pitchoffset)
{
	const int channel = get_channel(handle);

	if (channel < 0)
	{
		return FX_Error;
	}

	alSourcef(sources[channel][0], AL_PITCH, pitch_step(pitchoffset));
	alSourcef(sources[channel][1], AL_PITCH, pitch_step(pitchoffset));

	return FX_Ok;
}

int FX_Pan3D(int handle, int angle, int distance)
{
	const int channel = get_channel(handle);

	if (channel < 0)
	{
		return FX_Error;
	}

	pan_3d(channel, angle, distance);

	return FX_Ok;
}

int FX_SetPan(int handle, int vol, int left, int right)
{
	const int channel = get_channel(handle);

	if (channel < 0)
	{
		return FX_Error;
	}

	set_pan(channel, left / 255.0f, right / 255.0f);

	return FX_Ok;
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
	for (int i = 0; i < MAX_CHANNELS; i++)
	{
		if (!channel_active(i))
		{
			stop_channel(i);
		}
		else if (channels[i].positioned)
		{
			SD_PanRTP(make_handle(i), channels[i].x, channels[i].y,
					  channels[i].z);
		}
	}

	return FX_Ok;
}
