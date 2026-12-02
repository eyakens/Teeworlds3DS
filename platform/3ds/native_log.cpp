#include "native_log.h"
#include "log_queue.h"
#include "platform.h"
#include <3ds.h>
#include <stdio.h>
#include <string.h>
extern "C" int tw_3ds_stdout_enabled();

namespace
{
enum { CAPACITY=64*1024, BATCH=16*1024 };
CNativeLogQueue<CAPACITY> s_Queue;
LightLock s_Lock,s_Producer;
LightEvent s_Data;
Thread s_Thread=nullptr;
IOHANDLE s_Handle=nullptr;
bool s_Ready=false,s_Stop=false,s_Registered=false,s_Shutdown=false,s_ShutdownGood=true;
long long s_TestHoldUntil=0; // Set only by the developer-only async-log-test.
CNativeLogStats s_Stats;

void Worker(void *)
{
	unsigned char aBatch[BATCH];
	for(;;)
	{
		LightLock_Lock(&s_Lock);
		if(s_TestHoldUntil && time_get()<s_TestHoldUntil)
		{
			LightLock_Unlock(&s_Lock);svcSleepThread(1000000);continue;
		}
		s_TestHoldUntil=0;
		unsigned Count=s_Queue.Read(aBatch,BATCH);
		bool Stop=s_Stop,Error=s_Stats.m_Error;
		LightLock_Unlock(&s_Lock);
		if(Error || (!Count && Stop)) break;
		if(!Count) { LightEvent_Wait(&s_Data);continue; }
		long long Began=time_get();bool Flushed=false;
		// Unlike io_flush (which discards fflush's return code), detect errors.
		bool Good=NativeLogWriteBatch(aBatch,Count,
			[](const void *p,unsigned Size) { return io_write(s_Handle,p,Size); },
			[&]() { Flushed=true;return fflush((FILE *)s_Handle)==0; });
		LightLock_Lock(&s_Lock);
		if(Good) s_Stats.m_Written+=Count;
		if(Flushed) s_Stats.m_Flushes++;
		s_Stats.m_WriteTicks+=time_get()-Began;
		if(!Good) s_Stats.m_Error=true;
		LightLock_Unlock(&s_Lock);
		if(!Good) break;
		// Coalesce bursts, but keep native log observers responsive (<100ms
		// absent SD stalls). Shutdown bypasses this delay on its next iteration.
		LightLock_Lock(&s_Lock);Stop=s_Stop;LightLock_Unlock(&s_Lock);
		if(!Stop) svcSleepThread(50000000);
	}
}
void Log(const char *pLine)
{
	unsigned Length=(unsigned)strlen(pLine);
	// dbg_msg's complete buffer is 4096 bytes, so every line fits atomically.
	LightLock_Lock(&s_Producer);
	long long Blocked=0;
	for(;;)
	{
		LightLock_Lock(&s_Lock);
		if(s_Stop || s_Stats.m_Error || Length+1>CAPACITY)
		{
			if(Blocked) s_Stats.m_BackpressureTicks+=time_get()-Blocked;
			s_Stats.m_LostLines++;LightLock_Unlock(&s_Lock);break;
		}
		if(s_Queue.Available()>=Length+1)
		{
			s_Queue.Write(pLine,Length);s_Queue.Write("\n",1);
			s_Stats.m_Accepted+=Length+1;
			if(s_Queue.m_Size>s_Stats.m_HighWater) s_Stats.m_HighWater=s_Queue.m_Size;
			if(Blocked) s_Stats.m_BackpressureTicks+=time_get()-Blocked;
			LightLock_Unlock(&s_Lock);LightEvent_Signal(&s_Data);break;
		}
		LightLock_Unlock(&s_Lock);
		if(!Blocked) Blocked=time_get();
		// Never drop on overflow and never poll networking from a logger
		// callback: that could recursively log while holding s_Producer.
		svcSleepThread(1000000);
	}
	LightLock_Unlock(&s_Producer);
}
struct CTestProducer
{
	char m_Id;
	static void Run(void *pUser)
	{
		char Id=((CTestProducer *)pUser)->m_Id;
		for(int i=0;i<80;i++) dbg_msg("3ds/log-test","writer=%c sequence=%04d",Id,i);
	}
};
}

