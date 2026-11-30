"""Check distinct mission gameplay submissions in one lifecycle log.

This verifies ordered trace evidence, not visual correctness or campaign success.
"""
import argparse
import re
from pathlib import Path

EVENT = re.compile(r"(mission-begin|mission-end|gameplay-present|paused-present|menu-present) (\d+)")


def check(text):
    active = None
    presented = False
    completed = set()
    transitions = []
    for line in text.splitlines():
        if "LIFECYCLETRACE " not in line:
            continue
        event = EVENT.fullmatch(line.split("LIFECYCLETRACE ", 1)[1].strip())
        if not event:
            raise ValueError(f"invalid lifecycle event: {line}")
        name, level = event[1], int(event[2])
        if name == "mission-begin":
            if active is not None:
                raise ValueError("mission began before previous mission ended")
            active, presented = level, False
        elif level != active:
            raise ValueError(f"event outside matching mission: {line}")
        elif name == "mission-end":
            if presented:
                completed.add(level)
            active, presented = None, False
        elif name == "gameplay-present" and not presented:
            transitions.extend((old, level) for old in sorted(completed) if old != level)
            presented = True
    if not transitions:
        raise ValueError("no completed mission followed by distinct gameplay")
    return transitions


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("log", type=Path)
    args = parser.parse_args()
    try:
        for old, new in check(args.log.read_text(encoding="utf-8", errors="replace")):
            print(f"mission {old} ended; mission {new} gameplay presented")
    except (OSError, ValueError) as exc:
        parser.error(str(exc))


if __name__ == "__main__":
    main()
