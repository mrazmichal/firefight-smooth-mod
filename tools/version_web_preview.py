"""Package one mobile preview under a revision-specific directory.

Keep the existing public entry points as redirects, preserving URL options.
All game-relative resources (JSPI/Asyncify JS and WASM, data, music, worklet,
CSS, JS and metadata) then share a unique path, not just a query string.
The build directory itself is not changed until after the build and tests.
"""
import json
import pathlib
import re
import shutil
import sys


def package(root, sha):
    root = pathlib.Path(root)
    if not re.fullmatch(r"[0-9a-f]{40}", sha):
        raise ValueError("Expected full commit SHA")
    revision = "build-" + sha
    target = root / revision
    required = ("index.html", "build-info.json", "firefight.js", "firefight.wasm",
                "firefight-asyncify.js", "firefight-asyncify.wasm",
                "firefight-data.js", "firefight.data", "audio-worklet.js")
    for name in required:
        if not (root / name).is_file():
            raise ValueError("Missing web asset: " + name)
    info = json.loads((root / "build-info.json").read_text())
    if info["sha"] != sha:
        raise ValueError("Build metadata revision mismatch")
    entries = list(root.iterdir())
    if any(p.name.startswith("build-") and p.is_dir() for p in entries):
        raise ValueError("Preview already packaged; use a clean build directory")
    target.mkdir()
    for entry in entries:
        shutil.move(str(entry), str(target / entry.name))
    # A relative URL works both at /branches/.../ and on a local web server.
    # Preserve query parameters and fragments rather than silently dropping them.
    page = (
        '<!doctype html><meta charset="utf-8"><title>Fire Fight</title>\n'
        '<script>location.replace(' + json.dumps(revision + "/index.html")
        + ' + location.search + location.hash);</script>\n'
        '<a href="' + revision + '/index.html">Play Fire Fight</a>\n'
    )
    for name in ("index.html", "play-dual-stick.html"):
        (root / name).write_text(page, encoding="utf-8")
    shutil.copyfile(target / "build-info.json", root / "build-info.json")
    for name in required:
        assert (target / name).is_file()
    return target


if __name__ == "__main__":
    package(sys.argv[1], sys.argv[2])
