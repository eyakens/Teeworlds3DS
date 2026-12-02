#include <3ds.h>
#include <string.h>
#include <stdio.h>
#include <base/system.h>
#include "compat/SDL.h"

static bool s_Ndsp, s_Open;
static bool s_MemoryTest;
static volatile bool s_Stop, s_Pause = true;
static Thread s_Thread;
static SDL_AudioSpec s_Spec;
static ndspWaveBuf s_aBuffers[3];
static LightEvent s_Event;
static const char *s_pError = "no error";

static void AudioWake(void *) { LightEvent_Signal(&s_Event); }

static void AudioThread(void *)
{
	while(!s_Stop)
	{
		if(!s_Pause)
		{
			for(int i = 0; i < 3; i++)
			{
				ndspWaveBuf &Buffer = s_aBuffers[i];
				if(Buffer.status == NDSP_WBUF_FREE || Buffer.status == NDSP_WBUF_DONE)
				{
					s_Spec.callback(s_Spec.userdata, (Uint8 *)Buffer.data_pcm16, s_Spec.samples*4);
					DSP_FlushDataCache(Buffer.data_pcm16, s_Spec.samples*4);
					ndspChnWaveBufAdd(0, &Buffer);
				}
			}
		}
		LightEvent_WaitTimeout(&s_Event, 10000000);
	}
}

int SDL_Init(uint32_t Flags) { return Flags ? SDL_InitSubSystem(Flags) : 0; }
int SDL_InitSubSystem(uint32_t Flags)
{
	if(!(Flags & SDL_INIT_AUDIO) || s_Ndsp || s_MemoryTest) return 0;
	// Developer-only: exercise the original sound decoding/RAM usage without
	// proprietary DSP firmware in the emulator. No audio-output coverage claimed.
	FILE *pFlag=fopen("audio-memory-test","rb");
	if(pFlag)
	{
		fclose(pFlag);s_MemoryTest=true;
		dbg_msg("3ds/audio","developer audio-memory-test: decode samples, no DSP output");return 0;
	}
	if(R_FAILED(ndspInit()))
	{
		s_pError = "ndspInit failed; install DSP firmware (dspfirm.cdc)";
		return -1;
	}
	s_Ndsp = true;
	return 0;
}
const char *SDL_GetError() { return s_pError; }

int SDL_OpenAudio(SDL_AudioSpec *pDesired, SDL_AudioSpec *pObtained)
{
	if((!s_Ndsp && !s_MemoryTest) || s_Open || pDesired->format != AUDIO_S16 || pDesired->channels != 2 || pDesired->freq <= 0)
	{
		s_pError = "unsupported audio format or audio unavailable";
		return -1;
	}
	s_Spec = *pDesired;
	s_Stop = false;
	s_Pause = true;
	memset(s_aBuffers, 0, sizeof(s_aBuffers));
	for(int i = 0; i < 3; i++)
	{
		s_aBuffers[i].data_vaddr = linearAlloc(s_Spec.samples*4);
		if(!s_aBuffers[i].data_vaddr)
		{
			for(int j = 0; j < i; j++) linearFree((void *)s_aBuffers[j].data_vaddr);
			s_pError = "audio buffer allocation failed";
			return -1;
		}
		s_aBuffers[i].nsamples = s_Spec.samples;
	}
	if(s_MemoryTest)
	{
		s_Open=true;if(pObtained) *pObtained=s_Spec;return 0;
	}
	ndspChnReset(0);
	ndspChnSetInterp(0, NDSP_INTERP_LINEAR);
	ndspChnSetRate(0, s_Spec.freq);
	ndspChnSetFormat(0, NDSP_FORMAT_STEREO_PCM16);
	LightEvent_Init(&s_Event, RESET_ONESHOT);
	ndspSetCallback(AudioWake, NULL);
	s_Thread = threadCreate(AudioThread, NULL, 32*1024, 0x2f, -2, false);
	if(!s_Thread)
	{
		ndspSetCallback(NULL, NULL);
		for(int i = 0; i < 3; i++) linearFree((void *)s_aBuffers[i].data_vaddr);
		s_pError = "audio thread creation failed";
		return -1;
	}
	s_Open = true;
	if(pObtained) *pObtained = s_Spec;
	return 0;
}
void SDL_PauseAudio(int Pause)
{
	s_Pause = Pause != 0;
	if(s_MemoryTest) return;
	if(s_Open) ndspChnSetPaused(0, s_Pause);
	LightEvent_Signal(&s_Event);
}
void SDL_CloseAudio()
{
	if(!s_Open) return;
	if(s_MemoryTest)
	{
		for(int i=0;i<3;i++) linearFree((void *)s_aBuffers[i].data_vaddr);
		s_Open=false;return;
	}
	s_Stop = true;
	LightEvent_Signal(&s_Event);
	threadJoin(s_Thread, U64_MAX);
	threadFree(s_Thread);
	ndspSetCallback(NULL, NULL);
	ndspChnWaveBufClear(0);
	for(int i = 0; i < 3; i++) linearFree((void *)s_aBuffers[i].data_vaddr);
	s_Open = false;
}
void SDL_QuitSubSystem(uint32_t Flags)
{
	if((Flags & SDL_INIT_AUDIO) && s_MemoryTest)
	{
		SDL_CloseAudio();s_MemoryTest=false;return;
	}
	if((Flags & SDL_INIT_AUDIO) && s_Ndsp)
	{
		SDL_CloseAudio();
		ndspExit();
		s_Ndsp = false;
	}
}
void SDL_Quit() { SDL_QuitSubSystem(SDL_INIT_AUDIO); }
