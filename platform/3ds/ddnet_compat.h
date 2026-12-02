#ifndef TEEWORLDS_3DS_DDNET_COMPAT_H
#define TEEWORLDS_3DS_DDNET_COMPAT_H
class IClient;
class IConsole;
struct CNetObj_Character;

void NativeDDPrepareConnect(bool Enabled);
void NativeDDBeginConnection();
void NativeDDEndConnection();
bool NativeDDRequested();
bool NativeDDActive();
void NativeDDConfirm(const char *pReason);
bool NativeDDGameType(const char *pType);
void NativeDDConsoleInit(IConsole *pConsole);
void NativeDDReadSnapshot(IClient *pClient);
bool NativeDDSnapshotItem(int Type,int ID,int Size);
bool NativeDDFrozen(int Snap,int ClientID,int Tick);
bool NativeDDCharacterKnown(int Snap,int ClientID);
void NativeDDTrace(IClient *pClient,int ClientID,const CNetObj_Character *pPrev,const CNetObj_Character *pCur,bool Prediction);
bool NativeSnapshotSelfTest();
void NativeDDSetHookTrace(bool Enabled);
bool NativeDDHookTrace();
static inline bool NativeDDFreezeWindow(int Start,int End,int Tick)
{
	// Deep-frozen is reported as End=-1. Start=0 is the one-tick transition
	// before the server actually applies Freeze(), not a replay from tick zero.
	return Start>=0 && Tick>=Start && (End==-1?Start>0:End>Tick);
}
#endif
