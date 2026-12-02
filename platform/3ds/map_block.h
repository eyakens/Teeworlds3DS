#ifndef TEEWORLDS_3DS_MAP_BLOCK_H
#define TEEWORLDS_3DS_MAP_BLOCK_H
#include <stddef.h>
#include <zlib.h>

enum TwMapBlockResult { TW_MAP_BLOCK_OK, TW_MAP_BLOCK_MEMORY, TW_MAP_BLOCK_INVALID };
typedef void *(*TwMapAllocate)(size_t);
typedef void (*TwMapFree)(void *);

/* Publish an unpacked block only after allocation and decompression succeed.
 * The injected allocator lets native startup tests exercise the actual OOM path. */
static inline enum TwMapBlockResult tw_3ds_unpack_map_block(const void *input,unsigned long input_size,
	unsigned long output_size,TwMapAllocate allocate,TwMapFree release,void **output)
{
	*output=NULL;
	if(!input || !input_size || !output_size) return TW_MAP_BLOCK_INVALID;
	void *data=allocate(output_size);
	if(!data) return TW_MAP_BLOCK_MEMORY;
	uLongf actual=output_size;
	int result=uncompress((Bytef *)data,&actual,(const Bytef *)input,input_size);
	if(result!=Z_OK || actual!=output_size)
	{
		release(data);
		return result==Z_MEM_ERROR?TW_MAP_BLOCK_MEMORY:TW_MAP_BLOCK_INVALID;
	}
	*output=data;return TW_MAP_BLOCK_OK;
}
#endif
