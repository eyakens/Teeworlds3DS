"""3DS access to the original emote selector and original network message."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
NATIVE = ROOT/"platform/3ds"
GAME = ROOT/"upstream/teeworlds-0.7.5-src/src/game/client"


class EmoteTests(unittest.TestCase):
    def test_original_selector_stays_in_front_of_aim_and_uses_original_message(self):
        source = (GAME/"components/emoticon.cpp").read_text()
        for token in ('Register("+emote"', "CNetMsg_Cl_Emoticon Msg",
                      "Msg.m_Emoticon = Emoticon", "SendPackMsg(&Msg, MSGFLAG_VITAL)",
                      "NUM_EMOTICONS", "SPRITE_OOP + i",
                      "m_WasActive && m_SelectedEmote != -1",
                      "STATE_DEMOPLAYBACK", "m_Snap.m_SpecInfo.m_Active"):
            self.assertIn(token, source)
        stack = (GAME/"gameclient.cpp").read_text().split("// build the input stack", 1)[1]
        self.assertLess(stack.index("m_Input.Add(&gs_Emoticon)"), stack.index("m_Input.Add(m_pControls)"))

    def test_touch_opens_only_from_dedicated_strip_and_releases_once(self):
        source = (NATIVE/"emote_touch.h").read_text()
        self.assertIn("Y>=208 && Y<232", source)
        self.assertIn("TouchDown && TouchHeld && Target", source)
        self.assertIn("m_Active=false;return RELEASE", source)
        tests = (NATIVE/"selftest.cpp").read_text()
        for token in ("CNativeEmoteTouch::OPEN", "CNativeEmoteTouch::RELEASE",
                      "CNativeEmoteTouch::CANCEL", "NativeEmoteTouchTarget(160,207)"):
            self.assertIn(token, tests)
        source = (NATIVE/"input.cpp").read_text()
        self.assertIn('ExecuteLineStroked(1,"+emote")', source)
        self.assertIn('ExecuteLineStroked(0,"+emote")', source)
        self.assertIn("!m_EmoteTouch.m_Active && Pad.dx", source)

    def test_cancel_discards_selection_without_sending_or_jumping(self):
        source = (GAME/"components/emoticon.cpp").read_text()
        cancel = source.split("void CEmoticon::ConNativeCancel", 1)[1].split("#endif", 1)[0]
        self.assertIn("->OnReset()", cancel)
        self.assertNotIn("->Emote(", cancel)
        source = (NATIVE/"input.cpp").read_text()
        self.assertIn('ExecuteLine("native_emote_cancel")', source)
        self.assertIn("InGame && !s_MenuDialogActive && !(Down&KEY_START)", source)
        self.assertIn("!EmoteWasActive && !m_EmoteTouch.m_Active", source)
        self.assertIn("m_SuppressHeld=true", source)


if __name__ == "__main__":
    unittest.main()
