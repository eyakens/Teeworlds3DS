#ifndef TEEWORLDS_3DS_TIMING_STATS_H
#define TEEWORLDS_3DS_TIMING_STATS_H
#include <string.h>
struct CNativeTimingStats
{
	unsigned m_Count=0,m_aBins[16]={};
	double m_Total=0,m_Max=0;
	void Reset() { m_Count=0;m_Total=m_Max=0;memset(m_aBins,0,sizeof(m_aBins)); }
	static double Bound(unsigned i)
	{
		static const double aBounds[]={.25,.5,1,2,4,8,12,16,20,25,33.34,50,75,100,250};
		return i<15?aBounds[i]:-1;
	}
	void Add(double Ms)
	{
		if(!(Ms>=0)) return;
		m_Count++;m_Total+=Ms;if(Ms>m_Max) m_Max=Ms;
		unsigned Bin=0;while(Bin<15 && Ms>Bound(Bin)) Bin++;m_aBins[Bin]++;
	}
	double Mean() const { return m_Count?m_Total/m_Count:0; }
	// Histogram upper bound, NOT an exact quantile; -1 means >250ms/no sample.
	double PercentileUpper(unsigned Percent) const
	{
		if(!m_Count || !Percent || Percent>100) return -1;
		unsigned Rank=(m_Count*Percent+99)/100,Seen=0;
		for(unsigned i=0;i<16;i++) { Seen+=m_aBins[i];if(Seen>=Rank) return Bound(i); }
		return -1;
	}
};
#endif