int NativeLogAttach(IOHANDLE Handle)
{
	if(!Handle || s_Ready) return 0;
	FILE *pReference=fopen("sync-log-reference","rb");
	if(pReference) { fclose(pReference);return 0; }
	LightLock_Init(&s_Lock);LightLock_Init(&s_Producer);
	LightEvent_Init(&s_Data,RESET_ONESHOT);
	s_Handle=Handle;s_Stop=false;s_Queue.m_Read=s_Queue.m_Write=s_Queue.m_Size=0;s_Stats={};
	s_Thread=threadCreate(Worker,nullptr,32*1024,0x3f,-1,false);
	if(!s_Thread) { s_Handle=nullptr;return 0; }
	s_Ready=true;s_Stats.m_Async=true;
	if(!s_Registered) { dbg_logger(Log);s_Registered=true; }
	return 1;
}
void NativeLogGetStats(CNativeLogStats *pStats)
{
	if(!s_Ready) { *pStats={};return; }
	LightLock_Lock(&s_Lock);*pStats=s_Stats;
	unsigned long long Outstanding=s_Stats.m_Accepted-s_Stats.m_Written;
	pStats->m_Pending=Outstanding>0xffffffffu?0xffffffffu:(unsigned)Outstanding;
	LightLock_Unlock(&s_Lock);
}
int NativeLogShutdown(void)
{
	if(!s_Ready) return 1;
	if(s_Shutdown) return s_ShutdownGood?1:0;
	LightLock_Lock(&s_Producer);
	LightLock_Lock(&s_Lock);s_Stop=true;LightLock_Unlock(&s_Lock);
	LightLock_Unlock(&s_Producer);
	LightEvent_Signal(&s_Data);
	threadJoin(s_Thread,U64_MAX);threadFree(s_Thread);s_Thread=nullptr;
	bool Good=!s_Stats.m_Error && s_Stats.m_Accepted==s_Stats.m_Written && !s_Stats.m_LostLines;
	// Worker is joined: ownership has transferred to this thread. This footer
	// makes orderly draining auditable; it is not part of queued payload totals.
	if(fprintf((FILE *)s_Handle,"[native-log]: shutdown drained=%d accepted=%llu written=%llu lost=%u flushes=%llu\n",
		Good,s_Stats.m_Accepted,s_Stats.m_Written,s_Stats.m_LostLines,s_Stats.m_Flushes)<0 || fflush((FILE *)s_Handle)!=0) Good=false;
	if(io_close(s_Handle)!=0) Good=false;
	s_Handle=nullptr;
	s_Shutdown=true;s_ShutdownGood=Good;
	// Callback remains registered until process exit. Keep the initialized
	// locks/state alive; late messages are rejected, never sent to a closed FILE.
	return Good?1:0;
}
int NativeLogBarrier(unsigned TimeoutMs)
{
	if(!s_Ready) return 1;
	LightLock_Lock(&s_Lock);unsigned long long Target=s_Stats.m_Accepted;LightLock_Unlock(&s_Lock);
	long long Deadline=time_get()+(long long)TimeoutMs*time_freq()/1000;
	for(;;)
	{
		LightLock_Lock(&s_Lock);
		bool Done=s_Stats.m_Written>=Target,Error=s_Stats.m_Error;
		LightLock_Unlock(&s_Lock);
		if(Error) return 0;
		if(Done) return 1;
		if(time_get()>=Deadline) return 0;
		svcSleepThread(1000000);
	}
}
bool NativeLogDiagnostics()
{
	FILE *pFlag=fopen("async-log-test","rb");if(!pFlag) return false;fclose(pFlag);
	// The bootstrap console otherwise makes this flood too slow to fill the
	// queue. Production gameplay already suppresses that debug stdout sink.
	bool HadStdout=tw_3ds_stdout_enabled()!=0;
	NativeConsoleManaged(true);
	if(s_Ready)
	{
		LightLock_Lock(&s_Lock);s_TestHoldUntil=time_get()+time_freq()*2;LightLock_Unlock(&s_Lock);
	}
	char aText[260];memset(aText,'q',sizeof(aText)-1);aText[sizeof(aText)-1]=0;
	for(int i=0;i<600;i++) dbg_msg("3ds/log-test","sequence=%04d payload=%s",i,aText);
	dbg_msg("3ds/log-test","utf8=Привет quotes=\"text\" percent=100%%");
	CTestProducer A={'A'},B={'B'};
	Thread First=threadCreate(CTestProducer::Run,&A,16*1024,0x30,-1,false);
	Thread Second=threadCreate(CTestProducer::Run,&B,16*1024,0x30,-1,false);
	if(First) { threadJoin(First,U64_MAX);threadFree(First); }
	if(Second) { threadJoin(Second,U64_MAX);threadFree(Second); }
	bool Good=First && Second && NativeLogBarrier(15000)!=0;
	CNativeLogStats Stats;NativeLogGetStats(&Stats);
	Good=Good && (!Stats.m_Async || (!Stats.m_Error && !Stats.m_LostLines && Stats.m_Accepted==Stats.m_Written &&
		Stats.m_HighWater>=CAPACITY-1024 && Stats.m_BackpressureTicks>0));
	FILE *p=fopen("user/async-log-results.txt","w");
	if(!p) { NativeConsoleManaged(!HadStdout);return true; }
	fprintf(p,"%s ordered-log-barrier async=%d accepted=%llu written=%llu pending=%u high-water=%u lost-lines=%u backpressure-ms=%.3f flushes=%llu\nDONE failures=%d\n",
		Good?"PASS":"FAIL",Stats.m_Async,Stats.m_Accepted,Stats.m_Written,Stats.m_Pending,Stats.m_HighWater,Stats.m_LostLines,
		Stats.m_BackpressureTicks*1000.0/time_freq(),Stats.m_Flushes,Good?0:1);
	fclose(p);
	dbg_msg("3ds/log-test","shutdown-tail=queued-without-explicit-barrier");
	NativeConsoleManaged(!HadStdout);
	return true;
}
