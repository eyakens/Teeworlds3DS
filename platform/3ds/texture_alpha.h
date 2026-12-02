#ifndef TEEWORLDS_3DS_TEXTURE_ALPHA_H
#define TEEWORLDS_3DS_TEXTURE_ALPHA_H

struct CTextureAlpha
{
	unsigned char m_Min,m_Max;
	void Unknown() { m_Min=0;m_Max=255; }
	void Begin(int Channels) { m_Min=255;m_Max=Channels==3?255:0; }
	void AddRow(const unsigned char *pPixels,int Width,int Channels)
	{
		if(Channels!=4 || (m_Min==0 && m_Max==255)) return;
		for(int x=0;x<Width;x++)
		{
			unsigned char A=pPixels[x*4+3];
			if(A<m_Min) m_Min=A;
			if(A>m_Max) m_Max=A;
		}
	}
	bool Empty() const { return m_Max==0; }
	bool Opaque() const { return m_Min==255; }
};
#endif
