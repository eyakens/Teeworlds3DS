#ifndef TEEWORLDS_3DS_DEFERRED_FRAME_H
#define TEEWORLDS_3DS_DEFERRED_FRAME_H

// One allocation, two disjoint CPU/GPU arenas. A new CPU frame uses the arena
// opposite the last submitted frame; replay must fence the preceding GPU work.
// Exhaustion MUST drain, submit without presenting, and fence before rewind.
struct CNativeFrameArena
{
	enum { TOTAL_VERTICES=131072, HALF_VERTICES=TOTAL_VERTICES/2 };
	unsigned m_Index=1;
	unsigned NextOffset() { m_Index^=1;return m_Index*HALF_VERTICES; }
};
struct CNativeDrawState
{
	int m_Texture,m_Part,m_Blend,m_WrapU,m_WrapV;
	bool m_Clip;
	int m_ClipX,m_ClipY,m_ClipW,m_ClipH;
	float m_aScreen[4];
};
struct CNativeDrawCommand
{
	CNativeDrawState m_State;
	int m_First,m_Count; // count=0 is a clear, with packed RGBA in m_Clear.
	unsigned m_Clear;
};
#endif
