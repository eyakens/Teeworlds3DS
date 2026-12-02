#include "ddnet_compat.h"
#include "server_address.h"
#include <base/system.h>
#include <engine/client.h>
#include <engine/console.h>
#include <engine/shared/config.h>
#include <engine/shared/protocol.h>
#include <engine/serverbrowser.h>
#include <generated/protocol.h>
#include <stdio.h>
#include <string.h>

namespace
{
bool s_Pending=false,s_PendingValid=false,s_Requested=false,s_Active=false;
bool s_HookTrace=false;
struct CCharacterInfo { bool m_Valid;int m_Flags,m_FreezeEnd,m_FreezeStart; };
CCharacterInfo s_aInfo[2][MAX_CLIENTS]={};
int s_aType[2]={-1,-1};
FILE *s_pTrace=0;int s_LastTraceTick=-1;
bool CharacterUuid(const void *pData,int Size)
{
	// UUID v3 of character@netobj.ddnet.tw in the Teeworlds namespace.
	const unsigned aExpected[]={0x76ce455b,0xf9eb3a48,0xadd7e04b,0x941d045c};
	return Size==16 && mem_comp(pData,aExpected,16)==0;
}
bool CharacterValid(const void *pData,int Size)
{
	if(Size<32 || Size>256 || Size%4) return false;
	const int *p=(const int *)pData;
	return p[1]>=-1 && p[2]>=-1 && p[2]<=255 && p[3]>=-1 && p[3]<=255 && p[4]>=0 && p[4]<128 && p[7]>=-1;
}
void ConnectCommand(IConsole::IResult *pResult,void *pUser)
{
	IConsole *pConsole=(IConsole *)pUser;const char *pAddress=pResult->GetString(0);
	if(!tw_3ds_valid_server_address(pAddress))
	{
		pConsole->Print(IConsole::OUTPUT_LEVEL_STANDARD,"3ds/ddnet","Invalid DDNet IPv4/hostname:port");return;
	}
	NativeDDPrepareConnect(true);char aCommand[320];str_format(aCommand,sizeof(aCommand),"connect %s",pAddress);
	pConsole->ExecuteLine(aCommand);
}
}

