#include <3ds.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <atomic>
#include <base/system.h>
#include "platform.h"
#include "cpu_policy.h"

// Keep Old 3DS memory/ISA support; request faster CPU only on detected New models.
// No extra cores or extended-memory mode are requested.
extern "C" { u32 __stacksize__ = 512*1024; }
static bool s_Running = true;
static void *s_pSocBuffer;
static void (*s_pNetworkCallback)(void *);
static void *s_pNetworkUser;
static u64 s_LastNetworkPoll;
static std::atomic<bool> s_ConsoleManaged{false};
static Result s_ModelResult=-1;
static bool s_NewModel=false,s_NewCpuReference=false,s_SpeedupRequested=false;

static void ConfigureNativeCpu()
{
	s_ModelResult=APT_CheckNew3DS(&s_NewModel);
	FILE *pReference=fopen("new-cpu-reference","rb");
	s_NewCpuReference=pReference!=nullptr;if(pReference) fclose(pReference);
	s_SpeedupRequested=NativeNewCpuSpeedupAllowed(R_SUCCEEDED(s_ModelResult),s_NewModel,s_NewCpuReference);
	// The official libctru API also retains this setting across APT resume.
	// Never request New-only hardware features on Old/failed detection.
	if(R_SUCCEEDED(s_ModelResult) && s_NewModel)
		osSetSpeedupEnable(s_SpeedupRequested);
}
void NativeCpuReport()
{
	// osSetSpeedupEnable returns void: this is a request, not a clock readback.
	dbg_msg("3ds/cpu","model-check=%08lx new=%d speedup-requested=%d reference=%d clock-readback=unavailable",
		(unsigned long)s_ModelResult,s_NewModel,s_SpeedupRequested,s_NewCpuReference);
}
bool NativeNewCpuSpeedupRequested() { return s_SpeedupRequested; }

void NativeConsoleManaged(bool Managed) { s_ConsoleManaged.store(Managed,std::memory_order_relaxed); }
extern "C" int tw_3ds_stdout_enabled() { return !s_ConsoleManaged.load(std::memory_order_relaxed); }

void NativeNetworkSetCallback(void (*pCallback)(void *),void *pUser)
{
	s_pNetworkCallback=pCallback;s_pNetworkUser=pUser;
}
void NativeNetworkPoll()
{
	u64 Now=svcGetSystemTick();
	if(s_pNetworkCallback && Now-s_LastNetworkPoll>SYSCLOCK_ARM11/20)
	{
		s_LastNetworkPoll=Now;
		s_pNetworkCallback(s_pNetworkUser);
	}
}

bool NativeAppRunning()
{
	s_Running = s_Running && aptMainLoop();
	return s_Running;
}

void NativeStatus(const char *pText)
{
	if(!tw_3ds_stdout_enabled()) return;
	printf("%s\n", pText);
	fflush(stdout);
}

int TeeworldsMain(int argc, const char **argv);
#include "native_log.h"

static int Fail(const char *pMessage, Result Error)
{
	printf("%s\nError: %08lX\nSTART: exit\n", pMessage, (unsigned long)Error);
	fflush(stdout);
	GSPGPU_FlushDataCache(gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,NULL,NULL),320*240*sizeof(u16));
	while(aptMainLoop())
	{
		hidScanInput();
		if(hidKeysDown() & KEY_START) break;
		gspWaitForVBlank();
	}
	return 1;
}

int main(int argc, char **argv)
{
	gfxInitDefault();
	consoleInit(GFX_BOTTOM, NULL);
	NativeStatus("Teeworlds 0.7.5 / 3DS\nExperimental native port");
	if(!NativeSelfTest())
	{
		int Ret=Fail("Native self-test failed. Do not connect.",0);
		gfxExit();
		return Ret;
	}
	mkdir("/3ds", 0755);
	mkdir("/3ds/teeworlds", 0755);
	if(chdir("/3ds/teeworlds") != 0)
	{
		int Ret = Fail("Cannot access SD save folder\n/3ds/teeworlds.", 0);
		gfxExit();
		return Ret;
	}
	Result AssetsResult=NativeAssetsInit();
	if(R_FAILED(AssetsResult))
	{
		int Ret=Fail("Game resources unavailable.\nUse the complete SD package or\nthe standalone CIA with RomFS.",AssetsResult);
		NativeAssetsShutdown();
		gfxExit();
		return Ret;
	}
	ConfigureNativeCpu();
	Result PsResult = psInit();
	if(R_FAILED(PsResult))
	{
		int Ret = Fail("Cannot initialize secure random (PS).", PsResult);
		NativeAssetsShutdown();
		gfxExit();
		return Ret;
	}
	s_pSocBuffer = memalign(0x1000, 1024*1024);
	Result SocResult = s_pSocBuffer ? socInit((u32 *)s_pSocBuffer, 1024*1024) : -1;
	if(R_FAILED(SocResult))
	{
		int Ret = Fail("Cannot initialize Wi-Fi sockets.", SocResult);
		free(s_pSocBuffer);
		psExit();
		NativeAssetsShutdown();
		gfxExit();
		return Ret;
	}
	const char *aDefaultArgs[] = {"/3ds/teeworlds/teeworlds.3dsx"};
	int Ret = TeeworldsMain(argc > 0 ? argc : 1, argc > 0 ? (const char **)argv : aDefaultArgs);
	if(!NativeLogShutdown())
	{
		NativeConsoleManaged(false);
		Fail("Diagnostic SD log write failed.\nLog incomplete; check the SD card.",0);
		if(!Ret) Ret=1;
	}
	socExit();
	free(s_pSocBuffer);
	psExit();
	NativeAssetsShutdown();
	gfxExit();
	return Ret;
}
