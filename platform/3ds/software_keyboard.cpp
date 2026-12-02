#include "software_keyboard.h"
#include "text_input.h"
#include "platform.h"
#include <atomic>
#include <base/system.h>
#include <stdio.h>

namespace
{
std::atomic<bool> s_KeyboardNetwork{false};
struct CPump
{
	std::atomic<bool> m_Stop{false};
	static void Run(void *pUser)
	{
		CPump *p=(CPump *)pUser;
		while(!p->m_Stop.load(std::memory_order_acquire))
		{
			NativeNetworkPoll();
			svcSleepThread(10000000);
		}
	}
};
}
bool NativeKeyboardNetworkActive() { return s_KeyboardNetwork.load(std::memory_order_acquire); }
SwkbdButton NativeSoftwareKeyboard(SwkbdState *pState,char *pText,size_t Size,bool Online)
{
	// Main/game logic is blocked by the applet. Only transport runs on this
	// worker; no rendering, snapshots, input dispatch or console execution.
	CPump Pump;
	Thread Worker=nullptr;
	if(Online)
	{
		s_KeyboardNetwork.store(true,std::memory_order_release);
		Worker=threadCreate(CPump::Run,&Pump,32*1024,0x30,-1,false);
		if(!Worker)
		{
			s_KeyboardNetwork.store(false,std::memory_order_release);
			dbg_msg("3ds/keyboard","cannot start transport worker; keyboard not opened online");
			return SWKBD_BUTTON_NONE;
		}
	}
	// Opt-in native transport regression. Azahar's HLE keyboard dialog blocks
	// its entire emulation thread, so it cannot test guest worker scheduling
	// during the dialog itself. Hold the real main thread before the applet.
	static bool s_TestDone=false;
	if(Worker && !s_TestDone)
	{
		FILE *pFlag=fopen("keyboard-network-test","rb");
		if(pFlag)
		{
			fclose(pFlag);s_TestDone=true;
			dbg_msg("3ds/keyboard","developer transport hold begin: 25 seconds before applet");
			svcSleepThread(25000000000LL);
			dbg_msg("3ds/keyboard","developer transport hold end");
		}
	}
	SwkbdButton Button=swkbdInputText(pState,pText,Size);
	if(Worker)
	{
		Pump.m_Stop.store(true,std::memory_order_release);
		threadJoin(Worker,U64_MAX);threadFree(Worker);
		s_KeyboardNetwork.store(false,std::memory_order_release);
	}
	return Button;
}
