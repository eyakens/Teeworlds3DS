static int s_Kind=0,s_Index=0,s_VoteView=0,s_DetailPage=0;
static float s_FilterOffset=0,s_ReasonOffset=0,s_DescOffset=0,s_CommandOffset=0;
static char s_aDescription[64]={},s_aCommand[512]={};
CVoting *pVoting=m_pClient->m_pVoting;
const bool Authed=Client()->RconAuthed();
if(pVoting->IsVoting() && s_VoteView!=3)
{
	char aVote[1024];str_format(aVote,sizeof(aVote),"%s\nReason: %s\n%d seconds left",pVoting->VoteDescription(),pVoting->VoteReason(),max(0,pVoting->SecondsLeft()));
	NativeText(aVote,NativeRect(28,112,W-16,330),s_DetailPage,80);
	if(NativeButton(21,Localize("Yes"),NativeRect(20,478,Half,76),pVoting->TakenChoice()>0)) { pVoting->Vote(1);Action("vote-yes"); }
	if(NativeButton(22,Localize("No"),NativeRect(40+Half,478,Half,76),pVoting->TakenChoice()<0)) { pVoting->Vote(-1);Action("vote-no"); }
}
else
{
	int Count=0,SelectedID=-1,RealOption=-1;
	const char *pSelected="";
	if(s_Kind==0)
	{
		int Real=0;
		for(CVoteOptionClient *p=pVoting->m_pFirst;p;p=p->m_pNext,Real++)
		{
			if(m_aFilterString[0] && !str_find_nocase(p->m_aDescription,m_aFilterString)) continue;
			if(Count==s_Index) { pSelected=p->m_aDescription;RealOption=Real; }
			Count++;
		}
	}
	else
	{
		const int aTeams[]={TEAM_RED,TEAM_BLUE,TEAM_SPECTATORS};
		for(int Team:aTeams) for(int i=0;i<MAX_CLIENTS;i++)
		{
			if(i==Local || !m_pClient->m_aClients[i].m_Active || m_pClient->m_aClients[i].m_Team!=Team ||
				(s_Kind==2 && Team==TEAM_SPECTATORS) ||
				(s_Kind==1 && m_pClient->m_Snap.m_paPlayerInfos[i] && (m_pClient->m_Snap.m_paPlayerInfos[i]->m_PlayerFlags&PLAYERFLAG_ADMIN))) continue;
			if(Count==s_Index) { SelectedID=i;pSelected=Config()->m_ClShowsocial?m_pClient->m_aClients[i].m_aName:Localize("Player"); }
			Count++;
		}
	}
	// List changes invalidate the current candidate; never act on a stale ID.
	if(s_Index>=Count) { s_Index=max(0,Count-1);s_VoteView=0; }
	m_CallvoteSelectedOption=s_Index;m_CallvoteSelectedPlayer=SelectedID;
	char aNotice[192]={};
	if(pVoting->CallvoteBlockTime()) str_format(aNotice,sizeof(aNotice),"Wait %d seconds before calling a vote.",pVoting->CallvoteBlockTime());
	else if(s_Kind==1 && !m_pClient->m_ServerSettings.m_KickVote) str_copy(aNotice,"This server disables kick votes.",sizeof(aNotice));
	else if(s_Kind==1 && m_pClient->m_GameInfo.m_aTeamSize[TEAM_RED]+m_pClient->m_GameInfo.m_aTeamSize[TEAM_BLUE]<m_pClient->m_ServerSettings.m_KickMin)
		str_format(aNotice,sizeof(aNotice),"Kick voting requires %d players.",m_pClient->m_ServerSettings.m_KickMin);
	else if(s_Kind==2 && !m_pClient->m_ServerSettings.m_SpecVote) str_copy(aNotice,"This server disables spectator votes.",sizeof(aNotice));
	else if(m_pClient->m_aClients[Local].m_Team==TEAM_SPECTATORS) str_copy(aNotice,"Spectators cannot call a vote.",sizeof(aNotice));
	const bool Valid=s_Kind==0?RealOption>=0:SelectedID>=0;
	if(s_VoteView==2) // Readable search/reason fields, not automatic commands.
	{
		NativeLabel("Search vote options",NativeRect(28,114,W-16,48));
		CUIRect Filter=NativeRect(28,166,W-16,72);
		if(DoEditBox(m_aFilterString,&Filter,m_aFilterString,sizeof(m_aFilterString),40,&s_FilterOffset)) s_Index=0;
		NativeLabel("Reason",NativeRect(28,258,W-16,48));
		CUIRect Reason=NativeRect(28,310,W-16,72);
		DoEditBox(m_aCallvoteReason,&Reason,m_aCallvoteReason,sizeof(m_aCallvoteReason),40,&s_ReasonOffset);
		NativeLabel("Select a field, then SELECT for the keyboard.",NativeRect(28,408,W-16,48),32);
		if(NativeButton(23,Localize("Back"),NativeRect(20,478,Half,76))) s_VoteView=0;
		if(NativeButton(24,"Clear reason",NativeRect(40+Half,478,Half,76))) m_aCallvoteReason[0]=0;
	}
	else if(s_VoteView==3 && Authed)
	{
		NativeLabel("RCON: vote description",NativeRect(28,112,W-16,48));
		CUIRect Desc=NativeRect(28,160,W-16,72);
		DoEditBox(s_aDescription,&Desc,s_aDescription,sizeof(s_aDescription),40,&s_DescOffset);
		NativeLabel("RCON: vote command",NativeRect(28,244,W-16,48));
		CUIRect Command=NativeRect(28,292,W-16,72);
		DoEditBox(s_aCommand,&Command,s_aCommand,sizeof(s_aCommand),40,&s_CommandOffset);
		if(NativeButton(25,"Add option",NativeRect(20,386,Half,72)) && s_aDescription[0] && s_aCommand[0])
			pVoting->AddvoteOption(s_aDescription,s_aCommand);
		if(NativeButton(26,"Remove selected",NativeRect(40+Half,386,Half,72)) && s_Kind==0 && RealOption>=0)
			pVoting->RemovevoteOption(RealOption);
		if(NativeButton(27,"Back",NativeRect(20,478,Half,76))) s_VoteView=0;
		if(NativeButton(28,"Force selected",NativeRect(40+Half,478,Half,76)) && Valid)
		{
			HandleCallvote(s_Kind,true);m_aCallvoteReason[0]=0;Action("force-vote");
		}
	}
	else if(s_VoteView==1)
	{
		char aReview[1024];str_format(aReview,sizeof(aReview),"%s\n\n%s\nReason: %s",pSelected,aNotice[0]?aNotice:"Call this vote?",m_aCallvoteReason);
		NativeText(aReview,NativeRect(28,112,W-16,332),s_DetailPage,80);
		if(NativeButton(29,Localize("Back"),NativeRect(20,478,Half,76))) s_VoteView=0;
		if(NativeButton(30,aNotice[0]?"Unavailable":"Call vote",NativeRect(40+Half,478,Half,76)) && Valid && !aNotice[0])
		{
			HandleCallvote(s_Kind,false);m_aCallvoteReason[0]=0;s_VoteView=0;Action("call-vote");
		}
	}
	else
	{
		const char *apKinds[]={"Options","Kick","Spectate"};
		for(int i=0;i<3;i++)
			if(NativeButton(31+i,apKinds[i],NativeRect(20+i*(W+16)/3,108,(W-32)/3,72),s_Kind==i)) { s_Kind=i;s_Index=0;s_DetailPage=0; }
		NativeText(Count?pSelected:"No eligible entries.",NativeRect(28,202,W-16,170),s_DetailPage,80);
		if(NativeButton(34,"<",NativeRect(20,382,150,72))) { s_Index=max(0,s_Index-1);s_DetailPage=0; }
		if(NativeButton(35,">",NativeRect(Screen.w-170,382,150,72))) { s_Index=min(max(0,Count-1),s_Index+1);s_DetailPage=0; }
		char aCount[80];str_format(aCount,sizeof(aCount),"%d / %d",Count?s_Index+1:0,Count);
		NativeLabel(aCount,NativeRect(192,398,Screen.w-384,48));
		const float Third=(W-32)/3;
		if(NativeButton(36,"Reason / search",NativeRect(20,478,Authed?Third:Half,76))) s_VoteView=2;
		if(NativeButton(37,"Review",NativeRect(Authed?36+Third:40+Half,478,Authed?Third:Half,76)) && Valid) { s_VoteView=1;s_DetailPage=0; }
		if(Authed && NativeButton(38,"RCON",NativeRect(52+2*Third,478,Third,76))) s_VoteView=3;
	}
}
