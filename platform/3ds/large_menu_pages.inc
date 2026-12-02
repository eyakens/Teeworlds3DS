// Included inside CMenus::Render: uses the original UI, not the bottom console.
// Keep global coordinates and gameplay rendering untouched.
static CButtonContainer s_Buttons[40];
auto Rect=[](float X,float Y,float W,float H) { CUIRect R={X,Y,W,H};return R; };
auto Button=[&](int ID,const char *pText,float X,float Y,float W,float H=64.0f) {
	CUIRect R=Rect(X,Y,W,H);
	return DoButton_Menu(&s_Buttons[ID],pText,0,&R,0,CUI::CORNER_ALL,12.0f,.12f);
};
auto Label=[&](const char *pText,float X,float Y,float W,float Size) {
	CUIRect R=Rect(X,Y,W,Size+4);
	UI()->DoLabel(&R,pText,Size,CUI::ALIGN_LEFT);
};
const bool Online=Client()->State()==IClient::STATE_ONLINE;
const float Width=Screen.w;
if(Button(0,Localize("Back"),20,12,210) || m_EscapePressed)
{
	if(Online) m_GamePage=PAGE_GAME;
	else SetMenuPage(PAGE_START);
}
if(Button(1,"Desktop",Width-230,12,210)) s_NativeDesktop=true;
TextRender()->TextColor(1,1,1,1);
TextRender()->TextOutlineColor(0,0,0,.3f);

