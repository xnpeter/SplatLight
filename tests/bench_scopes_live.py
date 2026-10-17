#!/usr/bin/env python3
"""Compare scopes off/on at two full source sizes in equally aged processes.
Each native benchmark warms up after its first completed frame, then measures
8 seconds. Use bench_scopes_viewport without --case to inspect a long run, or
with --reverse to control for phase order. The native macOS benchmark holds a scoped user-initiated activity and
records each child's application/window activity; no OS preferences are changed.
"""
import json
import os
from pathlib import Path
import subprocess
import sys

if len(sys.argv) != 4:
    raise SystemExit("bench_scopes_live.py benchmark-executable scene.ply report.json")
executable, scene, destination = (Path(s).resolve() for s in sys.argv[1:])
environment = os.environ.copy()
environment.setdefault("SPLATLIGHT_SORT", "auto")
reports = []
individual = []
for case in range(4):
    path = destination.with_name(f"{destination.stem}-case{case}.json")
    subprocess.run([str(executable), str(scene), str(path), f"--case={case}"],
                   env=environment, check=True, timeout=60)
    reports.append(json.loads(path.read_text()))
    individual.append(path.name)
result = dict(reports[0])
result.pop("selectedCase", None)
result.pop("reversedPhaseOrder", None)
result["cases"] = [case for report in reports for case in report["cases"]]
result["separateProcessPerCase"] = True
result["individualReports"] = individual
result["note"] += (" Each off/on size case runs in a fresh process to control "
                   "for elapsed-process-time scheduling observed in long "
                   "inactive runs. This is not a sustained foreground UI test.")
destination.write_text(json.dumps(result, indent=2) + "\n")
print(f"Saved {destination}", flush=True)
