#ifndef CCLESTE_AUDIO_H
#define CCLESTE_AUDIO_H

/* Audio backend using raylib's audio module (needs raylib 5.0 or newer).
 * Track and sound ids are the PICO-8 ids used by the game. -1 means "no music". */
void Audio_Init(void);
void Audio_LoadSound(int id, const char* path);
void Audio_LoadMusic(int id, const char* path);
void Audio_PlaySound(int id);
void Audio_PlayMusic(int id, int fade_ms); /* loops forever */
void Audio_StopMusic(int fade_ms);
void Audio_StopAll(void);
void Audio_SetPaused(int paused);
void Audio_Update(int elapsed_ms);         /* call once per frame */
void Audio_Close(void);

#endif
