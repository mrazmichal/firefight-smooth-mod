"""Synthetic infrastructure tests. Never use these traces as hardware evidence."""
import copy
import json
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path
from renderer_verify import compare, COUNTERS
from renderer_benchmark import benchmark

CONDITIONS = dict(mode="parity", scene="synthetic", input_sha256="a"*64,
                  drawable_width=1920, drawable_height=1080, scale=1, smooth=0,
                  fill=0, cadence=1, vsync=False, warmup_ticks=10,
                  first_tick=11, last_tick=13, capture_points=["11:0", "13:0"])

def trace(backend, conditions):
    frames = [dict(tick=t, checksum=str(t), frame_ms=2.0,
                   **{k: int(k == "draw_calls") for k in COUNTERS})
              for t in range(11, 14)]
    return dict(synthetic=True, actual_backend=backend, fallback=False, strict=True,
                gpu_gameplay=backend == "gpu", hardware={"fixture": "NOT REAL HARDWARE"},
                conditions=conditions, frames=frames,
                captures={k: dict(indexed_sha256="b"*64, rgba_sha256="c"*64)
                          for k in conditions["capture_points"]})

def adapter():
    if sys.argv[2] == "capabilities":
        print(json.dumps(dict(cpu=True, gpu_gameplay=True, strict_gpu=True, trace_v1=True)))
        return
    args = dict(zip(sys.argv[3::2], sys.argv[4::2]))
    data = trace(args["--backend"], json.loads(Path(args["--conditions"]).read_text()))
    Path(args["--trace"]).write_text(json.dumps(data))

class Tests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.root = Path(self.temp.name)
        self.cpu = trace("cpu", copy.deepcopy(CONDITIONS))
        self.gpu = trace("gpu", copy.deepcopy(CONDITIONS))

    def check(self, allow=True):
        for name, data in (("cpu", self.cpu), ("gpu", self.gpu)):
            (self.root / name).write_text(json.dumps(data))
        return compare(self.root / "cpu", self.root / "gpu", allow_synthetic=allow)

    def test_positive(self):
        self.assertEqual(self.check()["status"], "synthetic-pass")

    def test_mock_rejected_by_default(self):
        with self.assertRaises(ValueError):
            self.check(False)

    def test_negative_cases(self):
        for key, value in (("actual_backend", "cpu"), ("strict", False), ("fallback", True),
                           ("gpu_gameplay", False), ("hardware", {"different": True})):
            with self.subTest(key=key):
                self.gpu = trace("gpu", copy.deepcopy(CONDITIONS))
                self.gpu[key] = value
                with self.assertRaises(ValueError):
                    self.check()

    def test_frame_failures(self):
        for key, value in (("checksum", "wrong"), ("whole_frame_uploads", 1),
                           ("whole_frame_readbacks", 1), ("draw_calls", 0), ("frame_ms", -1)):
            with self.subTest(key=key):
                self.gpu = trace("gpu", copy.deepcopy(CONDITIONS))
                self.gpu["frames"][1][key] = value
                with self.assertRaises(ValueError):
                    self.check()

    def test_missing_tick_both(self):
        for data in (self.cpu, self.gpu):
            data["frames"].pop(1)
        with self.assertRaises(ValueError):
            self.check()

    def test_missing_capture_both(self):
        for data in (self.cpu, self.gpu):
            data["captures"].pop("13:0")
        with self.assertRaises(ValueError):
            self.check()

    def test_rgba_mismatch(self):
        self.gpu["captures"]["11:0"]["rgba_sha256"] = "d"*64
        with self.assertRaises(ValueError):
            self.check()

    def test_benchmark(self):
        result = benchmark([sys.executable, __file__, "adapter"], CONDITIONS, self.root, 3,
                           allow_synthetic=True)
        self.assertEqual(result["status"], "synthetic-pass")
        self.assertEqual(len(result["runs"]), 3)

if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "adapter":
        adapter()
    else:
        unittest.main()
