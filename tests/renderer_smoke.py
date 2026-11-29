"""Desktop presentation and browser demo smoke; neither proves GPU gameplay."""
import argparse
import json
import subprocess
import tempfile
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

def main():
    p = argparse.ArgumentParser()
    p.add_argument("mode", choices=["desktop", "browser"])
    p.add_argument("--exe", type=Path)
    p.add_argument("--url")
    p.add_argument("--engine", choices=["chromium", "firefox", "webkit"], default="chromium")
    p.add_argument("--asyncify", action="store_true")
    a = p.parse_args()
    if a.mode == "desktop":
        if not a.exe:
            p.error("--exe required")
        desktop(a.exe)
        return 0
    if not a.url:
        p.error("--url required")
    return browser(a.url, a.engine, a.asyncify)

if __name__ == "__main__":
    raise SystemExit(main())
