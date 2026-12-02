#ifndef NATIVE_MAP_DOWNLOAD_H
#define NATIVE_MAP_DOWNLOAD_H
extern "C" {
#include <3ds/types.h>
#include <3ds/synchronization.h>
#include <3ds/thread.h>
}
#include <stdio.h>

// One bounded producer/consumer queue. Only the worker accesses the FILE after
// Start succeeds; the main thread continues servicing reliable UDP while waiting.
class CNativeMapDownload
{
	LightLock m_Lock;
	Thread m_Thread;
	FILE *m_pFile;
	unsigned char *m_pBuffer;
	unsigned m_Read,m_Write,m_Queued,m_Total,m_Written,m_Accepted;
	bool m_Stop,m_Cancel,m_Error,m_Done;
	static void Worker(void *pUser);
public:
	CNativeMapDownload();
	~CNativeMapDownload();
	bool Start(FILE *pFile,unsigned Total); // Takes ownership only on success.
	bool Write(const void *pData,unsigned Size);
	bool Finish(bool Cancel=false);
	unsigned Written();
	bool Active() const { return m_Thread!=0; }
};
#endif
