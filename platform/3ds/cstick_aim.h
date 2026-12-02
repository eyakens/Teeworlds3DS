#ifndef TEEWORLDS_3DS_CSTICK_AIM_H
#define TEEWORLDS_3DS_CSTICK_AIM_H
#include <math.h>

struct CNativeAimDelta { float x,y; };

// Relative mouse motion, not a new gameplay/prediction input. IRRST uses the
// same +/-156 coordinate convention as Circle Pad, with positive Y upwards.
static inline CNativeAimDelta NativeCstickAim(bool Available,bool InGame,int X,int Y,float Dt)
{
	CNativeAimDelta Result={0,0};
	if(!Available || !InGame || !(Dt>0.f)) return Result;
	const float Deadzone=20.f,Range=156.f,Speed=600.f;
	float Fx=X,Fy=Y;
	float Length=sqrtf(Fx*Fx+Fy*Fy);
	if(Length<=Deadzone) return Result;
	if(Dt>.05f) Dt=.05f;
	float Strength=((Length<Range?Length:Range)-Deadzone)/(Range-Deadzone);
	// A radial deadzone avoids drift; the squared response allows small,
	// precise movements without making diagonal motion faster than an axis.
	float Step=Speed*Dt*Strength*Strength/Length;
	Result.x=Fx*Step;Result.y=-Fy*Step;return Result;
}
#endif
