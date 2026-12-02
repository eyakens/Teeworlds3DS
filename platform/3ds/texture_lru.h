#ifndef TEEWORLDS_3DS_TEXTURE_LRU_H
#define TEEWORLDS_3DS_TEXTURE_LRU_H
#include <stddef.h>

// Only resident GPU pages are linked. No scan through thousands of unloaded
// skins, atlas entries and texture slots for every small eviction.
template<class T> class CTextureLru
{
public:
	T *m_pHead,*m_pTail;
	CTextureLru() : m_pHead(NULL),m_pTail(NULL) {}
	void Remove(T &Node)
	{
		if(Node.m_pPrev) Node.m_pPrev->m_pNext=Node.m_pNext;
		else if(m_pHead==&Node) m_pHead=Node.m_pNext;
		if(Node.m_pNext) Node.m_pNext->m_pPrev=Node.m_pPrev;
		else if(m_pTail==&Node) m_pTail=Node.m_pPrev;
		Node.m_pPrev=Node.m_pNext=NULL;
	}
	void Touch(T &Node)
	{
		if(m_pTail==&Node) return;
		Remove(Node);Node.m_pPrev=m_pTail;
		if(m_pTail) m_pTail->m_pNext=&Node;else m_pHead=&Node;
		m_pTail=&Node;
	}
};
#endif
