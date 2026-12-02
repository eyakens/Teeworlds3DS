#ifndef NATIVE_MAP_TEXTURE_H
#define NATIVE_MAP_TEXTURE_H
#include <engine/graphics.h>
class IMap;
IGraphics::CTextureHandle NativeLoadMapTexture(IGraphics *pGraphics,IMap *pMap,int Data,int Width,int Height,int Format,int Flags);
void NativeCollectMapTextures(IGraphics *pGraphics);
#endif
