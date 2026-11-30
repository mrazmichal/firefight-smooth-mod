#!/usr/bin/env bash
# Retry only the bootstrap of the already checked-out, pinned vcpkg revision.
set -euo pipefail
root=$1
if [[ "$RUNNER_OS" == Windows ]]; then
  bootstrap="$root/bootstrap-vcpkg.bat"
else
  bootstrap="$root/bootstrap-vcpkg.sh"
fi
for attempt in 1 2 3; do
  if "$bootstrap" -disableMetrics; then
    exit 0
  else
    status=$?
  fi
  echo "vcpkg bootstrap attempt $attempt/3 failed (exit $status)" >&2
  if ((attempt == 3)); then exit "$status"; fi
  sleep "$((attempt * 5))"
done
