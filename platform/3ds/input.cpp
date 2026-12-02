#include <3ds.h>
#include <engine/input.h>
#include <engine/client.h>
#include <engine/console.h>
#include <engine/serverbrowser.h>
#include <engine/storage.h>
#include <base/system.h>
#include <string.h>
#include "platform.h"
#include "lobby.h"
#include "cstick_aim.h"
#include "text_input.h"
#include "software_keyboard.h"
#include "emote_touch.h"
#include <stdio.h>

// libctru and Teeworlds both define KEY_A, KEY_LEFT, etc.
namespace TWKeys
{
#include <engine/keys.h>
}
#define KEYS_INCLUDE
#include <engine/client/keynames.h>

static bool s_MenuActive=true;
static bool s_MenuDialogActive=false;
static bool s_ChatActive=false,s_ConsoleActive=false;
struct CNativeTextEditor { void *m_pUser;FNativeTextGet m_Get;FNativeTextClear m_Clear; };
static CNativeTextEditor s_aEditors[3]={};
void NativeRegisterTextEditor(int Editor,void *pUser,FNativeTextGet Get,FNativeTextClear Clear)
{
	if(Editor==1 || Editor==2) s_aEditors[Editor]={pUser,Get,Clear};
}
void NativeSetMenuActive(bool Active) { s_MenuActive=Active;if(!Active) s_MenuDialogActive=false; }
void NativeSetMenuDialogActive(bool Active) { s_MenuDialogActive=Active; }
bool NativeMenuDialogActive() { return s_MenuDialogActive; }
void NativeSetTextFocus(bool Chat,bool Console) { s_ChatActive=Chat;s_ConsoleActive=Console; }
bool NativeChatActive() { return s_ChatActive; }
bool NativeConsoleActive() { return s_ConsoleActive; }

class CInput3DS : public IEngineInput
{
	bool m_aHeld[g_MaxKeys], m_aPressed[g_MaxKeys];
	int m_Counter, m_LastState;
	bool m_Menu, m_Touched;
	bool m_NewModel=false,m_CstickAvailable=false;
	int m_PendingKeyboard=0; // 1: chat/send, 2: console/insert.
	bool m_SuppressHeld=false;
	touchPosition m_LastTouch;
	float m_MouseX, m_MouseY;
	int64 m_LastTick;
	char m_aClipboard[1024];
	IClient *m_pClient;
	IConsole *m_pConsole;
	CNativeLobby m_Lobby;
	CNativeEmoteTouch m_EmoteTouch;

