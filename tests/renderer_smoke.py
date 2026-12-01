"""Desktop presentation and browser demo smoke; neither proves GPU gameplay."""
import argparse
import json
import subprocess
import tempfile
import re
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]

def desktop(exe):
    with tempfile.TemporaryDirectory() as pref:
        settings = Path(pref) / "settings.ini"
        settings.write_text("[Mods]\nfullscreen=dword:1\n", encoding="utf-8")
        p = subprocess.run([str(exe.resolve()), "--data", str(ROOT / "data"), "--pref", pref,
                            "--fast", "--demo", "level1", "--gl", "1", "--fullscreen", "0"],
                           capture_output=True, text=True, errors="replace", timeout=240)
        log = p.stdout + p.stderr
        print(log)
        if p.returncode or "in sync to the end" not in log or "video: OpenGL " not in log:
            raise RuntimeError("desktop GL presentation demo failed")
        if "using the SDL renderer" in log or "video: SDL renderer" in log:
            raise RuntimeError("desktop GL presentation fallback")
        if not re.search(r"video: OpenGL [^\n]+, window", log):
            raise RuntimeError("desktop windowed startup override not applied")
        if "fullscreen=dword:1" not in settings.read_text(encoding="utf-8"):
            raise RuntimeError("desktop windowed startup override was persisted")

def record_http_failure(response, failed):
    """HTTP errors are responses, not Playwright requestfailed events."""
    if response.status >= 400:
        failed.append(f"{response.status} {response.url}")


def runtime_verified(urls, asyncify):
    """Require the requested JS loader and WASM, never its alternative."""
    from urllib.parse import urlsplit
    names = {urlsplit(url).path.rsplit("/", 1)[-1] for url in urls}
    expected = "firefight-asyncify" if asyncify else "firefight"
    other = "firefight" if asyncify else "firefight-asyncify"
    return ({expected + ".js", expected + ".wasm"} <= names and
            not ({other + ".js", other + ".wasm"} & names))


def browser(url, engine, asyncify, restart=False):
    from playwright.sync_api import sync_playwright
    with sync_playwright() as p:
        instance = getattr(p, engine).launch(headless=True)
        try:
            page = instance.new_page()
            logs, errors, failed = [], [], []
            page.on("console", lambda m: logs.append(m.text))
            page.on("pageerror", lambda e: errors.append(str(e)))
            loaded = []
            def record_response(response):
                record_http_failure(response, failed)
                if 200 <= response.status < 400:
                    loaded.append(response.url)
            page.on("response", record_response)
            page.on("requestfailed", lambda r: failed.append(r.url))
            page.goto(url.rstrip("/") + "/?demo=level1&fast&gl=1" + ("&asyncify" if asyncify else ""))
            if not asyncify and not page.evaluate("typeof WebAssembly.Suspending === 'function'"):
                print("UNAVAILABLE: JSPI unsupported")
                return 77
            page.wait_for_function("document.querySelector('#status').textContent === 'Ready'", timeout=120000)
            if errors or failed:
                raise RuntimeError("browser failed before Ready: " + str(errors + failed))
            if not runtime_verified(loaded, asyncify):
                raise RuntimeError("requested WASM runtime not proven: " + str(loaded))
            page.locator("#play").click(timeout=120000)
            page.wait_for_function("document.querySelector('#screen').hidden", timeout=120000)
            page.wait_for_function("document.querySelector('#status').textContent === 'The game has ended.'", timeout=240000)
            if errors or failed or not any("in sync to the end" in line for line in logs):
                raise RuntimeError("browser replay failed: " + str(errors + failed))
            if not any("video: OpenGL " in line for line in logs) or any("using the SDL renderer" in line for line in logs):
                raise RuntimeError("browser GL presentation not proven")
            if restart:
                loaded.clear()
                page.get_by_role("button", name="Play again").click(timeout=120000)
                page.wait_for_function("document.querySelector('#status').textContent === 'Ready'", timeout=120000)
                if errors or failed or not runtime_verified(loaded, asyncify):
                    raise RuntimeError("browser reload failed: " + str(errors + failed + loaded))
        finally:
            print(json.dumps({"console": logs, "page_errors": errors, "failed_requests": failed}, indent=2))
            instance.close()
    return 0

