#ifndef TEEWORLDS_3DS_MAP_VALIDATION_H
#define TEEWORLDS_3DS_MAP_VALIDATION_H
class CDataFileReader;
class CNativeTileStore;
bool NativePrepareMap(CDataFileReader &Reader,char *pError,int ErrorSize,CNativeTileStore *pTiles=0);
#endif
