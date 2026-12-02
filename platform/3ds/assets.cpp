#include <3ds.h>
#include <stdio.h>
#include <unistd.h>
#include <base/system.h>
#include "platform.h"

namespace
{
bool s_Embedded=false;
Result s_MountResult=(Result)-1;
}

int NativeAssetsInit()
{
	// Both CIA and standalone 3DSX can carry RomFS. Legacy HBL packages
	// without RomFS retain their external-SD fallback.
	s_MountResult=romfsInit();
	s_Embedded=R_SUCCEEDED(s_MountResult);
	// An incomplete embedded package must not silently use an old SD data tree.
	const char *pCloud=s_Embedded?"romfs:/data/mapres/bg_cloud1.png":"data/mapres/bg_cloud1.png";
	const char *pFont=s_Embedded?"romfs:/data/fonts/DejaVuSans.ttf":"data/fonts/DejaVuSans.ttf";
	if(access(pCloud,F_OK)!=0 || access(pFont,F_OK)!=0) return (Result)-1;
	return 0;
}

void NativeAssetsShutdown()
{
	if(s_Embedded) { romfsExit();s_Embedded=false; }
}

void NativeAssetsReport()
{
	dbg_msg("3ds/assets","source=%s mount=%08lx data=%s saves=/3ds/teeworlds/user",
		s_Embedded?"romfs":"external-sd",(unsigned long)s_MountResult,s_Embedded?"romfs:/data":"data");
}

const char *NativeDefaultFontPath()
{
	return s_Embedded?"romfs:/data/fonts/DejaVuSans.ttf":"data/fonts/DejaVuSans.ttf";
}