void NativeDDPrepareConnect(bool Enabled) { s_Pending=Enabled;s_PendingValid=true; }
void NativeDDSetHookTrace(bool Enabled) { s_HookTrace=Enabled; }
bool NativeDDHookTrace() { return NativeDDActive() && s_HookTrace; }
void NativeDDEndConnection()
{
	s_Requested=s_Active=false;mem_zero(s_aInfo,sizeof(s_aInfo));s_aType[0]=s_aType[1]=-1;
	s_HookTrace=false;
	if(s_pTrace) fclose(s_pTrace);
	s_pTrace=0;s_LastTraceTick=-1;
}
void NativeDDBeginConnection()
{
	NativeDDEndConnection();s_Requested=s_PendingValid && s_Pending;s_PendingValid=false;
	if(s_Requested)
	{
		dbg_msg("3ds/ddnet","experimental sixup requested; no 0.6 transport, no local DDRace prediction");
		FILE *pFlag=fopen("ddnet-test","rb");
		if(pFlag) { fclose(pFlag);s_pTrace=fopen("user/ddnet-snapshots.jsonl","w"); }
	}
}
bool NativeDDRequested() { return s_Requested; }
bool NativeDDActive() { return s_Requested && s_Active; }
void NativeDDConfirm(const char *pReason)
{
	if(s_Requested && !s_Active)
	{
		s_Active=true;dbg_msg("3ds/ddnet","sixup compatibility active (%s); standard Teeworlds prediction follows cl_predict (no full DDRace prediction)",pReason);
	}
}
bool NativeDDGameType(const char *pType)
{
	return str_comp_nocase(pType,"DDNet")==0 || str_comp_nocase(pType,"DDRace")==0 || str_comp_nocase(pType,"DDRaceNetwork")==0;
}
void NativeDDConsoleInit(IConsole *pConsole)
{
	pConsole->Register("native_ddnet_connect","s[address]",CFGFLAG_CLIENT|CFGFLAG_STORE,ConnectCommand,pConsole,"Experimental DDNet sixup connection (no 0.6 support)");
}
void NativeDDReadSnapshot(IClient *pClient)
{
	if(!s_Requested) return;
	if(!s_Active)
	{
		CServerInfo Info;pClient->GetServerInfo(&Info);
		if(NativeDDGameType(Info.m_aGameType)) NativeDDConfirm("server game type");
	}
	mem_zero(s_aInfo,sizeof(s_aInfo));s_aType[0]=s_aType[1]=-1;
	for(int Snap=0;Snap<2;Snap++)
	{
		int Count=pClient->SnapNumItems(Snap);
		for(int i=0;i<Count;i++)
		{
			IClient::CSnapItem Item;const void *p=pClient->SnapGetItem(Snap,i,&Item);
			if(Item.m_Type==0 && Item.m_ID>=0x4000 && Item.m_ID<=0x7fff && CharacterUuid(p,Item.m_DataSize))
				s_aType[Snap]=Item.m_ID;
		}
		if(s_aType[Snap]<0) continue;
		for(int i=0;i<Count;i++)
		{
			IClient::CSnapItem Item;const void *p=pClient->SnapGetItem(Snap,i,&Item);
			if(Item.m_Type!=s_aType[Snap] || Item.m_ID<0 || Item.m_ID>=MAX_CLIENTS || !CharacterValid(p,Item.m_DataSize)) continue;
			const int *pInts=(const int *)p;CCharacterInfo &Info=s_aInfo[Snap][Item.m_ID];
			Info.m_Valid=true;Info.m_Flags=pInts[0];Info.m_FreezeEnd=pInts[1];Info.m_FreezeStart=pInts[7];NativeDDConfirm("DDNet character UUID");
		}
	}
}
bool NativeDDSnapshotItem(int Type,int ID,int Size)
{
	if(!s_Requested) return false;
	return (Type==0 && ID>=0x4000 && ID<=0x7fff && Size==16) ||
		(Type==s_aType[IClient::SNAP_CURRENT] && ID>=0 && ID<MAX_CLIENTS && s_aInfo[IClient::SNAP_CURRENT][ID].m_Valid && Size>=32 && Size<=256 && Size%4==0);
}
bool NativeDDCharacterKnown(int Snap,int ClientID)
{
	return NativeDDActive() && Snap>=0 && Snap<2 && ClientID>=0 && ClientID<MAX_CLIENTS && s_aInfo[Snap][ClientID].m_Valid;
}
bool NativeDDFrozen(int Snap,int ClientID,int Tick)
{
	if(!NativeDDCharacterKnown(Snap,ClientID)) return false;
	const CCharacterInfo &Info=s_aInfo[Snap][ClientID];
	return NativeDDFreezeWindow(Info.m_FreezeStart,Info.m_FreezeEnd,Tick) || (Info.m_Flags&(1<<20));
}
void NativeDDTrace(IClient *pClient,int ClientID,const CNetObj_Character *pPrev,const CNetObj_Character *pCur,bool Prediction)
{
	if(!s_pTrace || !NativeDDActive() || !pCur || !pPrev || ClientID<0 || pClient->GameTick()-s_LastTraceTick<5) return;
	s_LastTraceTick=pClient->GameTick();
	const CNetObj_Character *pRaw=(const CNetObj_Character *)pClient->SnapFindItem(IClient::SNAP_CURRENT,NETOBJTYPE_CHARACTER,ClientID);
	if(!pRaw) return;
	fprintf(s_pTrace,"{\"tick\":%d,\"raw_tick\":%d,\"raw_x\":%d,\"raw_y\":%d,\"x\":%d,\"y\":%d,\"vx\":%d,\"vy\":%d,\"input_direction\":%d,\"direction\":%d,\"frozen\":%s,\"deep_frozen\":%s,\"local_prediction\":%s}\n",
		pClient->GameTick(),pRaw->m_Tick,pRaw->m_X,pRaw->m_Y,pCur->m_X,pCur->m_Y,pCur->m_VelX,pCur->m_VelY,pRaw->m_Direction,pCur->m_Direction,
		NativeDDFrozen(IClient::SNAP_CURRENT,ClientID,pClient->GameTick())?"true":"false",
		NativeDDCharacterKnown(IClient::SNAP_CURRENT,ClientID) && s_aInfo[IClient::SNAP_CURRENT][ClientID].m_FreezeEnd==-1?"true":"false",
		Prediction?"true":"false");fflush(s_pTrace);
}
