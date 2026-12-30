# Eran OS: next-stage engineering roadmap

## v0.5 core-safety candidate

Base revision: `6291c1369c94a7228c737d27bc3d60f3a165feb1` (GitHub main).

This candidate retains the independent 32-bit freestanding kernel, existing shell,
desktop, AI experiment and apps. The goal is to make the underlying OS safer
before extending the UI or adding packages.

- Shared fixed memory layout: reserved bootstrap, user image/stack, 4 MiB
  supervisor heap and free page frames no longer overlap.
- PMM safeguards: address alignment, reserved-frame preservation, duplicate
  free handling, partial bitmap words and oversized memory inputs.
- ELF32: reject malformed headers, unsupported dynamic executables, out-of-bounds
  offsets and segments, overlap and invalid entry points before copying.
- Ring 3: only the reserved user arena is initially user-accessible; bounded
  NUL-terminated SYS_WRITE pointers. One static ELF program at a time.
- Kernel build capacity guard and linker stack-overlap assertion; dependency files
  ensure header edits trigger recompilation.
- RamFS: remove unconditional raw disk writes to LBA 1000. Keep the ATA driver
  available but do not persist files until a filesystem owns a mounted volume.
- Networking: explicitly label the existing synthetic ICMP/TCP/HTTP results.

## Verification and limitations

`make test-core` validates production PMM and ELF parser logic on the development
host. `make all` assembles and links the real kernel; `make test` and
`python3 tools/test_framework.py` are QEMU runtime checks. The focused
`python3 tools/test_core_runtime.py` additionally checks the memory diagnostics,
repeated ELF execution and malformed-file rejection against separate prompts. Test each release in
an isolated VM with a disposable disk image before real-hardware use.

The kernel is not production-ready. It uses a fixed 32 MiB RAM profile, maps
the first 16 MiB, uses a single fixed-address user arena (not independent process
address spaces), does not yet recover from arbitrary user-mode exceptions, and
does not implement the full POSIX ABI. The heap and scheduler require concurrency
and lifecycle auditing. PMM frames above the identity map require virtual mapping
before dereferencing. Networking is a simulation and RamFS data is lost on reboot.
The local AI is a small intent classifier/rule-based experiment, not a native LLM.

## Next milestones (proposed, not completed)

| Priority | Milestone | Acceptance criteria |
|---|---|---|
| 1 | Runtime security and stability | Isolated page directories; safe syscall copy-in/out; user faults terminate only the application; process/stack resources are reclaimed; QEMU negative tests pass. |
| 2 | Real storage | Virtual block device and filesystem ownership; directory-aware file operations; data survives reboot on a disposable disk; sector bounds and failure tests. |
| 3 | Real networking | e1000 DMA rings, NIC register access, ARP resolution, IPv4/ICMP with actual packets, TCP handshake/ACK/retransmission; verify against a controlled QEMU peer. |
| 4 | Modern platform | UEFI boot path, firmware memory map, 64-bit kernel, APIC interrupts, framebuffer and disk/input driver coverage. |
| 5 | Workstation | Responsive pixel-rendered UI, independent app processes, event-driven input, package format and SDK. |
| 6 | Private AI | Ring 3 service with structured actions, capability-based permissions and measured local-model inference. |

Keep the 32-bit working target available until a 64-bit build independently boots
and passes regression tests. Do not claim physical hardware compatibility or
network interoperability from log-string smoke tests.
