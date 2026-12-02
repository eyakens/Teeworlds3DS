// Native layouts for the original online menu. Actions still use the original
// client/team/voting APIs and server restrictions; no game-world zoom.
static int s_SubPage=0,s_LastGamePage=-1,s_TextPage=0;
if(s_LastGamePage!=m_GamePage)
{
	s_SubPage=0;s_TextPage=0;s_LastGamePage=m_GamePage;
	dbg_msg("3ds/menu","large ingame page=%d",m_GamePage);
}
const float W=Screen.w-40,Half=(W-20)/2;
const int Local=m_pClient->m_LocalClientID;
const bool HasLocal=Local>=0 && Local<MAX_CLIENTS;
auto Action=[&](const char *pName) { dbg_msg("3ds/menu","ingame action=%s",pName); };
auto Home=[&]() { m_GamePage=PAGE_GAME;s_SubPage=0;s_TextPage=0;UI()->SetActiveItem(0); };
const char *pHeading=m_GamePage==PAGE_PLAYERS?Localize("Players"):
	m_GamePage==PAGE_SERVER_INFO?Localize("Server info"):
	m_GamePage==PAGE_CALLVOTE?Localize("Vote"):Localize("Game menu");
NativeLabel(pHeading,NativeRect(250,22,Screen.w-500,58),46);
if(NativeButton(0,m_GamePage==PAGE_GAME && s_SubPage==0?Localize("Resume"):Localize("Back"),NativeRect(20,12,210,76)))
{
	if(m_GamePage==PAGE_GAME && !s_SubPage) { SetActive(false);Action("resume"); }
	else { Home();Action("back"); }
}
if(NativeButton(1,Localize("Quit"),NativeRect(Screen.w-230,12,210,76))) m_Popup=POPUP_QUIT;

