"""Desktop presentation and browser demo smoke; neither proves GPU gameplay."""
import argparse
import base64
import json
import subprocess
import tempfile
import re
from frame_trace import parse, summarize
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

def nonblank_frame(page):
    # Read the composited canvas, not the WebGL drawing buffer (which may
    # already have been discarded after presentation).
    png = page.locator("#canvas").screenshot(timeout=10000)
    return page.evaluate("""async encoded => {
        const image = new Image();
        image.src = 'data:image/png;base64,' + encoded;
        await image.decode();
        const canvas = document.createElement('canvas');
        canvas.width = canvas.height = 64;
        const ctx = canvas.getContext('2d');
        ctx.drawImage(image, 0, 0, 64, 64);
        const data = ctx.getImageData(0, 0, 64, 64).data;
        for (let i = 4; i < data.length; i += 4) {
            if (data[i] !== data[0] || data[i+1] !== data[1] ||
                data[i+2] !== data[2]) return true;
        }
        return false;
    }""", base64.b64encode(png).decode("ascii"))


def browser(url, engine, asyncify, gl=1, timed=False, restart=False, trace_dir=None, headed=False, refresh_hz=None, context_loss=False):
    from playwright.sync_api import sync_playwright
    with sync_playwright() as p:
        instance = getattr(p, engine).launch(headless=not headed)
        try:
            page = instance.new_page()
            logs, errors, missing = [], [], []
            page.on("console", lambda m: logs.append(m.text))
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.on("response", lambda response: missing.append(f"{response.status} {response.url}")
                    if response.status >= 400 else None)
            page.on("requestfailed", lambda request: missing.append(f"{request.failure} {request.url}"))
            page.goto(url.rstrip("/") + f"/?demo=level1&gl={gl}" +
                      ("&smooth=2" if timed else "&fast") + ("&asyncify" if asyncify else "") +
                      ("&simulation_trace=1&simulation_state_trace=1&frame_trace=1" if trace_dir else ""))
            if not asyncify and not page.evaluate("typeof WebAssembly.Suspending === 'function'"):
                print("UNAVAILABLE: JSPI unsupported")
                return 77
            page.wait_for_function("document.querySelector('#status').textContent === 'Ready'", timeout=120000)
            page.locator("#play").click(timeout=120000)
            page.wait_for_function("document.querySelector('#screen').hidden", timeout=120000)
            if timed:
                # A first-frame callback alone does not prove visible pixels.
                for _ in range(30):
                    if nonblank_frame(page):
                        break
                    page.wait_for_timeout(100)
                else:
                    raise RuntimeError("no nonuniform canvas frame observed")
            if context_loss:
                # Obtain the existing context only after the engine has drawn.
                page.evaluate("""() => {
                    const canvas = document.querySelector('#canvas');
                    const gl = canvas.getContext('webgl2');
                    const ext = gl && gl.getExtension('WEBGL_lose_context');
                    if (!ext) throw new Error('WEBGL_lose_context unavailable');
                    window.ffContextTest = {lost: false, restored: false, ext};
                    canvas.addEventListener('webglcontextlost', () => {
                        window.ffContextTest.lost = true;
                    }, {once: true});
                    canvas.addEventListener('webglcontextrestored', () => {
                        window.ffContextTest.restored = true;
                    }, {once: true});
                    ext.loseContext();
                }""")
                page.wait_for_function("window.ffContextTest.lost", timeout=10000)
                page.wait_for_timeout(500)
                page.evaluate("window.ffContextTest.ext.restoreContext()")
                page.wait_for_function("window.ffContextTest.restored", timeout=30000)
                for _ in range(100):
                    if errors or missing:
                        raise RuntimeError("browser error during context recovery: " + str(errors + missing))
                    if any("video: WebGL presentation restored" in line for line in logs) and nonblank_frame(page):
                        break
                    page.wait_for_timeout(100)
                else:
                    raise RuntimeError("WebGL restoration did not produce visible pixels")
                if trace_dir:
                    trace_dir.mkdir(parents=True, exist_ok=True)
                    page.locator("#canvas").screenshot(path=str(trace_dir / "restored.png"), timeout=10000)
            page.wait_for_function("document.querySelector('#status').textContent === 'The game has ended.'", timeout=600000 if timed else 240000)
            if errors or missing or not any("in sync to the end" in line for line in logs):
                raise RuntimeError("browser replay failed: " + str(errors + missing))
            if gl:
                if not any("video: OpenGL " in line for line in logs) or any("using the SDL renderer" in line for line in logs):
                    raise RuntimeError("browser GL presentation not proven")
            elif not any("video: SDL renderer" in line for line in logs):
                raise RuntimeError("browser SDL presentation not proven")
            if trace_dir:
                trace_dir.mkdir(parents=True, exist_ok=True)
                trace_dir.joinpath("console.log").write_text("\n".join(logs), encoding="utf-8")
                trace = simulation_rows("\n".join(logs))
                trace_dir.joinpath("simulation.trace").write_text("\n".join(trace)+"\n", encoding="utf-8")
                state = simulation_rows("\n".join(logs), "STATETRACE")
                trace_dir.joinpath("state.trace").write_text("\n".join(state)+"\n", encoding="utf-8")
                if timed:
                    report = [summarize(rows, warmup=min(30, len(rows)-2), refresh_hz=refresh_hz)
                              for rows in parse("\n".join(logs))]
                    trace_dir.joinpath("timing.json").write_text(json.dumps(report, indent=2, allow_nan=False), encoding="utf-8")
            if restart:
                page.get_by_role("button", name="Play again").click()
                page.wait_for_function("document.querySelector('#status').textContent === 'Ready'", timeout=120000)
                if errors or missing:
                    raise RuntimeError("browser restart failed: " + str(errors + missing))
        finally:
            if trace_dir:
                trace_dir.mkdir(parents=True, exist_ok=True)
                trace_dir.joinpath("browser.json").write_text(json.dumps(
                    {"console": logs, "page_errors": errors, "failed_requests": missing}, indent=2), encoding="utf-8")
            print(json.dumps({"console": logs, "page_errors": errors, "failed_requests": missing}, indent=2))
            instance.close()
    return 0

