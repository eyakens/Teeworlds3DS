#ifndef TEEWORLDS_3DS_MENU_TEXT_H
#define TEEWORLDS_3DS_MENU_TEXT_H

// Bounded, UTF-8-boundary-preserving wrapping. No allocation and no reduction
// of font size to fit long server text. Emit receives a byte span and row.
template<class FMeasure,class FEmit>
int NativeMenuWrap(const char *pText,float Width,FMeasure Measure,FEmit Emit)
{
	int Row=0;
	const char *p=pText;
	while(*p)
	{
		const char *pStart=p,*pEnd=p,*pSpace=0;
		while(*p && *p!='\n' && *p!='\r')
		{
			const char *pNext=p+1;
			// Malformed server strings must still advance; a UTF-8 unit cannot
			// contain an unbounded run of continuation bytes.
			while(pNext-p<4 && (*pNext&0xc0)==0x80) ++pNext;
			if(pNext-pStart>500 || (p!=pStart && Measure(pStart,int(pNext-pStart))>Width))
			{
				if(pSpace && pSpace>pStart) pEnd=pSpace,p=pSpace+1;
				break;
			}
			if(*p==' ' || *p=='\t') pSpace=p;
			p=pNext;pEnd=p;
		}
		Emit(pStart,int(pEnd-pStart),Row++);
		if(*p=='\r') { ++p;if(*p=='\n') ++p; }
		else if(*p=='\n') ++p;
	}
	return Row?Row:1;
}
#endif
