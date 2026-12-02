// Local menu coordinates only: the original 600-unit UI/pointer space stays.
static CButtonContainer s_NativeWidgets[96];
auto NativeRect=[](float X,float Y,float W,float H) { CUIRect R={X,Y,W,H};return R; };
auto NativeLabel=[&](const char *pText,CUIRect R,float Size=38.0f) {
	UI()->ClipEnable(&R);
	UI()->DoLabel(&R,pText,Size,CUI::ALIGN_LEFT);
	UI()->ClipDisable();
};
auto NativeButton=[&](int ID,const char *pText,CUIRect R,bool Checked=false) {
	float Fade=ButtonFade(&s_NativeWidgets[ID],.3f,Checked)/.3f;
	RenderTools()->DrawUIRect(&R,mix(vec4(0,0,0,.78f),vec4(.16f,.38f,.60f,.95f),Fade),CUI::CORNER_ALL,10);
	CUIRect Label=R;Label.VMargin(12,&Label);Label.HMargin((R.h-40)/2,&Label);
	UI()->ClipEnable(&Label);
	UI()->DoLabel(&Label,pText,40,CUI::ALIGN_CENTER);
	UI()->ClipDisable();
	return UI()->DoButtonLogic(s_NativeWidgets[ID].GetID(),&R)!=0;
};
auto NativeText=[&](const char *pText,CUIRect R,int &Page,int ID) {
	const float Font=38,Line=46;
	const int Rows=max(1,int((R.h-88)/Line));
	auto Measure=[&](const char *p,int Len) { return TextRender()->TextWidth(0,Font,p,Len,-1); };
	const int Count=NativeMenuWrap(pText,R.w,Measure,[](const char *,int,int) {});
	const int Pages=max(1,(Count+Rows-1)/Rows);
	Page=clamp(Page,0,Pages-1);
	NativeMenuWrap(pText,R.w,Measure,[&](const char *p,int Len,int Row) {
		if(Row/Rows!=Page) return;
		char aLine[512];str_copy(aLine,p,min(int(sizeof(aLine)),Len+1));
		NativeLabel(aLine,NativeRect(R.x,R.y+(Row%Rows)*Line,R.w,Line),Font);
	});
	if(Pages>1)
	{
		float Y=R.y+R.h-72;
		if(NativeButton(ID,"<",NativeRect(R.x,Y,150,72))) Page=max(0,Page-1);
		if(NativeButton(ID+1,">",NativeRect(R.x+R.w-150,Y,150,72))) Page=min(Pages-1,Page+1);
		char aPage[48];str_format(aPage,sizeof(aPage),"%d / %d",Page+1,Pages);
		NativeLabel(aPage,NativeRect(R.x+170,Y+12,R.w-340,48));
	}
};
TextRender()->TextColor(1,1,1,1);
TextRender()->TextOutlineColor(0,0,0,.6f);