if(NativePage==PAGE_SETTINGS)
{
	static int s_Category=0;
	const char *apCategories[]={"Display","Controls","Sound","Player"};
	Label(Localize("Settings"),250,18,Width-490,44);
	if(Button(2,"<",20,88,140)) s_Category=(s_Category+3)%4;
	if(Button(3,">",Width-160,88,140)) s_Category=(s_Category+1)%4;
	Label(apCategories[s_Category],200,96,Width-400,42);
	auto Option=[&](int Row,const char *pName,int *pValue,int Low,int High,int Step) {
		float Y=166+Row*92;
		Label(pName,24,Y+16,Width-460,38);
		char aValue[32];str_format(aValue,sizeof(aValue),"%d",*pValue);
		Label(aValue,Width-284,Y+16,100,38);
		if(Button(4+Row*2,"-",Width-420,Y,110,76)) *pValue=clamp(*pValue-Step,Low,High);
		if(Button(5+Row*2,"+",Width-138,Y,110,76)) *pValue=clamp(*pValue+Step,Low,High);
	};
	auto Toggle=[&](int Row,const char *pName,int *pValue) {
		float Y=166+Row*92;
		Label(pName,24,Y+16,Width-340,38);
		if(Button(4+Row*2,*pValue?Localize("On"):Localize("Off"),Width-280,Y,252,76)) *pValue^=1;
	};
	if(s_Category==0)
	{
		Toggle(0,Localize("Show ingame HUD"),&Config()->m_ClShowhud);
		Toggle(1,Localize("Show name plates"),&Config()->m_ClNameplates);
		Toggle(2,Localize("Show FPS"),&Config()->m_ClShowfps);
		Option(3,Localize("Name plate size"),&Config()->m_ClNameplatesSize,0,100,10);
	}
	else if(s_Category==1)
	{
		Option(0,"Aim sensitivity",&Config()->m_InpMousesens,1,500,10);
		Option(1,"Menu sensitivity",&Config()->m_UiMousesens,1,500,10);
		Toggle(2,Localize("Dynamic camera"),&Config()->m_ClDynamicCamera);
		Toggle(3,Localize("Auto switch weapons"),&Config()->m_ClAutoswitchWeapons);
	}
	else if(s_Category==2)
	{
		const int OldSound=Config()->m_SndEnable;
		Toggle(0,Localize("Use sounds"),&Config()->m_SndEnable);
		const int OldMusic=Config()->m_SndMusic;
		Toggle(1,Localize("Play background music"),&Config()->m_SndMusic);
		if(OldMusic!=Config()->m_SndMusic || OldSound!=Config()->m_SndEnable) UpdateMusicState();
		Option(2,Localize("Volume"),&Config()->m_SndVolume,0,100,10);
		Toggle(3,Localize("Mute when not active"),&Config()->m_SndNonactiveMute);
	}
	else
	{
		static float s_NameOffset=0,s_ClanOffset=0;
		Label(Localize("Name"),24,166,Width-48,38);
		CUIRect Name=Rect(24,210,Width-48,64);
		if(DoEditBox(Config()->m_PlayerName,&Name,Config()->m_PlayerName,sizeof(Config()->m_PlayerName),40,&s_NameOffset))
			m_NeedRestartPlayer=true;
		Label(Localize("Clan"),24,294,Width-48,38);
		CUIRect Clan=Rect(24,338,Width-48,64);
		if(DoEditBox(Config()->m_PlayerClan,&Clan,Config()->m_PlayerClan,sizeof(Config()->m_PlayerClan),40,&s_ClanOffset))
			m_NeedRestartPlayer=true;
		Label("Skin / country / key bindings: Desktop",24,438,Width-48,32);
	}
	Label(s_Category==3?"SELECT: keyboard; name/clan apply after reconnect":"Saved in normal config; Desktop: all original options",24,552,Width-48,30);
}
else
{
	static bool s_DD=false;
	static int s_First=0;
	static char s_aSelected[NETADDR_MAXSTRSIZE]={0};
	static float s_AddressOffset=0;
	const int BrowserType=NativePage==PAGE_LAN?IServerBrowser::TYPE_LAN:IServerBrowser::TYPE_INTERNET;
	if(ServerBrowser()->GetType()!=BrowserType)
	{
		ServerBrowser()->SetType(BrowserType);
		ServerBrowser()->Refresh(BrowserType==IServerBrowser::TYPE_LAN?IServerBrowser::REFRESHFLAG_LAN:IServerBrowser::REFRESHFLAG_INTERNET);
		s_First=0;s_aSelected[0]=0;
	}
	char aMode[64];str_format(aMode,sizeof(aMode),"%s / %s",BrowserType==IServerBrowser::TYPE_LAN?"LAN":"Internet",s_DD?"DDNet EXP":"0.7");
	if(Button(2,aMode,250,12,Width-500))
	{
		s_DD=!s_DD;s_First=0;s_aSelected[0]=0;
	}
	// Use a separate filter-free list; never change the user's desktop filters.
	int Count=0;
	auto Compatible=[&](const CServerInfo *pInfo) {
		return pInfo && pInfo->m_NetAddr.type==NETTYPE_IPV4 && str_startswith(pInfo->m_aVersion,"0.7") &&
			(s_DD?NativeDDGameType(pInfo->m_aGameType):(pInfo->m_Flags&IServerBrowser::FLAG_PURE)!=0);
	};
	for(int i=0;i<ServerBrowser()->NumServers();i++) if(Compatible(ServerBrowser()->Get(i))) Count++;
	s_First=clamp(s_First,0,Count?((Count-1)/3)*3:0);
	char aStatus[128];str_format(aStatus,sizeof(aStatus),"%d servers%s",Count,ServerBrowser()->IsRefreshing()?"  (refreshing...)":"");
	Label(aStatus,24,84,Width-280,32);
	if(Button(3,Localize("Refresh"),Width-250,80,230,44))
		ServerBrowser()->Refresh(BrowserType==IServerBrowser::TYPE_LAN?IServerBrowser::REFRESHFLAG_LAN:IServerBrowser::REFRESHFLAG_INTERNET);
	int Index=0,Row=0;
	for(int i=0;i<ServerBrowser()->NumServers() && Row<3;i++)
	{
		const CServerInfo *pInfo=ServerBrowser()->Get(i);
		if(!Compatible(pInfo)) continue;
		if(Index++<s_First) continue;
		CUIRect R=Rect(20,128+Row*96,Width-40,88);
		const bool Selected=str_comp(s_aSelected,pInfo->m_aAddress)==0;
		RenderTools()->DrawUIRect(&R,Selected?vec4(.15f,.4f,.65f,.85f):vec4(0,0,0,.65f),CUI::CORNER_ALL,10);
		// Text is clipped, never scaled down to desktop-sized labels.
		CUIRect Clip=R;Clip.Margin(4,&Clip);UI()->ClipEnable(&Clip);
		Label(pInfo->m_aName,32,R.y+2,Width-64,38);
		char aDetail[192];str_format(aDetail,sizeof(aDetail),"%s | %s | %d/%d | %d ms%s",pInfo->m_aMap,pInfo->m_aGameType,pInfo->m_NumClients,pInfo->m_MaxClients,pInfo->m_Latency,(pInfo->m_Flags&IServerBrowser::FLAG_PASSWORD)?" | locked":"");
		Label(aDetail,32,R.y+46,Width-64,30);
		UI()->ClipDisable();
		if(UI()->DoButtonLogic(s_Buttons[4+Row].GetID(),&R))
		{
			str_copy(s_aSelected,pInfo->m_aAddress,sizeof(s_aSelected));
			SetServerBrowserAddress(s_aSelected);
		}
		Row++;
	}
	if(!Count) Label("No servers yet. Refresh or enter an address.",24,210,Width-48,36);
	if(Button(8,"<",20,420,150)) { s_First=max(0,s_First-3);s_aSelected[0]=0; }
	if(Button(9,">",Width-170,420,150)) { s_First=min(Count?((Count-1)/3)*3:0,s_First+3);s_aSelected[0]=0; }
	char aPage[64];str_format(aPage,sizeof(aPage),"%d / %d",Count?s_First/3+1:0,(Count+2)/3);
	Label(aPage,190,432,200,38);
	if(Button(10,BrowserType==IServerBrowser::TYPE_LAN?"Internet":"LAN",Width/2,420,210))
	{
		if(Online) m_GamePage=BrowserType==IServerBrowser::TYPE_LAN?PAGE_INTERNET:PAGE_LAN;
		else SetMenuPage(BrowserType==IServerBrowser::TYPE_LAN?PAGE_INTERNET:PAGE_LAN);
	}
	char *pAddress=BrowserType==IServerBrowser::TYPE_LAN?Config()->m_UiServerAddressLan:Config()->m_UiServerAddress;
	CUIRect Address=Rect(20,500,Width-330,64);
	DoEditBox(pAddress,&Address,pAddress,64,36,&s_AddressOffset);
	if(Button(11,Localize("Connect"),Width-290,500,270))
	{
		NativeDDPrepareConnect(s_DD);
		Client()->Connect(pAddress);
	}
}