def restart_completed(logs, death):
    """Require one ordered transaction, including its actual restart reason."""
    markers = ["autostart", "test-death" if death else "test-request",
               "reason", "begin", "restored", "gameplay-present"]
    index = 0
    for line in logs:
        match = re.search(r"RESTARTTRACE\s+(\S+)(?:\s+(\d+))?", line)
        if not match:
            continue
        name, value = match.groups()
        if name == "autostart":
            index = 1
            continue
        if index >= len(markers):
            return True
        if name == markers[index]:
            if name == "reason" and value != ("2" if death else "1"):
                index = 0
                continue
            index += 1
            if index == len(markers):
                return True
        elif name in markers or name in ("test-death", "test-request"):
            index = 0
    return False

def restart_renderer_verified(logs, renderer, gl):
    """Require the actual submitted gameplay backend, not shutdown-only SYSINFO."""
    expected = "gpu-gl" if renderer == "gpu" else "cpu-gl" if gl else "cpu-sdl"
    submissions = []
    for line in logs:
        if re.search(r"\bRESTARTTRACE\s+gameplay-present\b", line):
            match = re.search(r"\bRESTARTTRACE\s+gameplay-present\s+\d+\s+backend=(\S+)", line)
            if not match:
                return False
            submissions.append(match.group(1))
    gpu_active = any("experimental native indexed GPU scene active" in line for line in logs)
    strict_active = any("strict indexed GPU scene active" in line for line in logs)
    if renderer == "gpu" and not gl:
        return False
    if gpu_active != (renderer == "gpu") or strict_active != (renderer == "gpu"):
        return False
    if gl and any("using the SDL renderer" in line or "video: SDL renderer" in line for line in logs):
        return False
    return bool(submissions) and all(backend == expected for backend in submissions)

def restart_zoom_verified(logs, zoom):
    """Check the submitted world Screen, not just the requested URL option."""
    expected = {125: (400, 250), 150: (480, 300)}.get(zoom)
    if expected is None:
        return False
    submissions = [line for line in logs
                   if re.search(r"\bRESTARTTRACE\s+gameplay-present\b", line)]
    for line in submissions:
        match = re.search(r"\bRESTARTTRACE\s+gameplay-present\s+\d+\s+backend=gpu-gl"
                          r"\s+base=320x200\s+world=(\d+)x(\d+)\s*$", line)
        if not match or tuple(map(int, match.groups())) != expected:
            return False
    return bool(submissions)


def context_recovery_completed(logs):
    """Require one ordered recovery and zero transfer deltas through presentation."""
    trace = [line.split("CONTEXTTRACE ", 1)[1] for line in logs
             if "CONTEXTTRACE " in line]
    return trace == ["lost", "restored",
                     "transfers-unchanged legacy=0 seed=0 readback=0 uploaded=0 readpixels=0",
                     "gameplay-present"]


def zero_gpu_transfers(logs):
    """Require at least one complete counter report and no full-frame transfers."""
    reports = [line.split("GPU frame transfers: ", 1)[1].strip()
               for line in logs if "GPU frame transfers: " in line]
    return bool(reports) and all(
        re.fullmatch(r"legacy=0 seed=0 readback=0 uploaded=0 readpixels=0", report)
        for report in reports)


def desktop_restart(exe, death, output, timeout, renderer="gpu", gl=1, drawable=None):
    """Run the real game with a fresh pilot and a bounded timed mission."""
    output = output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    log_path = output / "restart.log"
    if drawable and (renderer != "gpu" or not gl or any(v <= 0 for v in drawable)):
        raise ValueError("explicit drawable requires strict GPU and positive dimensions")
    with tempfile.TemporaryDirectory() as pref:
        if drawable:
            (Path(pref) / "settings.ini").write_text("[Mods]\nfullscreen=dword:0\n", encoding="utf-8")
        args = [str(exe.resolve()), "--data", str(ROOT / "data"), "--pref", pref,
                "--quit-after", "90", f"renderer={renderer}", f"gl={gl}", "smooth=2",
                "fullscreen=0", "sos_none=1", "restart_trace=1",
                "restart_test_autostart=1", "restart_test_tick=120",
                "restart_test_death=" + str(int(death))]
        if drawable:
            width, height = drawable
            args += [f"gpu_test_window_w={width}", f"gpu_test_window_h={height}",
                     "fill=1", "gpu_transfer_stats=1", "frame_trace=1"]
        with log_path.open("w", encoding="utf-8") as log:
            result = subprocess.run(args, stdout=log, stderr=subprocess.STDOUT,
                                    timeout=timeout)
        logs = log_path.read_text(encoding="utf-8", errors="replace").splitlines()
        if result.returncode:
            raise RuntimeError("desktop restart exited with code " + str(result.returncode))
        if not restart_completed(logs, death):
            raise RuntimeError("ordered desktop restart transaction not observed")
        if not restart_renderer_verified(logs, renderer, gl):
            raise RuntimeError(f"desktop {renderer} gl={gl} gameplay submission not proven")
        if drawable:
            if not zero_gpu_transfers(logs):
                raise RuntimeError("missing or nonzero full-frame transfer counters")
            print(f"Strict GPU {width}x{height}: restart and zero whole-frame transfers verified")
    return 0

