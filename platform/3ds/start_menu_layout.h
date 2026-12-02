#ifndef TEEWORLDS_3DS_START_MENU_LAYOUT_H
#define TEEWORLDS_3DS_START_MENU_LAYOUT_H

// Original UI coordinates remain 600 units high. Only the start-page layout
// is adapted: no global zoom or changed mouse-coordinate mapping.
struct CNativeStartMenuLayout
{
	float m_LogoX,m_LogoY,m_LogoW,m_LogoH,m_X,m_Y,m_W,m_ButtonH,m_Gap,m_FooterY;
};
inline CNativeStartMenuLayout NativeStartMenuLayout(float W,float H)
{
	CNativeStartMenuLayout L={W*.25f,H*.02f,W*.5f,W*.125f,W*.08f,H*.25f,W*.84f,H*.12f,H*.015f,H*.95f};
	return L;
}
#endif
