"""Native UI adapters retain gameplay, server policy and modal ownership."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT/"platform/3ds"
MENUS = ROOT/"upstream/teeworlds-0.7.5-src/src/game/client/components/menus.cpp"


class ReadableUiTests(unittest.TestCase):
    def test_popups_use_readable_paged_text_and_original_errors(self):
        source = (NATIVE/"large_menu_popups.inc").read_text()
        for token in ("POPUP_CONNECTING", "POPUP_DISCONNECTED", "POPUP_MESSAGE",
                      "POPUP_PASSWORD", "POPUP_QUIT", "POPUP_SOUNDERROR", "POPUP_PURE",
                      "Client()->ErrorString()", "m_aMessageTopic", "m_aMessageBody",
                      "NativeText(", "HasUnsavedData()", "m_Popup=m_NextPopup"):
            self.assertIn(token, source)
        self.assertIn("Client()->MapDownloadTotalsize()", source)
        self.assertIn("clamp(Amount/(float)Total,0.f,1.f)", source)
        self.assertIn("Client()->Disconnect()", source)
        self.assertIn("Config()->m_ClSaveServerPasswords", source)

    def test_modal_input_cannot_activate_hidden_lobby_actions(self):
        source = (NATIVE/"lobby.cpp").read_text()
        modal = source.index("const bool Dialog=NativeMenuDialogActive()")
        hidden = source.index("if((Down&KEY_SELECT)", modal)
        self.assertIn("return 0;", source[modal:hidden])
        source = MENUS.read_text()
        self.assertIn("if(NativeMenuDialogActive()) return true;", source)
        source = (NATIVE/"input.cpp").read_text()
        self.assertIn("if(!Active) s_MenuDialogActive=false", source)
        self.assertIn("!s_MenuDialogActive && (Held&KEY_B)", source)
        self.assertIn("s_MenuDialogActive && !TextFocus", source)

    def test_ingame_keeps_original_actions_and_team_guards(self):
        source = (NATIVE/"large_ingame_pages.inc").read_text()
        for token in ("SendSwitchTeam(TEAM_SPECTATORS)", "SendSwitchTeam(TEAM_RED)",
                      "SendSwitchTeam(TEAM_BLUE)", "Info.m_AllowSpec",
                      "m_ServerSettings.m_TeamBalance", "!Info.m_aNotification[0]",
                      "DemoRecorder_Start", "DemoRecorder_Stop", "PAGE_PLAYERS",
                      "PAGE_SERVER_INFO", "PAGE_CALLVOTE", "PAGE_SETTINGS",
                      "PAGE_INTERNET", "AddIgnoredPlayer", "RemoveIgnoredPlayer",
                      "AddFriend", "RemoveFriend", "GetMotd()", "AddFavorite",
                      "RemoveFavorite", "m_MuteServerBroadcast"):
            self.assertIn(token, source)
        self.assertNotIn("Config()->m_ClPredict", source)

    def test_votes_retain_permissions_and_require_explicit_submission(self):
        source = (NATIVE/"large_vote_page.inc").read_text()
        for token in ("RconAuthed()", "m_KickVote", "m_KickMin", "m_SpecVote",
                      "TEAM_SPECTATORS", "PLAYERFLAG_ADMIN", "CallvoteBlockTime()",
                      "HandleCallvote(s_Kind,false)", "HandleCallvote(s_Kind,true)",
                      "AddvoteOption", "RemovevoteOption", "pVoting->Vote(1)",
                      "pVoting->Vote(-1)", "Valid && !aNotice[0]"):
            self.assertIn(token, source)
        self.assertIn("s_VoteView==3 && Authed", source)

    def test_wrap_is_bounded_and_preserves_utf8_boundaries(self):
        source = (NATIVE/"menu_text.h").read_text()
        self.assertIn("pNext-pStart>500", source)
        self.assertIn("(*pNext&0xc0)==0x80", source)
        self.assertIn("pNext-p<4", source)
        self.assertNotIn("malloc", source)
        widgets = (NATIVE/"large_menu_widgets.inc").read_text()
        self.assertIn("const float Font=38,Line=46", widgets)
        self.assertIn("Page=clamp(Page,0,Pages-1)", widgets)
        self.assertIn("NativeMenuWrap", (NATIVE/"selftest.cpp").read_text())

    def test_native_layouts_do_not_change_global_ui_or_game_rendering(self):
        source = MENUS.read_text()
        self.assertIn('#include "large_ingame_pages.inc"', source)
        self.assertIn('#include "large_menu_popups.inc"', source)
        original = ROOT/"upstream/teeworlds-0.7.5-src/src/game/client/ui.cpp"
        self.assertIn("h = 600", original.read_text())
        self.assertIn("CONF_PLATFORM_3DS", source)

    def test_online_settings_share_the_ingame_backdrop_without_double_dimming(self):
        source = MENUS.read_text()
        normal = source.split("if(m_Popup == POPUP_NONE)", 1)[1]
        backdrop = "RenderTools()->DrawUIRect(&Screen,vec4(0,0,0,.65f),CUI::CORNER_ALL,0)"
        self.assertEqual(normal.count(backdrop), 1)
        self.assertIn("if(Client()->State()==IClient::STATE_ONLINE)\n\t\t\t" + backdrop, normal)
        self.assertLess(normal.index(backdrop), normal.index("const int NativePage="))
        self.assertLess(normal.index(backdrop), normal.index('#include "large_menu_pages.inc"'))
        self.assertLess(normal.index(backdrop), normal.index("RenderSettings(MainView)"))
        self.assertNotIn(backdrop, (NATIVE/"large_ingame_pages.inc").read_text())


if __name__ == "__main__":
    unittest.main()
