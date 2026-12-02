#ifndef TEEWORLDS_3DS_LOG_QUEUE_H
#define TEEWORLDS_3DS_LOG_QUEUE_H
#include <string.h>

// Caller supplies synchronization. Reads COPY bytes before releasing capacity;
// the SD writer never retains a pointer into memory a producer can overwrite.
template<unsigned Capacity> struct CNativeLogQueue
{
	unsigned char m_aBytes[Capacity];
	unsigned m_Read=0,m_Write=0,m_Size=0;
	unsigned Available() const { return Capacity-m_Size; }
	bool Write(const void *pData,unsigned Size)
	{
		if(Size>Available()) return false;
		const unsigned char *p=(const unsigned char *)pData;
		unsigned First=Size<Capacity-m_Write?Size:Capacity-m_Write;
		memcpy(m_aBytes+m_Write,p,First);memcpy(m_aBytes,p+First,Size-First);
		m_Write=(m_Write+Size)%Capacity;m_Size+=Size;return true;
	}
	unsigned Read(void *pData,unsigned Limit)
	{
		unsigned Size=m_Size<Limit?m_Size:Limit,First=Size<Capacity-m_Read?Size:Capacity-m_Read;
		unsigned char *p=(unsigned char *)pData;
		memcpy(p,m_aBytes+m_Read,First);memcpy(p+First,m_aBytes,Size-First);
		m_Read=(m_Read+Size)%Capacity;m_Size-=Size;return Size;
	}
};
template<class TWrite,class TFlush>
bool NativeLogWriteBatch(const void *pData,unsigned Size,TWrite Write,TFlush Flush)
{
	const unsigned char *p=(const unsigned char *)pData;
	unsigned Offset=0;
	while(Offset<Size)
	{
		unsigned Written=Write(p+Offset,Size-Offset);
		if(!Written || Written>Size-Offset) return false;
		Offset+=Written;
	}
	return Flush();
}
#endif
