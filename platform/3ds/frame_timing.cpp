#include "platform.h"
#include <base/system.h>
#include <stdio.h>
#include "timing_stats.h"
#include "native_log.h"

namespace
{
bool s_Active=false;
long long s_Hid=0,s_Submitted=0,s_Wait=0,s_LastReport=0;
unsigned s_Loops=0,s_Rendered=0,s_Over100=0,s_Over1000=0;
double s_ReportMs=0,s_MaxSample=0;
bool s_Checked=false,s_HitchTest=false,s_HitchPassed=false,s_TestReported=false;
struct CWorst { double loop,input,update,limit,render,swap,wait,other;int state; } s_Worst={};
enum { PHASES=8, STATES=6 };
long long s_Stages[NATIVE_STAGE_COUNT]={};
struct CStateStats { CNativeTimingStats m_aPhases[PHASES],m_aStages[NATIVE_STAGE_COUNT]; } s_aStats[STATES];
const char *s_apPhases[]={"loop","input","update","limit","render","swap","wait","other"};
const char *s_apStages[]={"game-input","snapshots","prediction","network","master","browser","vblank","queue-wait","vertex-flush","submit","diagnostics","cpu-record","replay"};
double Milliseconds(long long Begin,long long End) { return Begin && End>=Begin?(End-Begin)*1000.0/time_freq():0; }
}