def simulation_rows(log, kind="SIMTRACE"):
    if kind not in ("SIMTRACE", "STATETRACE"):
        raise ValueError("unknown trace kind")
    rows = []
    for line in log.splitlines():
        marker = re.search(r"\b" + kind + r"\b(.*)", line)
        if not marker:
            continue
        row = re.fullmatch(r"\s+(\d+)\s+(-?\d+)\s+(-?\d+)\s*", marker.group(1))
        if not row:
            raise RuntimeError(f"malformed {kind} publication")
        if kind == "STATETRACE" and any(not 0 <= int(v) <= 0xffffffff for v in row.groups()[1:]):
            raise RuntimeError("invalid STATETRACE unsigned field")
        rows.append(" ".join(str(int(value)) for value in row.groups()))
    if len(rows) < 2:
        raise RuntimeError(f"missing {kind} publications")
    for ordinal, row in enumerate(rows, 1):
        if int(row.split()[0]) != ordinal:
            raise RuntimeError("missing, duplicate or reordered simulation checksum publication")
    return rows

def compare_simulation(reference, candidate):
    if len(reference) < 2 or len(candidate) < 2:
        raise RuntimeError("insufficient simulation checksum publications")
    for i, (a, b) in enumerate(zip(reference, candidate), 1):
        if a != b:
            raise RuntimeError(f"simulation divergence at publication {i}: {a} != {b}")
    if len(reference) != len(candidate):
        raise RuntimeError(f"simulation trace lengths differ: {len(reference)} != {len(candidate)}")

