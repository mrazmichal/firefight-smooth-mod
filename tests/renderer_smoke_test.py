import unittest
from renderer_smoke import restart_completed

class RestartTraceTest(unittest.TestCase):
    def trace(self, death=False):
        return ["RESTARTTRACE " + x for x in [
            "autostart", "test-death 120" if death else "test-request 120",
            "reason 2" if death else "reason 1", "begin 121",
            "restored 0", "gameplay-present 30"]]

    def test_success(self):
        for death in (False, True):
            self.assertTrue(restart_completed(self.trace(death), death))
            self.assertFalse(restart_completed(self.trace(death), not death))

    def test_missing(self):
        for i in range(6):
            logs = self.trace()
            del logs[i]
            self.assertFalse(restart_completed(logs, False))

    def test_wrong_order(self):
        logs = self.trace()
        logs[4], logs[5] = logs[5], logs[4]
        self.assertFalse(restart_completed(logs, False))
        logs = self.trace()
        logs.insert(4, "RESTARTTRACE gameplay-present 2")
        self.assertFalse(restart_completed(logs, False))

    def test_wrong_reason(self):
        logs = self.trace(True)
        logs[2] = "RESTARTTRACE reason 1"
        self.assertFalse(restart_completed(logs, True))

    def test_noise(self):
        self.assertTrue(restart_completed(["unrelated"] + self.trace() + ["other"], False))

if __name__ == "__main__":
    unittest.main()
