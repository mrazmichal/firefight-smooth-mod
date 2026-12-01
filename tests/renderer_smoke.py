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
        p = subprocess.run([str(exe.resolve()), "--data", str(ROOT / "data"), "--pref", pref,
                            "--fast", "--demo", "level1", "gl=1", "fullscreen=0"],
                           capture_output=True, text=True, errors="replace", timeout=240)
        log = p.stdout + p.stderr
        print(log)
        if p.returncode or "in sync to the end" not in log or "video: OpenGL " not in log:
            raise RuntimeError("desktop GL presentation demo failed")
        if "using the SDL renderer" in log or "video: SDL renderer" in log:
            raise RuntimeError("desktop GL presentation fallback")

def browser(url, engine, asyncify):
    from playwright.sync_api import sync_playwright
    with sync_playwright() as p:
        instance = getattr(p, engine).launch(headless=True)
        try:
            page = instance.new_page()
            logs, errors = [], []
            page.on("console", lambda m: logs.append(m.text))
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.goto(url.rstrip("/") + "/?demo=level1&fast&gl=1" + ("&asyncify" if asyncify else ""))
            if not asyncify and not page.evaluate("typeof WebAssembly.Suspending === 'function'"):
                print("UNAVAILABLE: JSPI unsupported")
                return 77
            page.locator("#play").click(timeout=120000)
            page.wait_for_function("document.querySelector('#screen').hidden", timeout=120000)
            page.wait_for_function("document.querySelector('#status').textContent === 'The game has ended.'", timeout=240000)
            if errors or not any("in sync to the end" in line for line in logs):
                raise RuntimeError("browser replay failed: " + str(errors))
            if not any("video: OpenGL " in line for line in logs) or any("using the SDL renderer" in line for line in logs):
                raise RuntimeError("browser GL presentation not proven")
        finally:
            print(json.dumps({"console": logs, "page_errors": errors}, indent=2))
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

def desktop_restart(exe, death, output, timeout, debugger=False):
    """Run the real game with a fresh pilot and a bounded timed mission."""
    output = output.resolve()
    output.mkdir(parents=True, exist_ok=True)
    log_path = output / "restart.log"
    with tempfile.TemporaryDirectory() as pref:
        args = [str(exe.resolve()), "--data", str(ROOT / "data"), "--pref", pref,
                "--quit-after", "90", "renderer=gpu", "gl=1", "smooth=2",
                "fullscreen=0", "sos_none=1", "restart_trace=1",
                "restart_test_autostart=1", "restart_test_tick=120",
                "restart_test_death=" + str(int(death))]
        if debugger:
            # Keep the same scenario and assertions; capture the fault before GDB exits.
            args = ["gdb", "-batch", "-return-child-result", "-ex", "set pagination off",
                    "-ex", "run", "-ex", "thread apply all bt full", "--args"] + args
        with log_path.open("w", encoding="utf-8") as log:
            result = subprocess.run(args, stdout=log, stderr=subprocess.STDOUT,
                                    timeout=timeout)
        logs = log_path.read_text(encoding="utf-8", errors="replace").splitlines()
        if result.returncode:
            raise RuntimeError("desktop restart exited with code " + str(result.returncode))
        if not restart_completed(logs, death):
            raise RuntimeError("ordered desktop restart transaction not observed")
        if not any("experimental native indexed GPU scene active" in line for line in logs):
            raise RuntimeError("native GPU renderer not activated")
        if any("using the SDL renderer" in line or "video: SDL renderer" in line for line in logs):
            raise RuntimeError("desktop renderer fallback")
    return 0

def force_context_loss(page):
    """Lose the active WebGL2 context; persistent GPU scenes must fail closed."""
    page.evaluate("""() => {
        const canvas = document.querySelector('#canvas');
        const gl = canvas.getContext('webgl2');
        const ext = gl && gl.getExtension('WEBGL_lose_context');
        if (!ext) throw new Error('WEBGL_lose_context unavailable');
        window.ffContextTestLost = false;
        canvas.addEventListener('webglcontextlost', () => {
            window.ffContextTestLost = true;
        }, {once: true});
        ext.loseContext();
    }""")
    page.wait_for_function("window.ffContextTestLost === true", timeout=10000)
    page.wait_for_function("""!document.querySelector('#screen').hidden &&
        document.querySelector('#status').textContent.startsWith('The game stopped with an error')""",
                           timeout=30000)
    return page.locator("#status").text_content()


def context_loss_completed(logs, errors, status):
    return (not errors
            and status.startswith("The game stopped with an error")
            and any("WebGL context lost; restart required" in line for line in logs)
            and not any("using the SDL renderer" in line or "video: SDL renderer" in line
                        for line in logs))


def recovery_generations(logs):
    """Match each reconstructed generation to its first successful presentation."""
    pending = None
    completed = []
    for line in logs:
        m = re.search(r"GLRECOVERY rebuilt (\d+) (\d+)", line)
        if m:
            pending = tuple(map(int, m.groups()))
        m = re.search(r"GLRECOVERY presented (\d+)", line)
        if m and pending and int(m.group(1)) == pending[1]:
            completed.append(pending)
            pending = None
    return completed


