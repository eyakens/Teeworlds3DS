#ifndef TEEWORLDS_3DS_FAT_ASSET_NAME_H
#define TEEWORLDS_3DS_FAT_ASSET_NAME_H
#include <stddef.h>
#include <string.h>

static int tw_3ds_ascii_lower(int C)
{
	return C>='A' && C<='Z'?C+('a'-'A'):C;
}

static int tw_3ds_asset_directory(const char *pPath)
{
	const char *p=pPath;
	while(*p)
	{
		const char *pStart=p;
		size_t Len;
		while(*p && *p!='/' && *p!='\\') p++;
		Len=(size_t)(p-pStart);
		if(Len==5 || Len==10)
		{
			const char *pTarget=Len==5?"skins":"menuimages";
			size_t i;
			for(i=0;i<Len && tw_3ds_ascii_lower((unsigned char)pStart[i])==pTarget[i];i++) {}
			if(i==Len) return 1;
		}
		if(*p) p++;
	}
	return 0;
}

// FAT may enumerate an 8.3-only filename as STANDARD.PNG after SD recovery.
// Canonicalize only uppercase short PNG/JSON entries in the two artwork
// directories. Do NOT lowercase maps, downloaded hashes, demos or long names.
// Actual disk access remains case-insensitive on 3DS FAT.
static int tw_3ds_fat_asset_name(const char *pDirectory,const char *pName,int IsDir,char *pOut,size_t Capacity)
{
	size_t Len=strlen(pName),Dot=0,i;
	if(IsDir || !tw_3ds_asset_directory(pDirectory) || Len+1>Capacity) return 0;
	for(i=0;i<Len;i++)
	{
		unsigned char C=(unsigned char)pName[i];
		if(C>='a' && C<='z') return 0; // Preserve existing mixed-case custom names.
		if(C>=128 || C=='/' || C=='\\') return 0;
		if(C=='.') { if(Dot) return 0;Dot=i; }
	}
	if(!Dot || Dot>8) return 0;
	if(strcmp(pName+Dot,".PNG") && strcmp(pName+Dot,".JSON")) return 0;
	for(i=0;i<=Len;i++) pOut[i]=(char)tw_3ds_ascii_lower((unsigned char)pName[i]);
	return 1;
}
#endif
