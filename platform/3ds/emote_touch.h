#ifndef TEEWORLDS_3DS_EMOTE_TOUCH_H
#define TEEWORLDS_3DS_EMOTE_TOUCH_H

// Dedicated lower-screen strip; starting a normal aim drag outside it must
// never open the selector just because the drag crosses the strip later.
static inline bool NativeEmoteTouchTarget(int X,int Y)
{
	return X>=0 && X<320 && Y>=208 && Y<232;
}

struct CNativeEmoteTouch
{
	enum { NONE,OPEN,RELEASE,CANCEL };
	bool m_Active=false;
	int Update(bool Allowed,bool TouchDown,bool TouchHeld,bool Target,bool Cancel)
	{
		if(m_Active)
		{
			if(!Allowed || Cancel) { m_Active=false;return CANCEL; }
			if(!TouchHeld) { m_Active=false;return RELEASE; }
		}
		else if(Allowed && !Cancel && TouchDown && TouchHeld && Target)
		{
			m_Active=true;return OPEN;
		}
		return NONE;
	}
};
#endif
