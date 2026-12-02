// Common runtime dialogs use fixed readable text and paginated bodies.
// Destructive editor/skin/demo workflows keep their original handlers.
const bool NativePopup=m_Popup==POPUP_CONNECTING || m_Popup==POPUP_MESSAGE ||
	m_Popup==POPUP_DISCONNECTED || m_Popup==POPUP_PURE || m_Popup==POPUP_SOUNDERROR ||
	m_Popup==POPUP_PASSWORD || m_Popup==POPUP_QUIT;
NativeSetMenuDialogActive(NativePopup);
if(NativePopup)
{
	static int s_LastPopup=-1,s_BodyPage=0;
	static char s_aPreviousBody[1200]={};
	if(s_LastPopup!=m_Popup) { s_BodyPage=0;s_LastPopup=m_Popup;dbg_msg("3ds/menu","large popup=%d",m_Popup); }
	CUIRect Panel=NativeRect(20,20,Screen.w-40,560);
	RenderTools()->DrawUIRect(&Panel,vec4(0,0,0,.90f),CUI::CORNER_ALL,16);
	const float W=Screen.w-80;
	const bool Cancel=m_EscapePressed;
	if(m_Popup==POPUP_CONNECTING)
	{
		const int Total=Client()->MapDownloadTotalsize(),Amount=Client()->MapDownloadAmount();
		NativeLabel(Total>0?Localize("Downloading map"):Localize("Connecting to"),NativeRect(40,36,W,60),48);
		char aBody[512];
		str_format(aBody,sizeof(aBody),"%s\n%s",Client()->ServerAddress(),
			Total>0?Client()->MapDownloadName():Localize("Waiting for the server..."));
		NativeText(aBody,NativeRect(40,112,W,220),s_BodyPage,70);
		if(Total>0)
		{
			const float Progress=clamp(Amount/(float)Total,0.f,1.f);
			char aProgress[128];str_format(aProgress,sizeof(aProgress),"%d%%   %d / %d KiB",int(100*Progress),Amount/1024,Total/1024);
			NativeLabel(aProgress,NativeRect(40,340,W,50));
			CUIRect Bar=NativeRect(40,404,W,28);
			RenderTools()->DrawUIRect(&Bar,vec4(1,1,1,.15f),CUI::CORNER_ALL,8);
			Bar.w*=Progress;if(Bar.w>0) RenderTools()->DrawUIRect(&Bar,vec4(.3f,.7f,1,1),CUI::CORNER_ALL,8);
		}
		if(NativeButton(60,Localize("Abort"),NativeRect(40,478,W,80)) || Cancel || m_EnterPressed)
		{
			Client()->Disconnect();m_Popup=POPUP_NONE;dbg_msg("3ds/menu","connection aborted");
		}
	}
	else if(m_Popup==POPUP_PASSWORD)
	{
		NativeLabel(Localize("Password required"),NativeRect(40,36,W,60),48);
		NativeLabel("SELECT: keyboard   A: retry   B: cancel",NativeRect(40,112,W,48),34);
		static float s_Offset=0;
		CUIRect Edit=NativeRect(40,180,W,76);
		DoEditBox(Config()->m_Password,&Edit,Config()->m_Password,sizeof(Config()->m_Password),40,&s_Offset,true);
		CServerInfo Server={0};str_copy(Server.m_aHostname,m_aPasswordPopupServerAddress,sizeof(Server.m_aHostname));
		ServerBrowser()->UpdateFavoriteState(&Server);
		const int Value=Server.m_Favorite?1:2;
		if(NativeButton(61,Config()->m_ClSaveServerPasswords==Value?"Save password: On":"Save password: Off",NativeRect(40,286,W,76)))
			Config()->m_ClSaveServerPasswords=Config()->m_ClSaveServerPasswords==Value?0:Value;
		NativeLabel(Server.m_Favorite?"Saved with this favorite":"Saving also adds this server to favorites",NativeRect(40,376,W,60),34);
		if(NativeButton(62,Localize("Abort"),NativeRect(40,478,(W-20)/2,80)) || Cancel)
		{
			m_Popup=POPUP_NONE;m_aPasswordPopupServerAddress[0]=0;
		}
		else if(NativeButton(63,Localize("Try again"),NativeRect(60+(W-20)/2,478,(W-20)/2,80)) || m_EnterPressed)
		{
			Client()->Connect(Server.m_aHostname);m_aPasswordPopupServerAddress[0]=0;
		}
	}
	else
	{
		const bool Quit=m_Popup==POPUP_QUIT;
		const char *pTitle=Quit?Localize("Quit"):m_Popup==POPUP_MESSAGE?Localize("Message"):
			m_Popup==POPUP_SOUNDERROR?Localize("Sound error"):Localize("Disconnected");
		char aBody[1200];
		if(Quit) str_format(aBody,sizeof(aBody),"%s%s",Localize("Are you sure that you want to quit?"),
			m_pClient->Editor()->HasUnsavedData()?"\n\nThere is an unsaved map in the editor. Save it before quitting.":"");
		else if(m_Popup==POPUP_MESSAGE) str_format(aBody,sizeof(aBody),"%s\n\n%s",m_aMessageTopic,m_aMessageBody);
		else str_copy(aBody,m_Popup==POPUP_DISCONNECTED?Client()->ErrorString():
			m_Popup==POPUP_SOUNDERROR?Localize("The audio device couldn't be initialised."):
			Localize("The server is running a non-standard tuning on a pure game type."),sizeof(aBody));
		if(str_comp(s_aPreviousBody,aBody)) { str_copy(s_aPreviousBody,aBody,sizeof(s_aPreviousBody));s_BodyPage=0; }
		NativeLabel(pTitle,NativeRect(40,36,W,60),48);
		NativeText(aBody,NativeRect(40,112,W,338),s_BodyPage,70);
		if(Quit)
		{
			if(NativeButton(62,Localize("No"),NativeRect(40,478,(W-20)/2,80)) || Cancel)
			{
				m_Popup=POPUP_NONE;dbg_msg("3ds/menu","quit cancelled");
			}
			else if(NativeButton(63,Localize("Yes"),NativeRect(60+(W-20)/2,478,(W-20)/2,80)) || m_EnterPressed)
				Client()->Quit();
		}
		else if(NativeButton(60,m_Popup==POPUP_MESSAGE && TextRender()->TextWidth(0,40,m_aMessageButton,-1,-1)<W-24?m_aMessageButton:Localize("Ok"),NativeRect(40,478,W,80)) || Cancel || m_EnterPressed)
		{
			m_Popup=m_NextPopup;dbg_msg("3ds/menu","popup acknowledged");
		}
	}
	NativeSetMenuDialogActive(m_Popup!=POPUP_NONE);
	if(m_Popup==POPUP_NONE) UI()->SetActiveItem(0);
	return 0;
}