def timed_matrix(url, engine, asyncify, output, headed, refresh_hz):
    # Fresh page/browser context for each run. Use actual browser timing without
    # injecting a new frame scheduler or spoofing the hardware refresh rate.
    baseline = output / "fast-gl"
    result = browser(url, engine, asyncify, 1, trace_dir=baseline, headed=headed)
    if result:
        return result
    references = {name: baseline.joinpath(name).read_text().splitlines()
                  for name in ("simulation.trace", "state.trace")}
    for gl in (1, 0):
        folder = output / f"timed-gl{gl}"
        result = browser(url, engine, asyncify, gl, timed=True, trace_dir=folder,
                         headed=headed, refresh_hz=refresh_hz)
        if result:
            return result
        for name, reference in references.items():
            try:
                compare_simulation(reference, folder.joinpath(name).read_text().splitlines())
            except RuntimeError as exc:
                raise RuntimeError(f"timed gl={gl} {name}: {exc}") from exc
        print(f"PASS: timed gl={gl} checksum/RNG and expanded state traces match fast baseline")
    return 0

def restart_completed(logs, reason):
    """Require one ordered restart transaction with an exact reason."""
    stage = 0
    for line in logs:
        marker = re.search(r"\bRESTARTTRACE\s+(fade-start|begin|restored|gameplay-present)\s+(-?\d+)(?:\s+reason\s+(\d+))?\s*$", line)
        if not marker:
            continue
        event, _, actual_reason = marker.groups()
        if event == "fade-start":
            stage = 1 if actual_reason == str(reason) else 0
        elif event == "begin":
            stage = 2 if stage == 1 and actual_reason == str(reason) else 0
        elif event == "restored":
            stage = 3 if stage == 2 else 0
        elif event == "gameplay-present":
            if stage == 3:
                return True
            stage = 0
    return False


def mission_restart(url, engine, asyncify, gl, timeout, manual_death, output=None, automatic=False, injected_death=False):
    """Exercise the real in-place restoration, not a page reload.
    Start a single-player mission using the normal game menus. The default
    requests a one-shot restart after 120 active ticks; manual mode waits
    for a real player death and requires the KILL restart reason.
    """
    import time
    from playwright.sync_api import sync_playwright
    with sync_playwright() as p:
        instance = getattr(p, engine).launch(headless=automatic)
        logs, errors, missing = [], [], []
        try:
            page = instance.new_page()
            page.on("console", lambda m: logs.append(m.text))
            page.on("pageerror", lambda e: errors.append(str(e)))
            page.on("response", lambda response: missing.append(f"{response.status} {response.url}")
                    if response.status >= 400 else None)
            page.on("requestfailed", lambda request: missing.append(f"{request.failure} {request.url}"))
            page.goto(url.rstrip("/") + f"/?gl={gl}&smooth=2&restart_trace=1" +
                      ("" if manual_death else "&restart_test_tick=120") +
                      ("&restart_test_autostart=1" if automatic else "") +
                      ("&restart_test_death=1" if injected_death else "") +
                      ("&asyncify" if asyncify else ""))
            if not asyncify and not page.evaluate("typeof WebAssembly.Suspending === 'function'"):
                print("UNAVAILABLE: JSPI unsupported")
                return 77
            page.wait_for_function("document.querySelector('#status').textContent === 'Ready'", timeout=120000)
            page.locator("#play").click(timeout=120000)
            print(("Automatically starting a single-player mission. " if automatic else "Start a single-player mission. ") +
                  ("Allow the player ship to die." if manual_death else "The test requests a restart after 120 active ticks."), flush=True)
            deadline = time.monotonic() + timeout
            reason = 2 if manual_death or injected_death else 1
            while time.monotonic() < deadline:
                if errors or missing:
                    raise RuntimeError("browser error before restart: " + str(errors + missing))
                if (restart_completed(logs, reason) and
                    (not automatic or any("RESTARTTRACE autostart" in line for line in logs)) and
                    (not injected_death or any("RESTARTTRACE test-death " in line for line in logs))):
                    break
                page.wait_for_timeout(100)
            else:
                raise RuntimeError("expected restart restoration and post-fade gameplay present did not complete")
            # The engine has completed a post-fade gameplay present; now check actual canvas pixels.
            for _ in range(100):
                if errors or missing:
                    raise RuntimeError("browser error after restart: " + str(errors + missing))
                if page.locator("#canvas").is_visible() and nonblank_frame(page):
                    break
                page.wait_for_timeout(100)
            else:
                raise RuntimeError("mission restored but canvas remains blank")
            if errors or missing:
                raise RuntimeError("browser error during canvas verification: " + str(errors + missing))
            if gl:
                if not any("video: OpenGL " in line for line in logs) or any("using the SDL renderer" in line for line in logs):
                    raise RuntimeError("restart GL presentation not proven")
            elif not any("video: SDL renderer" in line for line in logs):
                raise RuntimeError("restart SDL presentation not proven")
            if page.locator("#status").text_content() == "The game has ended.":
                raise RuntimeError("mission exited instead of restarting")
            if output:
                output.mkdir(parents=True, exist_ok=True)
                page.locator("#canvas").screenshot(path=str(output / "gameplay.png"), timeout=10000)
            print("PASS: in-place restart completed and nonblank canvas observed")
        finally:
            evidence = {"console": logs, "page_errors": errors, "failed_requests": missing,
                        "engine": engine, "asyncify": asyncify, "gl": gl,
                        "manual_death": manual_death, "automatic": automatic,
                        "injected_death": injected_death}
            if output:
                output.mkdir(parents=True, exist_ok=True)
                (output / "restart.json").write_text(json.dumps(evidence, indent=2), encoding="utf-8")
            print(json.dumps(evidence, indent=2))
            instance.close()
    return 0

