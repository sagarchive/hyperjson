"""Record what a benchmark run measured: source revision, compilers and flags, machine, fixtures.

    python3 -I tools/bench_meta.py <out.json> [key=value ...]

The key=value pairs (build flags, launch counts) are stored as given. Standard library only.
"""
import datetime
import hashlib
import json
import os
import platform
import subprocess
import sys

FIXTURES = ["gen/records.json", "gen/tiny_objects.json", "citm_catalog.json", "canada.json", "mesh.json",
            "twitter.json", "github_events.json", "gsoc-2018.json", "update-center.json",
            "gen/strings_escape_heavy.json", "marine_ik.json"]


def run(*cmd):
    try:
        return subprocess.run(cmd, capture_output=True, text=True, timeout=30).stdout.strip()
    except (OSError, subprocess.SubprocessError):
        return None


def main(out, pairs):
    meta = dict(p.split("=", 1) for p in pairs)
    meta.update({
        "date_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(timespec="seconds"),
        "git_head": run("git", "rev-parse", "HEAD"),
        "git_dirty_files": [l[3:] for l in (run("git", "status", "--porcelain") or "").splitlines()],
        "cxx_version": run(os.environ.get("CXX", "c++"), "--version"),
        "cc_version": run(os.environ.get("CC", "cc"), "--version"),
        "machine": platform.machine(), "system": platform.system(), "release": platform.release(),
        "os_version": run("sw_vers", "-productVersion") or run("uname", "-v"),
        "cpu": run("sysctl", "-n", "machdep.cpu.brand_string") or run("sh", "-c", "grep -m1 'model name' /proc/cpuinfo"),
        "cpu_cores": run("sysctl", "-n", "hw.perflevel0.physicalcpu", "hw.perflevel1.physicalcpu") or str(os.cpu_count()),
        "memory_bytes": run("sysctl", "-n", "hw.memsize"),
        "power_source": run("pmset", "-g", "batt"),
        "yyjson_version": next((l.split('"')[1] for l in open("third_party/yyjson.h") if "YYJSON_VERSION_STRING" in l), None),
        "fixtures_sha256": {},
    })
    for f in FIXTURES:
        p = os.path.join("data", f)
        if os.path.exists(p):
            with open(p, "rb") as fh:
                meta["fixtures_sha256"][f] = {"bytes": os.path.getsize(p), "sha256": hashlib.sha256(fh.read()).hexdigest()}
    with open(out, "w") as fh:
        json.dump(meta, fh, indent=1)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2:])
