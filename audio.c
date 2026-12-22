#include <raylib.h>
#include "audio.h"

#define NUM_SOUNDS 64
#define NUM_MUSIC 5    /* mus0, mus10, ... mus40 */
#define NUM_VOICES 4   /* how many times one effect can overlap itself */

/* voice[0] owns the sample data, the others are aliases of it */
static Sound voices[NUM_SOUNDS][NUM_VOICES];
static int next_voice[NUM_SOUNDS];
static Music music[NUM_MUSIC];

static int ready, paused;
static int playing = -1;                  /* index into music[] */
static int pending = -1, pending_fade_ms; /* starts after the current fade out */
static float volume = 1.0f;
static float fade_step;                   /* volume change per ms, <0 is fading out */

void Audio_Init(void) {
	SetTraceLogLevel(LOG_WARNING);
	InitAudioDevice();
	ready = IsAudioDeviceReady();
	/* the game only refills the stream at 30fps, so use a roomy buffer */
	SetAudioStreamBufferSizeDefault(4096);
}

void Audio_LoadSound(int id, const char* path) {
	if (!ready || id < 0 || id >= NUM_SOUNDS) return;
	voices[id][0] = LoadSound(path);
	if (!voices[id][0].frameCount) return;
	for (int i = 1; i < NUM_VOICES; i++) voices[id][i] = LoadSoundAlias(voices[id][0]);
}

void Audio_LoadMusic(int id, const char* path) {
	if (!ready || id < 0 || id/10 >= NUM_MUSIC) return;
	music[id/10] = LoadMusicStream(path);
	music[id/10].looping = true;
}

void Audio_PlaySound(int id) {
	if (!ready || id < 0 || id >= NUM_SOUNDS || !voices[id][0].frameCount) return;
	int v = next_voice[id];
	for (int i = 0; i < NUM_VOICES; i++) {
		if (!IsSoundPlaying(voices[id][i])) { v = i; break; }
	}
	PlaySound(voices[id][v]);
	next_voice[id] = (v + 1) % NUM_VOICES;
}

static void halt_music(void) {
	if (playing >= 0) {
		/* some raylib versions ignore Stop on a paused stream */
		ResumeMusicStream(music[playing]);
		StopMusicStream(music[playing]);
	}
	playing = -1;
	fade_step = 0;
}

static void start_music(int track, int fade_ms) {
	halt_music();
	playing = track;
	volume = fade_ms > 0 ? 0.0f : 1.0f;
	fade_step = fade_ms > 0 ? 1.0f / fade_ms : 0.0f;
	SetMusicVolume(music[track], volume);
	PlayMusicStream(music[track]);
}

void Audio_PlayMusic(int id, int fade_ms) {
	if (!ready || id < 0 || id/10 >= NUM_MUSIC || !music[id/10].frameCount) return;
	if (playing >= 0 && fade_step < 0) { /* let the fade out finish first */
		pending = id/10;
		pending_fade_ms = fade_ms;
	} else {
		pending = -1;
		start_music(id/10, fade_ms);
	}
}

void Audio_StopMusic(int fade_ms) {
	pending = -1;
	if (playing < 0) return;
	if (fade_ms > 0) fade_step = -1.0f / fade_ms;
	else halt_music();
}

void Audio_StopAll(void) {
	if (!ready) return;
	for (int id = 0; id < NUM_SOUNDS; id++) {
		if (!voices[id][0].frameCount) continue;
		for (int i = 0; i < NUM_VOICES; i++) {
			ResumeSound(voices[id][i]);
			StopSound(voices[id][i]);
		}
	}
	pending = -1;
	halt_music();
	paused = 0;
}

void Audio_SetPaused(int p) {
	if (!ready) return;
	paused = p;
	for (int id = 0; id < NUM_SOUNDS; id++) {
		if (!voices[id][0].frameCount) continue;
		for (int i = 0; i < NUM_VOICES; i++) {
			if (p) PauseSound(voices[id][i]);
			else ResumeSound(voices[id][i]);
		}
	}
	if (playing >= 0) {
		if (p) PauseMusicStream(music[playing]);
		else ResumeMusicStream(music[playing]);
	}
}

void Audio_Update(int elapsed_ms) {
	if (!ready || paused || playing < 0) return;
	if (fade_step != 0) {
		volume += fade_step * elapsed_ms;
		if (volume >= 1.0f) {
			volume = 1.0f;
			fade_step = 0;
		} else if (volume <= 0.0f) {
			halt_music();
			if (pending >= 0) start_music(pending, pending_fade_ms);
			pending = -1;
			return;
		}
		SetMusicVolume(music[playing], volume);
	}
	UpdateMusicStream(music[playing]);
}

void Audio_Close(void) {
	if (!ready) return;
	Audio_StopAll();
	for (int id = 0; id < NUM_SOUNDS; id++) {
		if (!voices[id][0].frameCount) continue;
		for (int i = 1; i < NUM_VOICES; i++) UnloadSoundAlias(voices[id][i]);
		UnloadSound(voices[id][0]);
	}
	for (int i = 0; i < NUM_MUSIC; i++) {
		if (music[i].frameCount) UnloadMusicStream(music[i]);
	}
	CloseAudioDevice();
	ready = 0;
}