def main():
    p = argparse.ArgumentParser()
    p.add_argument("mode", choices=["desktop", "browser"])
    p.add_argument("--exe", type=Path)
    p.add_argument("--url")
    p.add_argument("--engine", choices=["chromium", "firefox", "webkit"], default="chromium")
    p.add_argument("--asyncify", action="store_true")
    p.add_argument("--gl", type=int, choices=[0, 1], default=1, help="browser presentation backend")
    p.add_argument("--timed", action="store_true", help="browser real-time smooth replay and canvas check")
    p.add_argument("--context-loss", type=Path, help="force WebGL context loss during timed demo and save recovery evidence")
    p.add_argument("--timed-matrix", type=Path, help="save fast and timed GL/SDL trace comparison in directory")
    p.add_argument("--headed", action="store_true", help="run replay in visible browser")
    p.add_argument("--refresh-hz", type=float, help="actual display refresh for missed-frame estimate, not an FPS override")
    p.add_argument("--restart", action="store_true", help="verify browser reload returns to Ready")
    p.add_argument("--mission-restart", action="store_true", help="headed single-player in-place restart test")
    p.add_argument("--automatic-restart", action="store_true", help="headless first-mission synthetic restart diagnostic")
    p.add_argument("--automatic-death", action="store_true", help="inject lethal health loss and verify normal ship death/restart in headless browser")
    p.add_argument("--manual-death", action="store_true", help="require real player death instead of test restart request")
    p.add_argument("--restart-output", type=Path, help="save mission restart console evidence and successful canvas screenshot")
    p.add_argument("--timeout", type=int, default=300, help="mission restart observation seconds")
    a = p.parse_args()
    if a.mode == "desktop":
        if not a.exe:
            p.error("--exe required")
        desktop(a.exe)
        return 0
    if not a.url:
        p.error("--url required")
    if a.context_loss:
        if not a.gl:
            p.error("--context-loss requires GL")
        return browser(a.url, a.engine, a.asyncify, 1, timed=True, trace_dir=a.context_loss, headed=a.headed, context_loss=True)
    if a.timed_matrix:
        return timed_matrix(a.url, a.engine, a.asyncify, a.timed_matrix, a.headed, a.refresh_hz)
    if (a.automatic_restart or a.automatic_death) and a.manual_death:
        p.error("automatic diagnostics cannot be combined with --manual-death")
    if a.automatic_restart and a.automatic_death:
        p.error("choose one automatic diagnostic")
    if a.mission_restart or a.manual_death or a.automatic_restart or a.automatic_death:
        return mission_restart(a.url, a.engine, a.asyncify, a.gl, a.timeout, a.manual_death, a.restart_output, a.automatic_restart or a.automatic_death, a.automatic_death)
    return browser(a.url, a.engine, a.asyncify, a.gl, a.timed, a.restart, headed=a.headed)

if __name__ == "__main__":
    raise SystemExit(main())
