import unittest
from types import SimpleNamespace
from renderer_smoke import record_http_failure, restart_completed, restart_renderer_verified, runtime_verified

class BrowserResponseTest(unittest.TestCase):
    def test_http_errors(self):
        failed = []
        for status in (200, 206, 304, 399, 400, 404, 500):
            record_http_failure(SimpleNamespace(status=status, url="/asset"), failed)
        self.assertEqual(failed, ["400 /asset", "404 /asset", "500 /asset"])

class RuntimeSelectionTest(unittest.TestCase):
    def test_requested_bundle(self):
        for asyncify in (False, True):
            with self.subTest(asyncify=asyncify):
                name = "firefight-asyncify" if asyncify else "firefight"
                other = "firefight" if asyncify else "firefight-asyncify"
                urls = ["http://localhost/" + name + ext + "?v=1"
                        for ext in (".js", ".wasm")]
                self.assertTrue(runtime_verified(urls, asyncify))
                self.assertFalse(runtime_verified(urls[:1], asyncify))
                self.assertFalse(runtime_verified(urls[1:], asyncify))
                self.assertFalse(runtime_verified(urls, not asyncify))
                self.assertFalse(runtime_verified(urls + ["http://localhost/" + other + ".js"], asyncify))
                self.assertFalse(runtime_verified(urls + ["http://localhost/" + other + ".wasm"], asyncify))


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

class RestartRendererTest(unittest.TestCase):
    def trace(self, backend):
        return ["RESTARTTRACE gameplay-present 30 backend=" + backend]

    def test_live_submissions_without_sysinfo(self):
        gpu = ["experimental native indexed GPU scene active",
               "strict indexed GPU scene active"] + self.trace("gpu-gl")
        for renderer, gl, logs in (("gpu", 1, gpu),
                                   ("cpu", 1, self.trace("cpu-gl")),
                                   ("cpu", 0, self.trace("cpu-sdl"))):
            self.assertTrue(restart_renderer_verified(logs, renderer, gl))
            self.assertTrue(restart_completed(
                RestartTraceTest().trace()[:-1] + logs, False))
        self.assertFalse(restart_renderer_verified(gpu, "cpu", 1))
        self.assertFalse(restart_renderer_verified(gpu, "gpu", 0))

    def test_missing_wrong_or_mixed_backend(self):
        for logs in ([], ["RESTARTTRACE gameplay-present 30"],
                     ["video: OpenGL driver"], self.trace("cpu-sdl"),
                     self.trace("cpu-gl") + self.trace("cpu-sdl"),
                     self.trace("cpu-gl") + ["RESTARTTRACE gameplay-present 31"]):
            self.assertFalse(restart_renderer_verified(logs, "cpu", 1))

    def test_gpu_activation_and_fallback(self):
        self.assertFalse(restart_renderer_verified(self.trace("gpu-gl"), "gpu", 1))
        gpu = ["experimental native indexed GPU scene active",
               "strict indexed GPU scene active"] + self.trace("gpu-gl")
        self.assertFalse(restart_renderer_verified(gpu + ["video: SDL renderer software"], "gpu", 1))
        self.assertFalse(restart_renderer_verified(
            self.trace("cpu-gl") + ["using the SDL renderer"], "cpu", 1))
        self.assertFalse(restart_renderer_verified(
            self.trace("cpu-gl") + ["strict indexed GPU scene active"], "cpu", 1))

if __name__ == "__main__":
    unittest.main()