if(m_GamePage==PAGE_GAME)
{
	if(s_SubPage==2) // Explicit server-disconnect confirmation, not application exit.
	{
		NativeText("Disconnect from this server?\nThe application will stay open.",NativeRect(28,116,W-16,310),s_TextPage,80);
		if(NativeButton(2,Localize("Cancel"),NativeRect(20,478,Half,80))) Home();
		if(NativeButton(3,Localize("Disconnect"),NativeRect(40+Half,478,Half,80)))
		{
			Home();Client()->Disconnect();Action("disconnect");
		}
	}
	else if(s_SubPage==1 && HasLocal)
	{
		CSwitchTeamInfo Info={{0}};GetSwitchTeamInfo(&Info);
		const int Team=m_pClient->m_aClients[Local].m_Team;
		if(NativeButton(2,Team==TEAM_SPECTATORS?Localize("Spectating"):Localize("Spectate"),NativeRect(20,112,Half,84),Team==TEAM_SPECTATORS) &&
			Team!=TEAM_SPECTATORS && Info.m_AllowSpec)
		{
			m_pClient->SendSwitchTeam(TEAM_SPECTATORS);SetActive(false);Action("spectate");
		}
		if(m_pClient->m_GameInfo.m_GameFlags&GAMEFLAG_TEAMS)
		{
			int Red=m_pClient->m_GameInfo.m_aTeamSize[TEAM_RED]+(Team!=TEAM_RED);
			int Blue=m_pClient->m_GameInfo.m_aTeamSize[TEAM_BLUE]-(Team==TEAM_BLUE);
			bool BlockRed=m_pClient->m_ServerSettings.m_TeamBalance && Red-Blue>=NUM_TEAMS;
			if(NativeButton(3,Team==TEAM_RED?Localize("Joined red"):Localize("Join red"),NativeRect(40+Half,112,Half,84),Team==TEAM_RED) &&
				Team!=TEAM_RED && !Info.m_aNotification[0] && !BlockRed)
			{
				m_pClient->SendSwitchTeam(TEAM_RED);SetActive(false);Action("join-red");
			}
			Red=m_pClient->m_GameInfo.m_aTeamSize[TEAM_RED]-(Team==TEAM_RED);
			Blue=m_pClient->m_GameInfo.m_aTeamSize[TEAM_BLUE]+(Team!=TEAM_BLUE);
			bool BlockBlue=m_pClient->m_ServerSettings.m_TeamBalance && Blue-Red>=NUM_TEAMS;
			if(NativeButton(4,Team==TEAM_BLUE?Localize("Joined blue"):Localize("Join blue"),NativeRect(20,216,Half,84),Team==TEAM_BLUE) &&
				Team!=TEAM_BLUE && !Info.m_aNotification[0] && !BlockBlue)
			{
				m_pClient->SendSwitchTeam(TEAM_BLUE);SetActive(false);Action("join-blue");
			}
		}
		else if(NativeButton(3,Team==TEAM_RED?Localize("Joined"):Localize("Join"),NativeRect(40+Half,112,Half,84),Team==TEAM_RED) &&
			Team!=TEAM_RED && !Info.m_aNotification[0])
		{
			m_pClient->SendSwitchTeam(TEAM_RED);SetActive(false);Action("join");
		}
		bool Recording=DemoRecorder()->IsRecording();
		if(NativeButton(5,Recording?Localize("Stop record"):Localize("Record"),NativeRect(40+Half,216,Half,84),Recording))
		{
			if(Recording) Client()->DemoRecorder_Stop();
			else Client()->DemoRecorder_Start("demo",true);
			Action("record-toggle");
		}
		NativeText(Info.m_aNotification[0]?Info.m_aNotification:"Team changes follow the server's rules.\nRecording uses your SD card.",
			NativeRect(28,332,W-16,220),s_TextPage,80);
	}
	else
	{
		const char *apLabels[]={Localize("Resume"),Localize("Team / record"),Localize("Players"),Localize("Server info"),
			Localize("Vote"),Localize("Settings"),Localize("Servers"),Localize("Disconnect")};
		for(int i=0;i<8;i++)
		{
			if(!NativeButton(2+i,apLabels[i],NativeRect(20+(i%2)*(Half+20),108+(i/2)*106,Half,86))) continue;
			if(i==0) { SetActive(false);Action("resume"); }
			else if(i==1) { s_SubPage=1;s_TextPage=0;Action("teams"); }
			else if(i==2) { m_GamePage=PAGE_PLAYERS;Action("players"); }
			else if(i==3) { m_GamePage=PAGE_SERVER_INFO;Action("server-info"); }
			else if(i==4) { m_GamePage=PAGE_CALLVOTE;Action("vote"); }
			else if(i==5) { m_GamePage=PAGE_SETTINGS;Action("settings"); }
			else if(i==6) { m_GamePage=PAGE_INTERNET;Action("servers"); }
			else { s_SubPage=2;s_TextPage=0;Action("disconnect-confirm"); }
		}
	}
}
else if(m_GamePage==PAGE_PLAYERS)
{
	static int s_First=0;
	int aIDs[MAX_CLIENTS],Count=0;
	const int aTeams[]={TEAM_RED,TEAM_BLUE,TEAM_SPECTATORS};
	for(int Team:aTeams) for(int i=0;i<MAX_CLIENTS;i++)
		if(i!=Local && m_pClient->m_aClients[i].m_Active && m_pClient->m_aClients[i].m_Team==Team) aIDs[Count++]=i;
	s_First=clamp(s_First,0,Count?((Count-1)/2)*2:0);
	for(int Row=0;Row<2 && s_First+Row<Count;Row++)
	{
		const int ID=aIDs[s_First+Row];auto &Player=m_pClient->m_aClients[ID];
		const float Y=112+Row*174;
		char aName[160];str_format(aName,sizeof(aName),"%s%s",Config()->m_ClShowsocial?Player.m_aName:Localize("Player"),
			Player.m_Team==TEAM_SPECTATORS?" (spectator)":"");
		NativeLabel(aName,NativeRect(28,Y,W-16,48),40);
		char aClan[128];str_format(aClan,sizeof(aClan),Config()->m_ClShowUserId?"%s  [ID %d]":"%s",Config()->m_ClShowsocial?Player.m_aClan:"",ID);
		NativeLabel(aClan,NativeRect(28,Y+46,W-16,42),32);
		const bool Filtered=Config()->m_ClFilterchat==2 || (Config()->m_ClFilterchat==1 && !Player.m_Friend);
		if(NativeButton(10+Row*2,Filtered?"Chat filtered":Player.m_ChatIgnore?"Unmute":"Mute",NativeRect(20,Y+90,Half,72),Filtered || Player.m_ChatIgnore) && !Filtered)
		{
			if(Player.m_ChatIgnore) m_pClient->Blacklist()->RemoveIgnoredPlayer(Player.m_aName,Player.m_aClan);
			else m_pClient->Blacklist()->AddIgnoredPlayer(Player.m_aName,Player.m_aClan);
			Player.m_ChatIgnore^=1;Action("mute-toggle");
		}
		if(NativeButton(11+Row*2,Player.m_Friend?"Remove friend":"Add friend",NativeRect(40+Half,Y+90,Half,72),Player.m_Friend))
		{
			if(Player.m_Friend) m_pClient->Friends()->RemoveFriend(Player.m_aName,Player.m_aClan);
			else m_pClient->Friends()->AddFriend(Player.m_aName,Player.m_aClan);
			Player.m_Friend^=1;Action("friend-toggle");
		}
	}
	if(!Count) NativeLabel("No other players connected.",NativeRect(28,180,W-16,60));
	if(NativeButton(14,"<",NativeRect(20,478,150,76))) s_First=max(0,s_First-2);
	if(NativeButton(15,">",NativeRect(Screen.w-170,478,150,76))) s_First=min(Count?((Count-1)/2)*2:0,s_First+2);
	char aPage[64];str_format(aPage,sizeof(aPage),"%d players   %d / %d",Count,Count?s_First/2+1:0,(Count+1)/2);
	NativeLabel(aPage,NativeRect(192,492,Screen.w-384,48));
}
else if(m_GamePage==PAGE_SERVER_INFO)
{
	static int s_InfoTab=0;
	CServerInfo Info;Client()->GetServerInfo(&Info);
	const char *apTabs[]={"Server","Game","MOTD"};
	for(int i=0;i<3;i++)
		if(NativeButton(16+i,apTabs[i],NativeRect(20+i*(W+16)/3,108,(W-32)/3,72),s_InfoTab==i)) { s_InfoTab=i;s_TextPage=0; }
	char aInfo[1024];
	if(s_InfoTab==0)
		str_format(aInfo,sizeof(aInfo),"%s\nAddress: %s\nVersion: %s\nPing: %d ms\nPassword: %s",Info.m_aName,Info.m_aHostname,Info.m_aVersion,
			m_pClient->m_Snap.m_pLocalInfo?m_pClient->m_Snap.m_pLocalInfo->m_Latency:0,(Info.m_Flags&IServerBrowser::FLAG_PASSWORD)?"Yes":"No");
	else
		str_format(aInfo,sizeof(aInfo),"Map: %s\nGame type: %s\nDifficulty: %s\nScore limit: %d\nTime limit: %d\nPlayers: %d / %d",
			Info.m_aMap,Info.m_aGameType,Info.m_ServerLevel==CServerInfo::LEVEL_CASUAL?"Casual":Info.m_ServerLevel==CServerInfo::LEVEL_COMPETITIVE?"Competitive":"Normal",
			m_pClient->m_GameInfo.m_ScoreLimit,m_pClient->m_GameInfo.m_TimeLimit,m_pClient->m_GameInfo.m_NumPlayers,Info.m_MaxClients);
	NativeText(s_InfoTab==2?m_pClient->m_pMotd->GetMotd():aInfo,NativeRect(28,202,W-16,258),s_TextPage,80);
	if(NativeButton(19,Info.m_Favorite?"Favorite: On":"Favorite: Off",NativeRect(20,478,Half,76),Info.m_Favorite))
	{
		if(Info.m_Favorite) ServerBrowser()->RemoveFavorite(&Info);else ServerBrowser()->AddFavorite(&Info);
		Action("favorite-toggle");
	}
	if(NativeButton(20,m_pClient->m_MuteServerBroadcast?"Broadcasts: Off":"Broadcasts: On",NativeRect(40+Half,478,Half,76)))
	{
		m_pClient->m_MuteServerBroadcast^=1;Action("broadcast-toggle");
	}
}
else if(m_GamePage==PAGE_CALLVOTE && HasLocal)
{
#include "large_vote_page.inc"
}
NativeLabel("Circle Pad / touch: pointer   R: click   START: lower menu",NativeRect(24,566,Screen.w-48,30),28);
