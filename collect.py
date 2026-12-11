#!/usr/bin/env python3
"""Run the M4 benchmark suite in xv6 and save the results.

Usage (from the repo root, in Ubuntu/WSL):
    python3 collect.py LABEL [TRIALS]

LABEL names the scheduler on this branch, e.g. "lottery" or "cfs".
TRIALS defaults to 3. The script builds xv6, boots it with one CPU,
runs `benchsuite TRIALS`, and saves the full console output to
    results/LABEL.txt
"""
import os
import select
import subprocess
import sys
import time

def main():
    if len(sys.argv) < 2:
        print(__doc__)
        sys.exit(1)
    label = sys.argv[1]
    trials = sys.argv[2] if len(sys.argv) > 2 else "3"
    os.makedirs("results", exist_ok=True)

    subprocess.run(["make", "CPUS=1", "kernel/kernel", "fs.img"],
                   check=True, stdout=subprocess.DEVNULL)
    qemu = subprocess.Popen(["make", "CPUS=1", "qemu"],
                            stdin=subprocess.PIPE, stdout=subprocess.PIPE,
                            stderr=subprocess.STDOUT)
    out = b""
    deadline = time.time() + 2 * 3600
    sent = False
    pending = ""
    raw_path = f"results/{label}.txt"
    with open(raw_path, "wb") as raw:
        while time.time() < deadline:
            ready, _, _ = select.select([qemu.stdout], [], [], 1)
            if not ready:
                continue
            chunk = os.read(qemu.stdout.fileno(), 4096)
            if not chunk:
                break
            raw.write(chunk)
            raw.flush()
            out += chunk
            pending += chunk.decode(errors="replace")
            *lines, pending = pending.split("\n")
            for line in lines:
                if line.startswith(("SUITE_RUN", "SUITE_DONE")):
                    print(line.strip(), flush=True)
            if not sent and out.rstrip().endswith(b"$"):
                qemu.stdin.write(f"benchsuite {trials}\n".encode())
                qemu.stdin.flush()
                sent = True
            if b"SUITE_DONE" in out and out.rstrip().endswith(b"$"):
                break
    qemu.kill()
    subprocess.run(["pkill", "-f", "qemu-system-riscv64"],
                   stderr=subprocess.DEVNULL)

    passed = out.count(b"BENCH_PASS")
    print(f"Saved results to {raw_path} ({passed} runs passed)")
    if b"SUITE_DONE" not in out:
        print("WARNING: suite did not finish; check the raw log.")
        sys.exit(1)


if __name__ == "__main__":
    main()
