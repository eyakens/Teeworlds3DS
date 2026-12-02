// Deliberately limited SDL audio API adapter. Graphics and input are native,
// not SDL emulation. This keeps the upstream sound mixer and WV decoder intact.
#ifndef TEEWORLDS_3DS_SDL_AUDIO_H
#define TEEWORLDS_3DS_SDL_AUDIO_H
#include <stdint.h>
typedef uint8_t Uint8;
typedef uint16_t Uint16;
enum { SDL_INIT_AUDIO = 0x10, AUDIO_S16 = 0x8010 };
struct SDL_AudioSpec
{
	int freq;
	Uint16 format;
	Uint8 channels;
	Uint8 silence;
	Uint16 samples;
	Uint16 padding;
	uint32_t size;
	void (*callback)(void *, Uint8 *, int);
	void *userdata;
};
int SDL_Init(uint32_t Flags);
int SDL_InitSubSystem(uint32_t Flags);
void SDL_Quit();
void SDL_QuitSubSystem(uint32_t Flags);
const char *SDL_GetError();
int SDL_OpenAudio(SDL_AudioSpec *pDesired, SDL_AudioSpec *pObtained);
void SDL_PauseAudio(int Pause);
void SDL_CloseAudio();
#endif