	void Event(int Key, int Flags, const char *pText=NULL)
	{
		if(m_NumEvents>=INPUT_BUFFER_SIZE) return;
		CEvent &Ev=m_aInputEvents[m_NumEvents++];
		mem_zero(&Ev,sizeof(Ev));
		Ev.m_Key=Key; Ev.m_Flags=Flags; Ev.m_InputCount=m_Counter;
		if(pText) str_copy(Ev.m_aText,pText,sizeof(Ev.m_aText));
	}
	void Key(int Code,bool Held)
	{
		if(m_aHeld[Code]==Held) return;
		m_aHeld[Code]=Held;
		m_aPressed[Code]=Held;
		Event(Code,Held?FLAG_PRESS:FLAG_RELEASE);
	}
	void Pulse(int Code) { m_aPressed[Code]=true; Event(Code,FLAG_PRESS|FLAG_RELEASE); }
	bool Keyboard(bool Connect,const char *pHint="Text for the selected field",const char *pConfirm="Insert",int Editor=0)
	{
		SwkbdState State;
		swkbdInit(&State,SWKBD_TYPE_NORMAL,2,240);
		swkbdSetHintText(&State,Connect?"Teeworlds 0.7 server: host:port":pHint);
		swkbdSetButton(&State,SWKBD_BUTTON_CONFIRM,pConfirm,true);
		CNativeTextEditor *pEditor=(Editor==1 || Editor==2)?&s_aEditors[Editor]:nullptr;
		if(pEditor && pEditor->m_Get)
			swkbdSetInitialText(&State,pEditor->m_Get(pEditor->m_pUser));
		char aText[256]={0};
		SwkbdButton Button=NativeSoftwareKeyboard(&State,aText,sizeof(aText),m_pClient->State()==IClient::STATE_ONLINE);
		m_LastTick=time_get();
		m_Touched=false;
		m_SuppressHeld=true;
		if(Button!=SWKBD_BUTTON_CONFIRM) return false;
		if(Connect)
		{
			// Only hostnames/IPv4 and a port: never interpret arbitrary console commands.
			for(const char *p=aText;*p;p++)
				if(!((*p>='a'&&*p<='z')||(*p>='A'&&*p<='Z')||(*p>='0'&&*p<='9')||*p=='.'||*p=='-'||*p==':'))
					return false;
			if(aText[0])
			{
				char aCommand[280];
				str_format(aCommand,sizeof(aCommand),"connect %s",aText);
				m_pConsole->ExecuteLine(aCommand);
			}
		}
		else
		{
			// Replace only on confirmation; cancellation preserves the draft.
			if(pEditor && pEditor->m_Clear) pEditor->m_Clear(pEditor->m_pUser);
			// Split at UTF-8 codepoint boundaries, preserving event-buffer capacity.
			const char *p=aText;
			while(*p && m_NumEvents<INPUT_BUFFER_SIZE)
			{
				const char *pStart=p;
				while(*p)
				{
					const char *pNext=p;
					str_utf8_decode(&pNext);
					if(pNext-pStart>30) break;
					p=pNext;
				}
				char aChunk[32];
				str_copy(aChunk,pStart,(int)(p-pStart)+1);
				Event(0,FLAG_TEXT,aChunk);
			}
		}
		return true;
	}
public:
	CInput3DS() : m_Counter(0),m_LastState(-1),m_Menu(true),m_Touched(false),m_MouseX(0),m_MouseY(0),m_LastTick(0),m_pClient(NULL),m_pConsole(NULL)
	{ mem_zero(m_aHeld,sizeof(m_aHeld));mem_zero(m_aPressed,sizeof(m_aPressed));m_NumEvents=0;m_aClipboard[0]=0; }
	void Init() override
	{
		m_pClient=Kernel()->RequestInterface<IClient>();
		m_pConsole=Kernel()->RequestInterface<IConsole>();
		m_LastTick=time_get();
		// libctru's hidInit/hidExit own IRRST on New models. Borrow that channel
		// rather than initializing it twice or requesting an IR service on Old.
		Result ModelResult=APT_CheckNew3DS(&m_NewModel);
		m_CstickAvailable=R_SUCCEEDED(ModelResult) && m_NewModel && irrstSharedMem!=NULL;
		dbg_msg("3ds/input","New model=%d IRRST=%d C-stick aim=%d",m_NewModel,irrstSharedMem!=NULL,m_CstickAvailable);
		m_Lobby.Init(m_pClient,m_pConsole,Kernel()->RequestInterface<IServerBrowser>(),Kernel()->RequestInterface<IStorage>(),m_CstickAvailable);
		FILE *pFlag=fopen("input-test","rb");
		if(pFlag)
		{
			fclose(pFlag);hidScanInput();circlePosition Stick={};
			if(m_CstickAvailable) hidCstickRead(&Stick);
			CNativeAimDelta Right=NativeCstickAim(m_CstickAvailable,true,156,0,1.f/24.f);
			CNativeAimDelta Menu=NativeCstickAim(m_CstickAvailable,false,156,0,1.f/24.f);
			FILE *pReport=fopen("user/input-validation-results.json","w");
			if(pReport)
			{
				fprintf(pReport,"{\n  \"model_new\":%s,\n  \"irrst_available\":%s,\n  \"cstick_enabled\":%s,\n  \"raw_cstick_x\":%d,\n  \"raw_cstick_y\":%d,\n  \"simulated_right_dx\":%.6f,\n  \"menu_dx\":%.6f\n}\n",
					m_NewModel?"true":"false",irrstSharedMem?"true":"false",m_CstickAvailable?"true":"false",Stick.dx,Stick.dy,Right.x,Menu.x);
				fclose(pReport);
			}
		}
	}
	int Update() override
	{
		if(!NativeAppRunning()) return 1;
		hidScanInput();
		NativeFrameHidSampled(time_get());
		u32 Held=hidKeysHeld(),Down=hidKeysDown();
		if((Held&(KEY_START|KEY_SELECT))==(KEY_START|KEY_SELECT)) return 1;
		m_Counter=(m_Counter%65535)+1;
		mem_zero(m_aPressed,sizeof(m_aPressed));
		int State=m_pClient->State();
		if(m_SuppressHeld)
		{
			if(!Held) m_SuppressHeld=false;
			Held=Down=0;
		}
		// Do not carry the activation key into the applet's own input.
		if(m_PendingKeyboard && !(Held&(KEY_DUP|KEY_X|KEY_L|KEY_SELECT)))
		{
			int Mode=m_PendingKeyboard;m_PendingKeyboard=0;
			if((Mode==1 && s_ChatActive) || (Mode==2 && s_ConsoleActive))
			{
				dbg_msg("3ds/text","opening %s keyboard",Mode==1?"chat":"console");
				bool Confirm=Keyboard(false,Mode==1?"Message to chat":"Local console command",Mode==1?"Send":"Insert",Mode);
				if(Mode==1) Pulse(Confirm?TWKeys::KEY_RETURN:TWKeys::KEY_ESCAPE);
			}
			Held=Down=0;
		}
		if(State!=m_LastState)
		{
			dbg_msg("3ds/state","client state=%d (offline=0, connecting=1, loading=2, online=3)",State);
			m_Menu=State!=IClient::STATE_ONLINE;m_LastState=State;
		}
		m_Menu=s_MenuActive;
		bool OpeningText=false;
		if((Down&KEY_SELECT) && !(Held&KEY_X) &&
			(s_ConsoleActive || (Held&KEY_L) || (State==IClient::STATE_ONLINE && !m_Menu && !s_ChatActive)))
		{
			dbg_msg("3ds/text","toggle local console");
			m_pConsole->ExecuteLine("toggle_local_console");
			m_SuppressHeld=true;
			OpeningText=true;Down&=~KEY_SELECT;Held&=~KEY_SELECT;
		}
		else if(!s_ChatActive && !s_ConsoleActive && State==IClient::STATE_ONLINE && !m_Menu && (Down&KEY_DUP))
		{
			dbg_msg("3ds/text","open %s chat",(Held&KEY_L)?"team":"all");
			m_pConsole->ExecuteLine((Held&KEY_L)?"chat team":"chat all");
			m_PendingKeyboard=1;OpeningText=true;
		}
		const bool TextFocus=s_ChatActive || s_ConsoleActive || OpeningText;
		circlePosition Pad; hidCircleRead(&Pad);
		touchPosition Touch; hidTouchRead(&Touch);
		circlePosition QuietPad={};
		unsigned LobbyAction=m_Lobby.Update(TextFocus?0:Held,TextFocus?0:Down,Touch,TextFocus?QuietPad:Pad,s_MenuActive);
		if(LobbyAction&CNativeLobby::SUPPRESS) { m_SuppressHeld=true;Held=Down=0; }
		if(LobbyAction&CNativeLobby::ESCAPE) Pulse(TWKeys::KEY_ESCAPE);
		bool Capture=(LobbyAction&CNativeLobby::CAPTURE)!=0;
		if(s_MenuDialogActive && !TextFocus && (Down&(KEY_B|KEY_START)))
			Pulse(TWKeys::KEY_ESCAPE);
		if(!OpeningText && (s_ConsoleActive || s_ChatActive))
		{
			if(Down&KEY_X) m_PendingKeyboard=s_ConsoleActive?2:1;
			if(Down&KEY_A) { Pulse(TWKeys::KEY_RETURN);m_SuppressHeld=true; }
			if(Down&KEY_B) { Pulse(TWKeys::KEY_ESCAPE);m_SuppressHeld=true; }
		}
		else if(!Capture && !TextFocus && (Down&KEY_SELECT) && !(Held&KEY_X))
		{
			Keyboard(false);Held=Down=0;
		}
		bool InGame=!Capture && !TextFocus && State==IClient::STATE_ONLINE && !m_Menu;
		const bool EmoteWasActive=m_EmoteTouch.m_Active;
		const int EmoteAction=m_EmoteTouch.Update(InGame && !s_MenuDialogActive && !(Down&KEY_START),
			(Down&KEY_TOUCH)!=0,(Held&KEY_TOUCH)!=0,NativeEmoteTouchTarget(Touch.px,Touch.py),(Down&KEY_B)!=0);
		if(EmoteAction==CNativeEmoteTouch::OPEN)
		{
			m_pConsole->ExecuteLineStroked(1,"+emote");
			m_Touched=false;
			dbg_msg("3ds/emote","touch selector opened");
		}
		else if(EmoteAction==CNativeEmoteTouch::RELEASE)
		{
			m_pConsole->ExecuteLineStroked(0,"+emote");
			m_Touched=false;
		}
		else if(EmoteAction==CNativeEmoteTouch::CANCEL)
		{
			m_pConsole->ExecuteLine("native_emote_cancel");
			m_Touched=false;
			if(Down&KEY_B) { Held=Down=0;m_SuppressHeld=true; }
		}
		Key(TWKeys::KEY_A,InGame && ((Held&KEY_DLEFT)||(!m_EmoteTouch.m_Active && Pad.dx < -40)));
		Key(TWKeys::KEY_D,InGame && ((Held&KEY_DRIGHT)||(!m_EmoteTouch.m_Active && Pad.dx > 40)));
		Key(TWKeys::KEY_SPACE,InGame && !EmoteWasActive && !m_EmoteTouch.m_Active && (Held&(KEY_A|KEY_B)));
		Key(TWKeys::KEY_MOUSE_1,!Capture && !TextFocus && (Held&KEY_R));
		Key(TWKeys::KEY_MOUSE_2,InGame && (Held&KEY_L));
		Key(TWKeys::KEY_TAB,InGame && (Held&KEY_DDOWN));
		Key(TWKeys::KEY_RETURN,!Capture && !TextFocus && !InGame && (Held&KEY_A));
		Key(TWKeys::KEY_BACKSPACE,!Capture && !TextFocus && !InGame && !s_MenuDialogActive && (Held&KEY_B));
		Key(TWKeys::KEY_UP,s_ConsoleActive && !OpeningText && (Held&KEY_DUP));
		Key(TWKeys::KEY_DOWN,s_ConsoleActive && !OpeningText && (Held&KEY_DDOWN));
		Key(TWKeys::KEY_PAGEUP,s_ConsoleActive && !OpeningText && (Held&KEY_L));
		Key(TWKeys::KEY_PAGEDOWN,s_ConsoleActive && !OpeningText && (Held&KEY_R));
		if(InGame)
		{
			if(Down&KEY_X) Pulse(TWKeys::KEY_MOUSE_WHEEL_UP);
			if(Down&KEY_Y) Pulse(TWKeys::KEY_MOUSE_WHEEL_DOWN);
		}
		float Dt=clamp((time_get()-m_LastTick)/(float)time_freq(),0.f,0.05f);
		m_LastTick=time_get();
		m_MouseX=m_MouseY=0;
		circlePosition Stick={};
		if(m_CstickAvailable && InGame) hidCstickRead(&Stick);
		CNativeAimDelta Aim=NativeCstickAim(m_CstickAvailable,InGame,Stick.dx,Stick.dy,Dt);
		m_MouseX+=Aim.x;m_MouseY+=Aim.y;
		if(m_EmoteTouch.m_Active)
		{
			// The original selector consumes this motion before weapon aiming.
			if(Pad.dx > 20 || Pad.dx < -20) m_MouseX+=Pad.dx/155.f*480.f*Dt;
			if(Pad.dy > 20 || Pad.dy < -20) m_MouseY-=Pad.dy/155.f*480.f*Dt;
		}
		if(!Capture && !TextFocus && !InGame)
		{
			if(Pad.dx > 20 || Pad.dx < -20) m_MouseX=Pad.dx/155.f*240.f*Dt;
			if(Pad.dy > 20 || Pad.dy < -20) m_MouseY=-Pad.dy/155.f*240.f*Dt;
		}
		if(!Capture && !TextFocus && (Held&KEY_TOUCH))
		{
			if(m_Touched) { m_MouseX+=(int(Touch.px)-int(m_LastTouch.px))*2.f; m_MouseY+=(int(Touch.py)-int(m_LastTouch.py))*2.f; }
			m_LastTouch=Touch; m_Touched=true;
		}
		else m_Touched=false;
		return 0;
	}
	bool IsEventValid(CEvent *pEvent) const override { return pEvent->m_InputCount==m_Counter; }
	bool KeyIsPressed(int K) const override { return K>=0&&K<g_MaxKeys&&m_aHeld[K]; }
	bool KeyPress(int K,bool CheckCounter=false) const override { return K>=0&&K<g_MaxKeys&&m_aPressed[K]; }
	void Clear() override { m_NumEvents=0;mem_zero(m_aPressed,sizeof(m_aPressed)); }
	void MouseRelative(float *x,float *y) override { *x=m_MouseX;*y=m_MouseY;m_MouseX=m_MouseY=0; }
	void MouseModeRelative() override {}
	void MouseModeAbsolute() override {}
	int MouseDoubleClick() override { return 0; }
	const char *GetClipboardText() override { return m_aClipboard; }
	void SetClipboardText(const char *pText) override { str_copy(m_aClipboard,pText,sizeof(m_aClipboard)); }
	int NumJoysticks() const override { return 0; }
	int GetJoystickIndex() const override { return -1; }
	void SelectNextJoystick() override {}
	const char *GetJoystickName() override { return "3DS native HID"; }
	int GetJoystickNumAxes() override { return 0; }
	float GetJoystickAxisValue(int) override { return 0; }
};

IEngineInput *CreateEngineInput() { return new CInput3DS; }