void NativeFrameTimingBegin()
{
	s_Active=true;s_Hid=s_Submitted=s_Wait=0;
	for(auto &Ticks:s_Stages) Ticks=0;
	if(!s_Checked)
	{
		s_Checked=true;FILE *p=fopen("frame-hitch-test","rb");s_HitchTest=p!=NULL;
		if(p) { fclose(p);thread_sleep(250); }
	}
}
void NativeFrameHidSampled(long long Tick) { if(s_Active) s_Hid=Tick; }
void NativeFrameGpuWait(long long Begin,long long End) { if(s_Active && End>=Begin) s_Wait+=End-Begin; }
void NativeFrameSubmitted(long long Tick) { if(s_Active) s_Submitted=Tick; }
long long NativeFrameStageBegin() { return s_Active?time_get():0; }
void NativeFrameStageEnd(ENativeFrameStage Stage,long long Begin)
{
	if(s_Active && Begin && Stage>=0 && Stage<NATIVE_STAGE_COUNT)
	{
		long long End=time_get();if(End>=Begin) s_Stages[Stage]+=End-Begin;
	}
}
void NativeFrameTimingEnd(const CNativeFrameTiming &F,int State)
{
	s_Active=false;
	double Loop=Milliseconds(F.m_LoopBegin,F.m_LoopEnd);
	if(State>=0 && State<STATES)
	{
		double Values[]={Loop,Milliseconds(F.m_InputBegin,F.m_InputEnd),Milliseconds(F.m_UpdateBegin,F.m_UpdateEnd),
			Milliseconds(F.m_LimitBegin,F.m_LimitEnd),Milliseconds(F.m_RenderBegin,F.m_RenderEnd),Milliseconds(F.m_SwapBegin,F.m_SwapEnd),
			s_Wait*1000.0/time_freq(),0};
		Values[7]=Loop-Values[1]-Values[2]-Values[3]-Values[4]-Values[5];
		for(int i=0;i<PHASES;i++) s_aStats[State].m_aPhases[i].Add(Values[i]<0?0:Values[i]);
		for(int i=0;i<NATIVE_STAGE_COUNT;i++) s_aStats[State].m_aStages[i].Add(s_Stages[i]*1000.0/time_freq());
	}
	if(s_HitchTest && Loop>=200) s_HitchPassed=true;
	++s_Loops;if(F.m_RenderBegin) ++s_Rendered;if(Loop>=100) ++s_Over100;if(Loop>=1000) ++s_Over1000;
	double Age=Milliseconds(s_Hid,s_Submitted);if(Age>s_MaxSample) s_MaxSample=Age;
	if(Loop>s_Worst.loop)
	{
		s_Worst={Loop,Milliseconds(F.m_InputBegin,F.m_InputEnd),Milliseconds(F.m_UpdateBegin,F.m_UpdateEnd),Milliseconds(F.m_LimitBegin,F.m_LimitEnd),Milliseconds(F.m_RenderBegin,F.m_RenderEnd),Milliseconds(F.m_SwapBegin,F.m_SwapEnd),s_Wait*1000.0/time_freq(),0,State};
		s_Worst.other=Loop-s_Worst.input-s_Worst.update-s_Worst.limit-s_Worst.render-s_Worst.swap;
	}
	if(!s_LastReport) s_LastReport=F.m_LoopBegin;
	if(F.m_LoopEnd-s_LastReport<time_freq()*5) return;
	long long Began=time_get();
	// One summary per five seconds, not one SD write per frame. GPU wait is
	// contained within render/swap, not an extra duration to add to the loop.
	dbg_msg("3ds/frame","loops=%u rendered=%u over100ms=%u over1000ms=%u worst state=%d loop=%.2f input=%.2f update=%.2f limit=%.2f render=%.2f swap=%.2f gpu_wait=%.2f other=%.2f ms sample_to_submit_max=%.2fms previous_report=%.2fms",
		s_Loops,s_Rendered,s_Over100,s_Over1000,s_Worst.state,s_Worst.loop,s_Worst.input,s_Worst.update,s_Worst.limit,s_Worst.render,s_Worst.swap,s_Worst.wait,s_Worst.other,s_MaxSample,s_ReportMs);
	for(int StateIndex=0;StateIndex<STATES;StateIndex++)
	{
		auto &Stats=s_aStats[StateIndex];if(!Stats.m_aPhases[0].m_Count) continue;
		char aSummary[3200];str_format(aSummary,sizeof(aSummary),"state=%d samples=%u ms=mean/p95-upper/max (-1=overflow>250ms)",
			StateIndex,Stats.m_aPhases[0].m_Count);
		int Used=str_length(aSummary);
		for(int i=0;i<PHASES+NATIVE_STAGE_COUNT;i++)
		{
			auto &Dist=i<PHASES?Stats.m_aPhases[i]:Stats.m_aStages[i-PHASES];
			if(Used<(int)sizeof(aSummary)-1)
			{
				str_format(aSummary+Used,sizeof(aSummary)-Used," %s=%.3f/%.2f/%.2f",
					i<PHASES?s_apPhases[i]:s_apStages[i-PHASES],Dist.Mean(),Dist.PercentileUpper(95),Dist.m_Max);
				Used=str_length(aSummary);
			}
			Dist.Reset();
		}
		CNativeLogStats Log;NativeLogGetStats(&Log);
		dbg_msg("3ds/stages","%s log-async=%d log-pending=%u log-high-water=%u log-lost=%u log-error=%d log-flushes=%llu log-backpressure-total=%.3fms log-io-total=%.3fms",
			aSummary,Log.m_Async,Log.m_Pending,Log.m_HighWater,Log.m_LostLines,Log.m_Error,Log.m_Flushes,Log.m_BackpressureTicks*1000.0/time_freq(),Log.m_WriteTicks*1000.0/time_freq());
	}
	s_ReportMs=Milliseconds(Began,time_get());s_LastReport=time_get();
	if(s_HitchTest && !s_TestReported)
	{
		FILE *p=fopen("user/frame-hitch-results.txt","w");
		if(p) { fprintf(p,"%s injected=250ms observed=%d over100ms=%u\nDONE failures=%d\n",s_HitchPassed?"PASS":"FAIL",s_HitchPassed,s_Over100,s_HitchPassed?0:1);fclose(p); }
		s_TestReported=true;
	}
	s_Loops=s_Rendered=s_Over100=s_Over1000=0;s_MaxSample=0;s_Worst={};
}
