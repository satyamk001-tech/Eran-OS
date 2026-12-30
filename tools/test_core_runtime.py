#!/usr/bin/env python3
"""QEMU integration test for the fixed memory map and repeatable ELF execution."""

import os
import selectors
import subprocess
import time

PROMPT = b"eran> "
IMAGE = "build/eran_os.img"


def read_prompt(proc, selector, timeout=15):
    deadline = time.monotonic() + timeout
    received = bytearray()
    while time.monotonic() < deadline:
        if not selector.select(max(0.0, deadline - time.monotonic())):
            break
        chunk = os.read(proc.stdout.fileno(), 65536)
        if not chunk:
            break
        received.extend(chunk)
        if PROMPT in received:
            return received.decode("utf-8", errors="replace")
    raise RuntimeError("Timed out waiting for Eran OS prompt:\n" + received.decode("utf-8", errors="replace"))


def main():
    commands = [
        ("memtest", "ALL MEMORY MANAGEMENT TESTS PASSED (PMM + HEAP + VMM)"),
        ("run /bin/hello.elf", "Hello from standalone Ring 3 User Space ELF binary!"),
        ("run /bin/hello.elf", "Hello from standalone Ring 3 User Space ELF binary!"),
        ("run /etc/os-release", "Invalid ELF32 binary executable"),
        ("version", "Eran OS Kernel v0.4.0"),
    ]
    proc = subprocess.Popen(
        ["qemu-system-i386", "-m", "32M",
         "-drive", f"format=raw,if=floppy,file={IMAGE},readonly=on",
         "-net", "none", "-display", "none", "-serial", "stdio", "-monitor", "none",
         "-no-reboot"],
        stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=None,
        bufsize=0,
    )
    try:
        with selectors.DefaultSelector() as selector:
            selector.register(proc.stdout, selectors.EVENT_READ)
            boot = read_prompt(proc, selector, timeout=30)
            if "PMM initialized. Free: 20480 KB, Used: 12288 KB" not in boot:
                raise RuntimeError("Unexpected boot memory accounting:\n" + boot)
            for command, expected in commands:
                proc.stdin.write((command + "\n").encode("ascii"))
                proc.stdin.flush()
                output = read_prompt(proc, selector)
                if expected not in output:
                    raise RuntimeError(f"{command}: missing {expected!r}\n{output}")
                if command == "run /bin/hello.elf" and "finished execution" not in output:
                    raise RuntimeError(f"ELF did not terminate cleanly:\n{output}")
                print(f"[PASS] {command}")
    finally:
        if proc.poll() is None:
            proc.terminate()
            try:
                proc.wait(timeout=3)
            except subprocess.TimeoutExpired:
                proc.kill()
                proc.wait()
    print("[RESULT] Core QEMU integration tests passed.")


if __name__ == "__main__":
    main()
