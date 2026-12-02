#ifndef TEEWORLDS_3DS_TEXTURE_BINDING_H
#define TEEWORLDS_3DS_TEXTURE_BINDING_H

// Tracks only a submitted binding, not texture ownership or residency.
// Upload/delete/reuse/submission boundaries must invalidate this cache.
struct CNativeTextureBinding
{
	const void *m_pTexture=nullptr;
	unsigned m_Param=0;
	bool Matches(const void *pTexture,unsigned Param) const
	{
		return m_pTexture && m_pTexture==pTexture && m_Param==Param;
	}
	void Store(const void *pTexture,unsigned Param) { m_pTexture=pTexture;m_Param=Param; }
	void Invalidate() { m_pTexture=nullptr; }
};
#endif
