#ifndef TEEWORLDS_3DS_NATIVE_LOG_H
#define TEEWORLDS_3DS_NATIVE_LOG_H
#include <base/system.h>
#ifdef __cplusplus
extern "C" {
#endif
// Returns zero WITHOUT taking ownership when the synchronous fallback is needed.
int NativeLogAttach(IOHANDLE Handle);
int NativeLogShutdown(void);
int NativeLogBarrier(unsigned TimeoutMs);
#ifdef __cplusplus
}
struct CNativeLogStats
{
	unsigned long long m_Accepted=0,m_Written=0,m_Flushes=0,m_BackpressureTicks=0,m_WriteTicks=0;
	unsigned m_Pending=0,m_HighWater=0,m_LostLines=0;
	bool m_Async=false,m_Error=false;
};
void NativeLogGetStats(CNativeLogStats *pStats);
bool NativeLogDiagnostics();
#endif
#endif
