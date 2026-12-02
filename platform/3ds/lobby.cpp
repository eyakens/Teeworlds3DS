#include "lobby.h"
#include "platform.h"
#include "server_address.h"
#include "ddnet_compat.h"
#include "text_input.h"
#include "software_keyboard.h"
#include <base/system.h>
#include <engine/client.h>
#include <engine/console.h>
#include <engine/serverbrowser.h>
#include <engine/storage.h>
#include <stdio.h>
#include <string.h>

namespace
{
void FlushPanel()
{
	fflush(stdout);
	// consoleInit selected RGB565 and disabled bottom double buffering. The
	// renderer no longer implicitly flushes this CPU-written framebuffer.
	GSPGPU_FlushDataCache(gfxGetFramebuffer(GFX_BOTTOM,GFX_LEFT,NULL,NULL),320*240*sizeof(u16));
}
// Console font is ASCII. Also remove server-supplied control/escape sequences.
void SafeText(char *pOut,int Size,const char *pIn)
{
	int i=0;
	if(pIn) for(;pIn[i] && i<Size-1;i++)
		pOut[i]=((unsigned char)pIn[i]>=32 && (unsigned char)pIn[i]<127)?pIn[i]:'?';
	pOut[i]=0;
}
}

void CNativeLobby::Init(IClient *pClient,IConsole *pConsole,IServerBrowser *pBrowser,IStorage *pStorage,bool CstickAvailable)
{
	m_CstickAvailable=CstickAvailable;
	m_pClient=pClient;m_pConsole=pConsole;m_pBrowser=pBrowser;m_pStorage=pStorage;
	for(int &Row:m_aRows) Row=-1;
	IOHANDLE File=m_pStorage->OpenFile("native-last-server.txt",IOFLAG_READ,IStorage::TYPE_SAVE);
	if(File)
	{
		unsigned Size=io_read(File,m_aLastServer,sizeof(m_aLastServer)-1);
		m_aLastServer[Size]=0;io_close(File);
		if(!tw_3ds_valid_server_address(m_aLastServer)) m_aLastServer[0]=0;
	}
	NativeConsoleManaged(true);
	printf("\x1b[2J\x1b[HTEEWORLDS 3DS\n\nLoading original game resources...\nPlease wait.\n\nServer controls will appear here.\n");fflush(stdout);
}

