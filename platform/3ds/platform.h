#ifndef TEEWORLDS_3DS_PLATFORM_H
#define TEEWORLDS_3DS_PLATFORM_H

bool NativeAppRunning();
void NativeStatus(const char *pText);
void NativeConsoleManaged(bool Managed);
void NativeSetMenuActive(bool Active);
void NativeSetMenuDialogActive(bool Active);
bool NativeMenuDialogActive();
bool NativeSelfTest();
void NativeNetworkSetCallback(void (*pCallback)(void *),void *pUser);
void NativeNetworkPoll();
void NativeCpuReport();
bool NativeNewCpuSpeedupRequested();
// Result is a signed 32-bit libctru result; no 3DS headers required here.
int NativeAssetsInit();
void NativeAssetsShutdown();
void NativeAssetsReport();
const char *NativeDefaultFontPath();
bool NativeRendererDiagnostics(class IEngineGraphics *pGraphics,class IEngineTextRender *pText);
void NativeDumpAlphaDiagnostics();
bool NativeMapDiagnostics(class IKernel *pKernel);
bool NativeTextureDiagnostics();
bool NativeGraphicsPerfReference();
struct CNativeRenderCounters
{
	unsigned long long m_Draws,m_Vertices,m_DataFlushCalls,m_DataFlushBytes,m_Uploads,m_Evictions,m_Splits,m_FastQuads,m_ClippedTriangles,m_EmptySkips,m_RgbUploads;
	unsigned long long m_Reuses,m_AllocRetries,m_DecodeTicks,m_UploadTicks,m_CacheWaitTicks;
	unsigned long long m_TexBinds,m_TexBindSkips;
};
void NativeGetRenderCounters(CNativeRenderCounters *pCounters);
float NativeRenderFps();

struct CNativeFrameTiming
{
	long long m_LoopBegin,m_InputBegin,m_InputEnd,m_UpdateBegin,m_UpdateEnd;
	long long m_LimitBegin,m_LimitEnd,m_RenderBegin,m_RenderEnd,m_SwapBegin,m_SwapEnd,m_LoopEnd;
};
void NativeFrameTimingBegin();
void NativeFrameTimingEnd(const CNativeFrameTiming &Frame,int State);
void NativeFrameHidSampled(long long Tick);
void NativeFrameGpuWait(long long Begin,long long End);
void NativeFrameSubmitted(long long Tick);
enum ENativeFrameStage
{
	NATIVE_STAGE_GAME_INPUT,NATIVE_STAGE_SNAPSHOTS,NATIVE_STAGE_PREDICTION,
	NATIVE_STAGE_NETWORK,NATIVE_STAGE_MASTER,NATIVE_STAGE_BROWSER,
	NATIVE_STAGE_VBLANK,NATIVE_STAGE_QUEUE_WAIT,NATIVE_STAGE_VERTEX_FLUSH,
	NATIVE_STAGE_SUBMIT,NATIVE_STAGE_DIAGNOSTICS,NATIVE_STAGE_CPU_RECORD,NATIVE_STAGE_REPLAY,NATIVE_STAGE_COUNT
};
// Stages are nested measurements, never additive to parent render/update.
long long NativeFrameStageBegin();
void NativeFrameStageEnd(ENativeFrameStage Stage,long long Begin);
class CNativeFrameStageScope
{
	ENativeFrameStage m_Stage;
	long long m_Begin;
public:
	explicit CNativeFrameStageScope(ENativeFrameStage Stage) : m_Stage(Stage),m_Begin(NativeFrameStageBegin()) {}
	~CNativeFrameStageScope() { NativeFrameStageEnd(m_Stage,m_Begin); }
};

#endif
