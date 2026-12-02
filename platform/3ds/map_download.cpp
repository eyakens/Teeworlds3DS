#include "map_download.h"
#include "platform.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

namespace { const unsigned CAPACITY=256*1024, BATCH=32*1024; }
CNativeMapDownload::CNativeMapDownload() : m_Thread(0),m_pFile(0),m_pBuffer(0)
{
	LightLock_Init(&m_Lock);
}
CNativeMapDownload::~CNativeMapDownload() { Finish(true); }
bool CNativeMapDownload::Start(FILE *pFile,unsigned Total)
{
	if(Active() || !pFile || !Total) return false;
	m_pBuffer=(unsigned char *)malloc(CAPACITY);
	if(!m_pBuffer) return false;
	m_pFile=pFile;m_Read=m_Write=m_Queued=m_Written=m_Accepted=0;m_Total=Total;
	m_Stop=m_Cancel=m_Error=m_Done=false;
	// The worker makes no filesystem path calls (libctru uses shared path scratch).
	m_Thread=threadCreate(Worker,this,32*1024,0x30,-1,false);
	if(!m_Thread) { free(m_pBuffer);m_pBuffer=0;m_pFile=0;return false; }
	return true;
}
void CNativeMapDownload::Worker(void *pUser)
{
	CNativeMapDownload *p=(CNativeMapDownload *)pUser;
	// Allocate the final file extent once, instead of extending on every FAT
	// cluster boundary. Failure is not ignored: this can also report a full SD.
	bool Error=ftruncate(fileno(p->m_pFile),p->m_Total)!=0;
	for(;!Error;)
	{
		LightLock_Lock(&p->m_Lock);
		bool Cancel=p->m_Cancel,Stop=p->m_Stop;
		unsigned Count=p->m_Queued;
		if(Count>BATCH) Count=BATCH;
		if(Count>CAPACITY-p->m_Read) Count=CAPACITY-p->m_Read;
		const unsigned char *pData=p->m_pBuffer+p->m_Read;
		LightLock_Unlock(&p->m_Lock);
		if(Cancel || (!Count && Stop)) break;
		if(!Count || (Count<BATCH && !Stop)) { svcSleepThread(1000000);continue; }
		// Bytes remain owned by the consumer until fwrite has returned. The
		// producer cannot overwrite an in-flight batch, even when SD blocks.
		unsigned Written=fwrite(pData,1,Count,p->m_pFile);
		LightLock_Lock(&p->m_Lock);
		p->m_Read=(p->m_Read+Written)%CAPACITY;p->m_Queued-=Written;p->m_Written+=Written;
		LightLock_Unlock(&p->m_Lock);
		if(Written!=Count) Error=true;
	}
	if(fclose(p->m_pFile)!=0) Error=true;
	LightLock_Lock(&p->m_Lock);
	p->m_Error=Error;p->m_Done=true;
	LightLock_Unlock(&p->m_Lock);
}
bool CNativeMapDownload::Write(const void *pData,unsigned Size)
{
	if(!Active()) return false;
	if(Size>m_Total-m_Accepted) return false;
	m_Accepted+=Size;
	const unsigned char *pBytes=(const unsigned char *)pData;
	while(Size)
	{
		LightLock_Lock(&m_Lock);
		if(m_Error || m_Done || m_Stop) { LightLock_Unlock(&m_Lock);return false; }
		unsigned Count=CAPACITY-m_Queued;
		if(Count>Size) Count=Size;
		if(Count>CAPACITY-m_Write) Count=CAPACITY-m_Write;
		if(Count)
		{
			memcpy(m_pBuffer+m_Write,pBytes,Count);
			m_Write=(m_Write+Count)%CAPACITY;m_Queued+=Count;
		}
		LightLock_Unlock(&m_Lock);
		pBytes+=Count;Size-=Count;
		if(!Count) { NativeNetworkPoll();svcSleepThread(1000000); }
	}
	return true;
}
bool CNativeMapDownload::Finish(bool Cancel)
{
	if(!Active()) return true;
	LightLock_Lock(&m_Lock);m_Stop=true;m_Cancel=Cancel;LightLock_Unlock(&m_Lock);
	for(;;)
	{
		LightLock_Lock(&m_Lock);bool Done=m_Done;LightLock_Unlock(&m_Lock);
		if(Done) break;
		NativeNetworkPoll();svcSleepThread(1000000);
	}
	threadJoin(m_Thread,U64_MAX);threadFree(m_Thread);m_Thread=0;
	bool Good=!m_Error && (Cancel || m_Written==m_Total);
	free(m_pBuffer);m_pBuffer=0;m_pFile=0;
	return Good;
}
unsigned CNativeMapDownload::Written()
{
	if(!Active()) return 0;
	LightLock_Lock(&m_Lock);unsigned Result=m_Written;LightLock_Unlock(&m_Lock);return Result;
}
