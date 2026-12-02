#include "ddnet_compat.h"
#include <engine/shared/snapshot.h>
#include <stdlib.h>
#include <string.h>
#include <new>

bool NativeSnapshotSelfTest()
{
	struct CMemory
	{
		void *m_pDelta=malloc(sizeof(CSnapshotDelta));
		void *m_pEmpty=malloc(CSnapshot::MAX_SIZE),*m_pOut=malloc(CSnapshot::MAX_SIZE),*m_pNext=malloc(CSnapshot::MAX_SIZE),*m_pWire=malloc(CSnapshot::MAX_SIZE);
		~CMemory() { free(m_pDelta);free(m_pEmpty);free(m_pOut);free(m_pNext);free(m_pWire); }
	} Mem;
	if(!Mem.m_pDelta || !Mem.m_pEmpty || !Mem.m_pOut || !Mem.m_pNext || !Mem.m_pWire) return false;
	CSnapshotDelta *pDelta=new(Mem.m_pDelta) CSnapshotDelta;
	CSnapshot *pEmpty=(CSnapshot *)Mem.m_pEmpty,*pOut=(CSnapshot *)Mem.m_pOut,*pNext=(CSnapshot *)Mem.m_pNext;
	pEmpty->Clear();
	// UUID extension object at a high type must use the variable-size path.
	pDelta->SetStaticsize(32766,16); // Must not write past the 64-entry table.
	int aHigh[]={0,1,0,32766,0,4,10,20,30,40};
	if(pDelta->UnpackDelta(pEmpty,pOut,aHigh,sizeof(aHigh))<=0 || pOut->NumItems()!=1 || pOut->GetItem(0)->Type()!=32766 || pOut->GetItem(0)->Data()[2]!=30) return false;
	int aDiff[]={0,1,0,32766,0,4,1,-2,5,0};
	if(pDelta->UnpackDelta(pOut,pNext,aDiff,sizeof(aDiff))<=0 || pNext->GetItem(0)->Data()[0]!=11 || pNext->GetItem(0)->Data()[1]!=18) return false;
	int aBadType[]={0,1,0,32768,0,1,0};
	int aBadSize[]={0,1,0,32766,0,0x7fffffff};
	int aNegative[]={-1,0,0};
	int aResize[]={0,1,0,32766,0,3,1,2,3};
	int aDuplicate[]={0,2,0,32766,0,1,1,32766,0,2,2,3};
	if(pDelta->UnpackDelta(pEmpty,pNext,aBadType,sizeof(aBadType))>=0 ||
		pDelta->UnpackDelta(pEmpty,pNext,aBadSize,sizeof(aBadSize))>=0 ||
		pDelta->UnpackDelta(pEmpty,pNext,aNegative,sizeof(aNegative))>=0 ||
		pDelta->UnpackDelta(pOut,pNext,aResize,sizeof(aResize))>=0 ||
		pDelta->UnpackDelta(pEmpty,pNext,aDuplicate,sizeof(aDuplicate))>=0 ||
		pDelta->UnpackDelta(pEmpty,pNext,aHigh,8)>=0) return false;
	// Ordinary 0.7 static-size delta bytes must remain unchanged.
	CSnapshotBuilder Builder;Builder.Init();int *pItem=(int *)Builder.NewItem(1,2,8);pItem[0]=11;pItem[1]=22;Builder.Finish(pOut);
	pDelta->SetStaticsize(1,8);
	int Size=pDelta->CreateDelta(pEmpty,pOut,Mem.m_pWire);
	const int aGolden[]={0,1,0,1,2,11,22};
	if(Size!=(int)sizeof(aGolden) || memcmp(Mem.m_pWire,aGolden,sizeof(aGolden))) return false;
	pDelta->~CSnapshotDelta();return true;
}