bool CNativeLobby::IsCompatible(int Index) const
{
	if(Index<0 || Index>=m_pBrowser->NumServers()) return false;
	const CServerInfo *pInfo=m_pBrowser->Get(Index);
	return pInfo && pInfo->m_NetAddr.type==NETTYPE_IPV4 &&
		str_startswith(pInfo->m_aVersion,"0.7") && tw_3ds_valid_server_address(pInfo->m_aAddress) &&
		(m_DDMode?NativeDDGameType(pInfo->m_aGameType):(pInfo->m_Flags&IServerBrowser::FLAG_PURE)) &&
		!(pInfo->m_Flags&IServerBrowser::FLAG_PASSWORD) &&
		(pInfo->m_MaxClients<=0 || pInfo->m_NumClients<pInfo->m_MaxClients);
}
int CNativeLobby::FindServer(int Start,int Direction) const
{
	int Count=m_pBrowser->NumServers();
	if(!Count) return -1;
	int Index=Start;
	for(int i=0;i<Count;i++)
	{
		Index=(Index+Direction+Count)%Count;
		if(IsCompatible(Index)) return Index;
	}
	return -1;
}
void CNativeLobby::Browse()
{
	dbg_msg("3ds/lobby","refresh requested");
	m_aError[0]=0;m_Selected=-1;m_Page=SERVERS;
	m_pBrowser->SetType(IServerBrowser::TYPE_INTERNET);
	m_pBrowser->Refresh(IServerBrowser::REFRESHFLAG_INTERNET);
	m_LastDraw=0;
}
void CNativeLobby::Connect(const char *pAddress)
{
	if(!tw_3ds_valid_server_address(pAddress))
	{
		str_copy(m_aError,"Invalid address. Example: 192.168.1.10:8303",sizeof(m_aError));return;
	}
	if(pAddress!=m_aLastServer) str_copy(m_aLastServer,pAddress,sizeof(m_aLastServer));
	m_aError[0]=0;
	IOHANDLE File=m_pStorage->OpenFile("native-last-server.txt",IOFLAG_WRITE,IStorage::TYPE_SAVE);
	if(File) { io_write(File,m_aLastServer,str_length(m_aLastServer));io_close(File); }
	char aCommand[280];str_format(aCommand,sizeof(aCommand),"connect %s",m_aLastServer);
	NativeDDPrepareConnect(m_DDMode);
	dbg_msg("3ds/lobby","connect request: %s",m_aLastServer);
	m_pConsole->ExecuteLine(aCommand);m_Page=CONNECTING;m_LastDraw=0;
}
void CNativeLobby::AddressKeyboard()
{
	dbg_msg("3ds/lobby","opening address keyboard");
	SwkbdState State;swkbdInit(&State,SWKBD_TYPE_NORMAL,2,255);
	swkbdSetHintText(&State,"Server IPv4 / hostname, optional :port");
	if(m_aLastServer[0]) swkbdSetInitialText(&State,m_aLastServer);
	char aAddress[256]={0};
	if(NativeSoftwareKeyboard(&State,aAddress,sizeof(aAddress),m_pClient->State()==IClient::STATE_ONLINE)==SWKBD_BUTTON_CONFIRM) Connect(aAddress);
	m_LastDraw=0;
}
void CNativeLobby::Draw()
{
	printf("\x1b[2J\x1b[HTEEWORLDS 3DS / ONLINE CLIENT\n---------------------------------------\n");
	int State=m_pClient->State();
	if(NativeConsoleActive())
	{
		printf("\nLOCAL CONSOLE ON TOP SCREEN\n\nX: keyboard / insert text\nA: execute command\nB or SELECT: close console\nD-pad up/down: command history\nL / R: previous / next page\n\nCommands run only after pressing A.\nThe online world does not pause.\n");
	}
	else if(NativeChatActive())
	{
		printf("\nCHAT ON TOP SCREEN\n\nX: keyboard / send message\nA: send current text\nB: cancel\n\nThe online world does not pause.\n");
	}
	else if(NativeMenuDialogActive())
	{
		printf("\nDIALOG ON TOP SCREEN\n\nCircle Pad / touch: cursor\nR: click a large button\nA: confirm / retry\nB or START: cancel / close\nSELECT: keyboard for a text field\n\nUse < / > to read long messages.\nThe online world does not pause.\n");
	}
	else if(m_Page==SERVERS)
	{
		printf("%s\nUP/DOWN: select   A/tap: join\nX: address   Y: refresh   B: back\nSELECT: standard / DDNet experimental\n",m_DDMode?"DDNet 0.7/sixup EXPERIMENTAL":"Standard 0.7: DM TDM CTF LMS LTS");
		if(!IsCompatible(m_Selected)) m_Selected=FindServer(-1,1);
		int Index=m_Selected;
		for(int i=0;i<ROWS;i++)
		{
			m_aRows[i]=-1;
			if(Index<0 || (i>0 && Index==m_Selected)) continue;
			const CServerInfo *pInfo=m_pBrowser->Get(Index);
			m_aRows[i]=Index;
			char aName[36],aMap[19],aType[9];
			SafeText(aName,sizeof(aName),pInfo->m_aName);SafeText(aMap,sizeof(aMap),pInfo->m_aMap);SafeText(aType,sizeof(aType),pInfo->m_aGameType);
			printf("\x1b[%d;1H%c %s\n  %d/%d %-8s %s",7+i*3,i==0?'>':' ',aName,pInfo->m_NumPlayers,pInfo->m_MaxPlayers,aType,aMap);
			Index=FindServer(Index,1);
		}
		printf("\x1b[24;1H%s",m_pBrowser->IsRefreshing()?"Searching...":"Search complete.");
		if(m_Selected<0) printf("\nNo matching servers yet.\nTry Y to refresh or X for an address.");
	}
	else if(m_Page==CONNECTING)
	{
		printf("\n%s\n",State==IClient::STATE_LOADING?"Loading server map...":"Connecting...");
		printf("\n%.38s\n\n B: cancel connection\n",m_aLastServer);
	}
	else if(m_Page==HOME)
	{
		printf("\n%s\n",State==IClient::STATE_ONLINE?"GAME MENU / STILL CONNECTED":"CHOOSE HOW TO JOIN A GAME");
		printf("\x1b[6;1H A  %s",State==IClient::STATE_ONLINE?"Resume game":"Find online servers");
		printf("\x1b[9;1H X  Enter server address");
		printf("\x1b[12;1H Y  %s",State==IClient::STATE_ONLINE?"Disconnect from server":"Join last server");
		printf("\x1b[15;1H B  Original menu on top screen");
		const bool Online=State==IClient::STATE_ONLINE;
		if(Online) printf("\x1b[18;1H R  Kill / Respawn (resets your run)");
		printf("\x1b[%d;1HMode: %s\nSELECT: standard / DDNet experimental",Online?21:18,m_DDMode?"DDNet 0.7 EXPERIMENTAL":"standard Teeworlds 0.7");
		if(m_aLastServer[0]) printf("\x1b[%d;1HLast: %.33s",Online?24:21,m_aLastServer);
		const char *pError=m_aError[0]?m_aError:(State==IClient::STATE_OFFLINE?m_pClient->ErrorString():"");
		if(pError && *pError) { char aError[77];SafeText(aError,sizeof(aError),pError);printf("\x1b[%d;1H%.38s\n%.38s",Online?26:24,aError,strlen(aError)>38?aError+38:""); }
	}
	else if(m_Page==DISCONNECT_CONFIRM)
	{
		char aAddress[39];SafeText(aAddress,sizeof(aAddress),m_pClient->ServerAddress());
		printf("\nDISCONNECT FROM SERVER?\n\n%s\n",aAddress);
		printf("\x1b[9;1H A  Disconnect");
		printf("\x1b[12;1H B  Cancel");
		printf("\x1b[16;1HThis leaves the server,\nnot the application.");
	}
	else if(m_Page==ORIGINAL)
	{
		printf("\nORIGINAL MENU: TOP SCREEN\n\nCircle Pad / touch: cursor\nR: click   A: Enter   B: Backspace\nSELECT: keyboard for a text field\nL+SELECT: local console\n\nSTART: return to the readable menu\nX+SELECT: connect by address\n");
	}
	else
	{
		printf("\nCONNECTED - PLAYING\n\nCircle Pad / D-pad: move\n%s\nA / B: jump    R: fire    L: hook\nX / Y: next / previous weapon\nD-pad down: scoreboard\nD-pad up: chat (L+up: team)\nSELECT: local console\n\nSTART: connection / pause menu\n",m_CstickAvailable?"C-stick / Touch: aim":"Touch: aim (relative touchpad)");
		printf("\x1b[17;1HFPS: %5.1f",NativeRenderFps());
		if(NativeDDActive()) printf("\x1b[19;1HDDNet EXP: standard prediction\nNo full DDRace prediction");
		printf("\x1b[27;1H EMOTES: hold here + Circle Pad\n Release: send   B: cancel");
	}
	printf("\x1b[29;1HSTART+SELECT: exit");FlushPanel();
}

