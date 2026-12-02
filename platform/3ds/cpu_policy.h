#ifndef TEEWORLDS_3DS_CPU_POLICY_H
#define TEEWORLDS_3DS_CPU_POLICY_H

inline bool NativeNewCpuSpeedupAllowed(bool DetectionSucceeded,bool NewModel,bool Reference)
{
	return DetectionSucceeded && NewModel && !Reference;
}
#endif
