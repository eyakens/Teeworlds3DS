#include <engine/kernel.h>
#include <engine/map.h>
#include <engine/storage.h>
#include <game/layers.h>
#include <3ds.h>
#include <stdio.h>
#include <string.h>
#include "platform.h"

// Only runs when a developer supplies map-test; never part of the SD package.
bool NativeMapDiagnostics(IKernel *pKernel)
{
	FILE *pFlag=fopen("map-test","rb");if(!pFlag) return false;fclose(pFlag);
	IEngineMap *pMap=pKernel->RequestInterface<IEngineMap>();
	struct CCase { const char *m_pPath;bool m_ShouldLoad;bool m_ExpectMemory; };
	static const CCase aCases[]={
		{"map-tests/good.map",true,false},
		{"map-tests/good-rle.map",true,false},
		{"map-tests/invalid-index.map",false,false},
		{"map-tests/short-tiles.map",false,false},
		{"map-tests/corrupt-zlib.map",false,false},
		{"map-tests/truncated-rle.map",false,false},
		{"map-tests/zero-dimensions.map",false,false},
		{"map-tests/overflow-dimensions.map",false,false},
		{"map-tests/no-game-layer.map",false,false},
		{"map-tests/oom.map",false,true},
		{"maps/dm1.map",true,false},{"maps/dm2.map",true,false},{"maps/dm3.map",true,false},
		{"maps/dm6.map",true,false},{"maps/dm7.map",true,false},{"maps/dm8.map",true,false},
		{"maps/dm9.map",true,false},{"maps/ctf1.map",true,false},{"maps/ctf2.map",true,false},
		{"maps/ctf3.map",true,false},{"maps/ctf4.map",true,false},{"maps/ctf5.map",true,false},
		{"maps/ctf6.map",true,false},{"maps/ctf7.map",true,false},{"maps/ctf8.map",true,false},
		{"maps/lms1.map",true,false},
	};
	FILE *pReport=fopen("user/map-validation-results.txt","w");
	if(!pReport) { NativeStatus("Cannot write map validation report");return true; }
	int Failures=0;
	for(const CCase &Case:aCases)
	{
		fprintf(pReport,"BEGIN %s\n",Case.m_pPath);fflush(pReport);
		pMap->Unload();
		bool Loaded=pMap->Load(Case.m_pPath);
		bool Good=Loaded==Case.m_ShouldLoad;
		if(!Loaded) Good=Good && !pMap->IsLoaded() && pMap->ErrorString()[0];
		if(Case.m_ExpectMemory) Good=Good && strstr(pMap->ErrorString(),"Not enough RAM");
		if(Loaded) { CLayers Layers;Layers.Init(pKernel,pMap);Good=Good && Layers.GameLayer()!=nullptr; }
		fprintf(pReport,"%s %s %s\n",Good?"PASS":"FAIL",Case.m_pPath,pMap->ErrorString());fflush(pReport);
		if(!Good) Failures++;
		pMap->Unload();
	}
	fprintf(pReport,"DONE failures=%d\n",Failures);fclose(pReport);
	NativeStatus(Failures?"Map validation tests FAILED":"Map validation tests PASSED");
	return true;
}