unsigned CNativeLobby::Update(u32 Held,u32 Down,const touchPosition &Touch,const circlePosition &Pad,bool OriginalMenuActive)
{
	int State=m_pClient->State();unsigned Result=0;
	int TextFocus=NativeConsoleActive()?2:NativeChatActive()?1:0;
	if(TextFocus!=m_LastTextFocus) { m_LastTextFocus=TextFocus;m_LastDraw=0; }
	u64 Now=svcGetSystemTick();
	if(State!=m_LastState)
	{
		if(State==IClient::STATE_ONLINE) m_Page=GAME;
		else if(State==IClient::STATE_CONNECTING || State==IClient::STATE_LOADING) m_Page=CONNECTING;
		else if(State==IClient::STATE_OFFLINE) m_Page=HOME;
		m_LastState=State;m_LastDraw=0;
	}
	static bool s_LastDialog=false;
	const bool Dialog=NativeMenuDialogActive();
	if(Dialog!=s_LastDialog) { m_LastDraw=0;s_LastDialog=Dialog; }
	if(Dialog)
	{
		if(!m_LastDraw) { Draw();m_LastDraw=Now; }
		return 0; // The modal owns input; do not activate hidden lobby actions.
	}
	if(m_Page==ORIGINAL && State==IClient::STATE_ONLINE && !OriginalMenuActive) { m_Page=GAME;m_LastDraw=0; }
	int PreviousPage=m_Page;
	if((Down&KEY_SELECT) && !(Held&KEY_X) && (m_Page==HOME || m_Page==SERVERS))
	{
		m_DDMode=!m_DDMode;m_Selected=-1;m_LastDraw=0;
		if(m_Page==SERVERS) Browse();
	}
	if(Down&KEY_START)
	{
		if(m_Page==GAME || m_Page==ORIGINAL)
		{ m_Page=HOME;if(State==IClient::STATE_ONLINE && !OriginalMenuActive) Result|=ESCAPE; }
		else if(m_Page==HOME && State==IClient::STATE_ONLINE)
		{ m_Page=GAME;if(OriginalMenuActive) Result|=ESCAPE; }
		else if(m_Page==SERVERS) m_Page=HOME;
		else if(m_Page==DISCONNECT_CONFIRM) m_Page=HOME;
		m_LastDraw=0;
	}
	if((Down&KEY_SELECT) && (Held&KEY_X)) AddressKeyboard();
	else if(m_Page==HOME)
	{
		bool Tap=(Down&KEY_TOUCH)!=0;
		if((Down&KEY_A) || (Tap && Touch.py>=40 && Touch.py<56))
		{
			if(State==IClient::STATE_ONLINE) { m_Page=GAME;if(OriginalMenuActive) Result|=ESCAPE; }
			else Browse();
		}
		else if((Down&KEY_X) || (Tap && Touch.py>=64 && Touch.py<80)) AddressKeyboard();
		else if((Down&KEY_Y) || (Tap && Touch.py>=88 && Touch.py<104))
		{
			if(State==IClient::STATE_ONLINE) { m_Page=DISCONNECT_CONFIRM;m_LastDraw=0; }
			else if(m_aLastServer[0]) Connect(m_aLastServer);
			else { str_copy(m_aError,"No saved server. Use A or X first.",sizeof(m_aError)); }
		}
		else if((Down&KEY_B) || (Tap && Touch.py>=112 && Touch.py<128)) m_Page=ORIGINAL;
		else if(State==IClient::STATE_ONLINE && !(Down&KEY_START) &&
			((Down&KEY_R) || (Tap && Touch.py>=136 && Touch.py<152)))
		{
			// Original protocol/command: the server owns cooldowns and respawn.
			m_pConsole->ExecuteLine("kill");
			dbg_msg("3ds/lobby","quick kill requested");
			m_Page=GAME;m_LastDraw=0;Result|=SUPPRESS;
			if(OriginalMenuActive) Result|=ESCAPE;
		}
		if(Down || Tap) m_LastDraw=0;
	}
	else if(m_Page==SERVERS)
	{
		if(!IsCompatible(m_Selected)) m_Selected=FindServer(-1,1);
		bool Scroll=Now-m_LastScroll>SYSCLOCK_ARM11/5;
		if((Down&KEY_DDOWN) || (Pad.dy < -50 && Scroll)) { m_Selected=FindServer(m_Selected,1);m_LastScroll=Now;m_LastDraw=0; }
		if((Down&KEY_DUP) || (Pad.dy > 50 && Scroll)) { m_Selected=FindServer(m_Selected,-1);m_LastScroll=Now;m_LastDraw=0; }
		if(Down&KEY_Y) Browse();
		else if(Down&KEY_B) { m_Page=HOME;m_LastDraw=0; }
		else if(Down&KEY_X) AddressKeyboard();
		else
		{
			int Join=(Down&KEY_A)?m_Selected:-1;
			if((Down&KEY_TOUCH) && Touch.py>=48 && Touch.py<48+ROWS*24) Join=m_aRows[(Touch.py-48)/24];
			if(IsCompatible(Join)) Connect(m_pBrowser->Get(Join)->m_aAddress);
		}
	}
	else if(m_Page==DISCONNECT_CONFIRM)
	{
		bool Tap=(Down&KEY_TOUCH)!=0;
		if((Down&KEY_A) || (Tap && Touch.py>=64 && Touch.py<80))
		{
			dbg_msg("3ds/lobby","disconnect confirmed");
			m_pConsole->ExecuteLine("disconnect");m_Page=HOME;m_LastDraw=0;
		}
		else if((Down&KEY_B) || (Tap && Touch.py>=88 && Touch.py<104))
		{
			dbg_msg("3ds/lobby","disconnect cancelled");
			m_Page=HOME;m_LastDraw=0;
		}
	}
	else if(m_Page==CONNECTING && (Down&KEY_B)) { m_pConsole->ExecuteLine("disconnect");m_Page=HOME;m_LastDraw=0; }
	if(m_Page==HOME || m_Page==SERVERS || m_Page==CONNECTING || m_Page==DISCONNECT_CONFIRM) Result|=CAPTURE;
	if(m_Page!=PreviousPage) Result|=CAPTURE;
	if(m_Page!=m_LastLoggedPage)
	{
		static const char *s_apPages[]={"home","servers","game","connecting","original","disconnect-confirm"};
		dbg_msg("3ds/lobby","page=%s",s_apPages[m_Page]);m_LastLoggedPage=m_Page;
	}
	if(!m_LastDraw || Now-m_LastDraw>SYSCLOCK_ARM11/4)
	{
		// The controls do not change during play: avoid clearing/redrawing the
		// entire software console four times a second just to update a number.
		if(m_LastDraw && m_Page==GAME) { printf("\x1b[17;1HFPS: %5.1f",NativeRenderFps());FlushPanel(); }
		else Draw();
		m_LastDraw=Now;
	}
	return Result;
}