def force_context_recovery(page, logs, errors, failed, output):
    from PIL import Image
    previous = None
    for attempt in range(2):
        baseline = len(logs)
        page.evaluate("""() => {
            const canvas = document.querySelector('#canvas');
            const gl = canvas.getContext('webgl2');
            const ext = gl && gl.getExtension('WEBGL_lose_context');
            if (!ext) throw new Error('WEBGL_lose_context unavailable');
            window.ffRecoveryEvents = [];
            canvas.addEventListener('webglcontextrestored', () => {
                window.ffRecoveryEvents.push('restored');
            }, {once: true});
            canvas.addEventListener('webglcontextlost', () => {
                window.ffRecoveryEvents.push('lost');
                setTimeout(() => ext.restoreContext(), 250);
            }, {once: true});
            ext.loseContext();
        }""")
        page.wait_for_function("window.ffRecoveryEvents.join(',') === 'lost,restored'",
                               timeout=15000)
        deadline = time.monotonic() + 30
        while time.monotonic() < deadline:
            if errors or failed or not page.locator("#screen").is_hidden():
                raise RuntimeError("browser stopped during recovery: " + str(errors + failed))
            generations = recovery_generations(logs[baseline:])
            if generations:
                current = generations[-1]
                if previous and (current[0] <= previous[0] or current[1] <= previous[1]):
                    raise RuntimeError("recovery reused a retired generation")
                previous = current
                break
            page.wait_for_timeout(100)
        else:
            raise RuntimeError("reconstructed gameplay presentation not observed")
        # Give ordinary subsequent frames a chance to execute.
        page.wait_for_timeout(500)
        if errors or failed or not page.locator("#screen").is_hidden():
            raise RuntimeError("browser stopped after recovery")
        if any("using the SDL renderer" in line or "video: SDL renderer" in line
               for line in logs):
            raise RuntimeError("renderer fallback during recovery")
        screenshot = output / f"recovered-{attempt + 1}.png"
        page.locator("#canvas").screenshot(path=str(screenshot))
        with Image.open(screenshot) as image:
            if all(lo == hi for lo, hi in image.convert("RGB").getextrema()):
                raise RuntimeError("uniform recovered gameplay screenshot")


def mission_restart(url, engine, asyncify, death, output, timeout, context_loss=False,
                    context_recovery=False):
    from playwright.sync_api import sync_playwright
    output.mkdir(parents=True, exist_ok=True)
    logs, errors, failed = [], [], []
    loss_status = None
    with sync_playwright() as p:
        instance = getattr(p, engine).launch(headless=True)
        try:
            page = instance.new_page(viewport={"width": 960, "height": 600})
            page.on("console", lambda m: logs.append(m.text))
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.on("requestfailed", lambda r: failed.append(r.url))
            page.goto(url.rstrip("/") + "/?renderer=gpu&gl=1&smooth=2"
                      "&restart_trace=1&restart_test_autostart=1&restart_test_tick=120"
                      + ("&restart_test_death=1" if death else "")
                      + ("&gpu_context_recovery_test=1" if context_recovery else "")
                      + ("&asyncify" if asyncify else ""))
            if not asyncify and not page.evaluate("typeof WebAssembly.Suspending === 'function'"):
                print("UNAVAILABLE: JSPI unsupported")
                return 77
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
            if not any("experimental native indexed GPU scene active" in x for x in logs):
                raise RuntimeError("native GPU renderer not activated")
            if any("using the SDL renderer" in x or "video: SDL renderer" in x for x in logs):
                raise RuntimeError("renderer fallback")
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
                force_context_recovery(page, logs, errors, failed, output)
            if context_loss:
                loss_status = force_context_loss(page)
                if not context_loss_completed(logs, errors, loss_status):
                    raise RuntimeError("context loss did not fail closed: " + str(errors))
        finally:
            (output / "restart.json").write_text(json.dumps({
                "console": logs, "page_errors": errors, "failed_requests": failed,
                "engine": engine, "asyncify": asyncify, "death": death,
                "context_loss": context_loss, "loss_status": loss_status,
                "context_recovery": context_recovery,
                "recovery_generations": recovery_generations(logs)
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
    scenario = p.add_mutually_exclusive_group()
    scenario.add_argument("--automatic-restart", action="store_true")
    scenario.add_argument("--automatic-death", action="store_true")
    scenario.add_argument("--context-loss", action="store_true",
                          help="force WebGL loss after native gameplay presentation")
    scenario.add_argument("--context-recovery", action="store_true",
                          help="force two WebGL loss/restoration cycles during gameplay")
    p.add_argument("--restart-output", type=Path, default=Path("restart-diagnostics"))
    p.add_argument("--timeout", type=int, default=300)
    p.add_argument("--debugger", action="store_true", help="Run desktop restart under GDB")
    a = p.parse_args()
    if a.debugger and (a.mode != "desktop" or not (a.automatic_restart or a.automatic_death)):
        p.error("--debugger requires a desktop restart or death scenario")
    if a.mode == "desktop":
        if a.context_loss or a.context_recovery:
            p.error("context loss/recovery requires browser mode")
        if not a.exe:
            p.error("--exe required")
        if a.automatic_restart or a.automatic_death:
            return desktop_restart(a.exe, a.automatic_death, a.restart_output, a.timeout, a.debugger)
        desktop(a.exe)
        return 0
    if not a.url:
        p.error("--url required")
    if a.automatic_restart or a.automatic_death or a.context_loss or a.context_recovery:
        return mission_restart(a.url, a.engine, a.asyncify, a.automatic_death,
                               a.restart_output, a.timeout, a.context_loss, a.context_recovery)
    return browser(a.url, a.engine, a.asyncify)

if __name__ == "__main__":
    raise SystemExit(main())
