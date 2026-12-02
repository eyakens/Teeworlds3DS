"""Portable checks included in the clean public source snapshot."""
import hashlib
import json
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]


class PublicReleaseTests(unittest.TestCase):
    def test_git_attributes_preserve_exact_resource_bytes(self):
        attributes = (ROOT/".gitattributes").read_text()
        self.assertIn("* -text", attributes)

    def test_clean_parallel_build_declares_generated_source_outputs(self):
        make = (ROOT/"Makefile").read_text()
        self.assertIn("$(BUILD)/generated/.stamp $(GEN_CPP)", make)
        self.assertIn("$(BUILD)/generated/nethash.cpp &:", make)
        self.assertIn("@touch $(BUILD)/generated/.stamp", make)

    def test_original_source_lock_and_protocol_are_preserved(self):
        lock = json.loads((ROOT/"upstream/source-lock.json").read_text())
        self.assertGreater(len(lock["unchanged_files_sha256"]), 800)
        for name, expected in lock["unchanged_files_sha256"].items():
            with self.subTest(name=name):
                self.assertEqual(hashlib.sha256((ROOT/"upstream/teeworlds-0.7.5-src"/name).read_bytes()).hexdigest(), expected)
        release = json.loads((ROOT/"release.json").read_text())
        self.assertEqual(release["network_version"], "0.7 802f1be60a05665f")
        self.assertEqual(release["title_id"], "000400000F7E5100")
        self.assertEqual(release["product_code"], "CTR-P-TW3D")

    def test_mit_scope_does_not_relicense_upstream(self):
        self.assertIn("Copyright (c) 2026 eyakens", (ROOT/"LICENSE").read_text())
        self.assertIn("does not replace any upstream license", (ROOT/"LICENSE_SCOPE.md").read_text())
        self.assertTrue((ROOT/"upstream/teeworlds-0.7.5-src/license.txt").is_file())
        self.assertEqual(json.loads((ROOT/"release.json").read_text())["port_license"], "MIT")

    def test_quick_kill_is_online_menu_only_and_uses_original_command(self):
        source = (ROOT/"platform/3ds/lobby.cpp").read_text()
        start = source.index('m_pConsole->ExecuteLine("kill")')
        home = source.rfind("else if(m_Page==HOME)", 0, start)
        branch = source[home:source.index("else if(m_Page==SERVERS)", start)]
        self.assertIn("State==IClient::STATE_ONLINE && !(Down&KEY_START)", branch)
        self.assertIn("(Down&KEY_R)", branch)
        self.assertIn("Touch.py>=136 && Touch.py<152", branch)
        self.assertIn("Result|=SUPPRESS", branch)
        self.assertIn("if(OriginalMenuActive) Result|=ESCAPE", branch)
        self.assertEqual(source.count('ExecuteLine("kill")'), 1)
        client = (ROOT/"upstream/teeworlds-0.7.5-src/src/game/client/gameclient.cpp").read_text()
        self.assertIn("pClient->SendKill()", client)
        self.assertIn("CNativeLobby::SUPPRESS", (ROOT/"platform/3ds/input.cpp").read_text())


if __name__ == "__main__":
    unittest.main()
