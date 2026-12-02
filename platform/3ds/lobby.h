#ifndef TEEWORLDS_3DS_LOBBY_H
#define TEEWORLDS_3DS_LOBBY_H
#include <3ds.h>

class IClient;
class IConsole;
class IServerBrowser;
class IStorage;

class CNativeLobby
{
	enum { HOME, SERVERS, GAME, CONNECTING, ORIGINAL, DISCONNECT_CONFIRM, ROWS=5 };
	IClient *m_pClient=nullptr;
	IConsole *m_pConsole=nullptr;
	IServerBrowser *m_pBrowser=nullptr;
	IStorage *m_pStorage=nullptr;
	int m_Page=HOME,m_LastState=-1,m_Selected=-1,m_LastLoggedPage=-1;
	int m_aRows[ROWS];
	u64 m_LastDraw=0,m_LastScroll=0;
	bool m_CstickAvailable=false;
	bool m_DDMode=false;
	int m_LastTextFocus=-1;
	char m_aLastServer[256]={0},m_aError[128]={0};
	bool IsCompatible(int Index) const;
	int FindServer(int Start,int Direction) const;
	void Draw();
	void Browse();
	void AddressKeyboard();
	void Connect(const char *pAddress);
public:
	enum { CAPTURE=1, ESCAPE=2, SUPPRESS=4 };
	void Init(IClient *pClient,IConsole *pConsole,IServerBrowser *pBrowser,IStorage *pStorage,bool CstickAvailable=false);
	unsigned Update(u32 Held,u32 Down,const touchPosition &Touch,const circlePosition &Pad,bool OriginalMenuActive);
};

#endif