def browser_restart_url(url, renderer, gl, death, asyncify, zoom=None):
    return (url.rstrip("/") + f"/?renderer={renderer}&gl={gl}&smooth=2"
            "&restart_trace=1&restart_test_autostart=1&restart_test_tick=120"
            + ("&restart_test_death=1" if death else "")
            + ("&asyncify" if asyncify else "")
            + (f"&zoom={zoom}&widescreen=0" if zoom is not None else ""))


def mission_restart(url, engine, asyncify, death, output, timeout, renderer="gpu", gl=1,
                    context_recovery=False, zoom=None):
    from playwright.sync_api import sync_playwright
    output.mkdir(parents=True, exist_ok=True)
    logs, errors, failed = [], [], []
    with sync_playwright() as p:
        instance = getattr(p, engine).launch(headless=True)
        try:
            page = instance.new_page(viewport={"width": 960, "height": 600})
            page.on("console", lambda m: logs.append(m.text))
            page.on("pageerror", lambda e: errors.append(getattr(e, "stack", None) or str(e)))
            page.on("crash", lambda _: errors.append("browser target crashed"))
            loaded = []
            def record_response(response):
                record_http_failure(response, failed)
                if 200 <= response.status < 400:
                    loaded.append(response.url)
            page.on("response", record_response)
            page.on("requestfailed", lambda r: failed.append(r.url))
            page.goto(browser_restart_url(url, renderer, gl, death, asyncify, zoom))
            if not asyncify and not page.evaluate("typeof WebAssembly.Suspending === 'function'"):
                print("UNAVAILABLE: JSPI unsupported")
                return 77
            page.wait_for_function("document.querySelector('#status').textContent === 'Ready'", timeout=120000)
            if errors or failed:
                raise RuntimeError("browser failed before Ready: " + str(errors + failed))
            if not runtime_verified(loaded, asyncify):
                raise RuntimeError("requested WASM runtime not proven: " + str(loaded))
            page.locator("#play").click(timeout=120000)
            page.wait_for_function("document.querySelector('#screen').hidden", timeout=120000)
            deadline = time.monotonic() + timeout
            while time.monotonic() < deadline:
                if errors or failed:
                    raise RuntimeError("browser failure: " + str(errors + failed))
                if restart_completed(logs, death):
                    break
                page.wait_for_timeout(100)
            else:
                raise RuntimeError("ordered restart transaction not observed")
            if not restart_renderer_verified(logs, renderer, gl):
                raise RuntimeError(f"requested {renderer} gl={gl} gameplay submission not proven")
            if zoom is not None and not restart_zoom_verified(logs, zoom):
                observed = [line for line in logs if "RESTARTTRACE gameplay-present" in line]
                raise RuntimeError(f"GPU zoom={zoom} submitted world extent not proven: {observed}")
            page.locator("#canvas").screenshot(path=str(output / "gameplay.png"))
            from PIL import Image
            with Image.open(output / "gameplay.png") as image:
                rgb = image.convert("RGB")
                # A visible gameplay frame cannot be entirely black or uniform.
                # This is a coarse smoke criterion, not a pixel-parity oracle.
                if all(lo == hi for lo, hi in rgb.getextrema()):
                    raise RuntimeError("uniform gameplay screenshot")
            if errors or failed or not page.locator("#screen").is_hidden():
                raise RuntimeError("browser stopped after restart")
            if context_recovery:
                # The context belongs to the running strict GPU game. Trigger
                # a real loss and wait for the browser's restoration event.
                page.evaluate("""async () => {
                    const canvas = document.querySelector('#canvas');
                    const gl = canvas.getContext('webgl2');
                    const ext = gl && gl.getExtension('WEBGL_lose_context');
                    if (!ext) throw new Error('WEBGL_lose_context unavailable');
                    await new Promise((resolve, reject) => {
                        const timeout = setTimeout(() => reject(new Error('context restore timeout')), 15000);
                        canvas.addEventListener('webglcontextrestored', () => {
                            console.log('WebGL diagnostic: restored event');
                            clearTimeout(timeout); resolve();
                        }, {once: true});
                        canvas.addEventListener('webglcontextlost', event => {
                            event.preventDefault();
                            console.log('WebGL diagnostic: lost event');
                            setTimeout(() => {
                                console.log('WebGL diagnostic: requesting restore');
                                ext.restoreContext();
                            }, 150);
                        }, {once: true});
                        console.log('WebGL diagnostic: requesting loss');
                    ext.loseContext();
                    console.log('WebGL diagnostic: isContextLost=' + gl.isContextLost());
                    });
                }""")
                deadline = time.monotonic() + timeout
                while time.monotonic() < deadline:
                    if errors or failed:
                        raise RuntimeError("browser failure after context loss: " + str(errors + failed))
                    if context_recovery_completed(logs):
                        break
                    page.wait_for_timeout(100)
                else:
                    raise RuntimeError("ordered context recovery, zero transfer deltas and redraw not observed")
                page.locator("#canvas").screenshot(path=str(output / "recovered.png"))
                with Image.open(output / "recovered.png") as image:
                    if all(lo == hi for lo, hi in image.convert("RGB").getextrema()):
                        raise RuntimeError("uniform recovered gameplay screenshot")
                if errors or failed or not page.locator("#screen").is_hidden():
                    raise RuntimeError("browser stopped after context recovery")
        finally:
            (output / "restart.json").write_text(json.dumps({
                "console": logs, "page_errors": errors, "failed_requests": failed,
                "engine": engine, "asyncify": asyncify, "death": death,
                "renderer": renderer, "gl": gl, "context_recovery": context_recovery,
                "zoom": zoom
            }, indent=2), encoding="utf-8")
            instance.close()
    return 0

def main():
    p = argparse.ArgumentParser()
    p.add_argument("mode", choices=["desktop", "browser"])
    p.add_argument("--exe", type=Path)
    p.add_argument("--url")
    p.add_argument("--engine", choices=["chromium", "firefox", "webkit"], default="chromium")
    p.add_argument("--asyncify", action="store_true")
    p.add_argument("--renderer", choices=["gpu", "cpu"], default="gpu")
    p.add_argument("--gl", type=int, choices=[0, 1], default=1)
    p.add_argument("--context-recovery", action="store_true")
    p.add_argument("--zoom", type=int, choices=[125, 150],
                   help="browser strict GPU restart: verify expanded stock-world extent")
    scenario = p.add_mutually_exclusive_group()
    scenario.add_argument("--automatic-restart", action="store_true")
    scenario.add_argument("--automatic-death", action="store_true")
    scenario.add_argument("--restart", action="store_true", help="browser replay: verify Play again returns to Ready")
    p.add_argument("--restart-output", type=Path, default=Path("restart-diagnostics"))
    p.add_argument("--timeout", type=int, default=300)
    p.add_argument("--drawable", nargs=2, type=int, metavar=("WIDTH", "HEIGHT"),
                   help="desktop strict GPU restart: validate drawable and zero transfers")
    a = p.parse_args()
    if a.zoom is not None and (a.mode != "browser" or a.renderer != "gpu" or
                               not a.gl or not a.automatic_restart or a.context_recovery):
        p.error("--zoom requires browser strict GPU --automatic-restart without context recovery")
    if a.drawable and (a.mode != "desktop" or a.renderer != "gpu" or not a.gl
                       or not (a.automatic_restart or a.automatic_death)
                       or any(v <= 0 for v in a.drawable)):
        p.error("--drawable requires desktop strict GPU restart and positive dimensions")
    if (a.renderer != "gpu" or a.gl != 1) and (
            not (a.automatic_restart or a.automatic_death)):
        p.error("--renderer/--gl overrides require restart diagnostics")
    if a.context_recovery and (a.mode != "browser" or a.renderer != "gpu" or
                               not a.gl or not a.automatic_restart):
        p.error("--context-recovery requires browser GPU --automatic-restart")
    if a.renderer == "gpu" and not a.gl:
        p.error("GPU renderer requires GL")
    if a.restart and a.mode != "browser":
        p.error("--restart requires browser replay")
    if a.mode == "desktop":
        if not a.exe:
            p.error("--exe required")
        if a.automatic_restart or a.automatic_death:
            return desktop_restart(a.exe, a.automatic_death, a.restart_output, a.timeout,
                                   a.renderer, a.gl, a.drawable)
        desktop(a.exe)
        return 0
    if not a.url:
        p.error("--url required")
    if a.automatic_restart or a.automatic_death:
        return mission_restart(a.url, a.engine, a.asyncify, a.automatic_death,
                               a.restart_output, a.timeout, a.renderer, a.gl,
                               a.context_recovery, a.zoom)
    return browser(a.url, a.engine, a.asyncify, a.restart)

if __name__ == "__main__":
    raise SystemExit(main())
