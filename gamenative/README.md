# GameNative FEX patch series

This branch holds no FEX source. CI checks out an upstream `FEX-Emu/FEX` ref (default: the
newest `FEX-*` release tag), applies the patches listed in `series` in order with `git am`,
builds `libarm64ecfex.dll` and `libwow64fex.dll`, and packages them as a FEXCore `.wcp`.
The `main` and `upstream-main` branches of this repository mirror upstream and are not patched.

A patch that no longer applies fails the `source` job and names itself in the log. That is
the signal to rebase it or drop it. A patch is dropped when upstream merges the fix.

Version name: branch and PR builds are `<upstream release>-gn<SERIES_VERSION>-<branch sha>` with
versionCode 0, for example `2611.1-gn10-ab12cd3`. A `gn-<n>` tag builds a release: versionName
`<upstream release line>-gn` with versionCode `SERIES_VERSION`. The line drops the point release
(`FEX-2611.1` gives `2611-gn`), so the manifest id reads `2611-gn-10` and a later series installs
next to it. The release asset `FEXCore-<versionName>-<versionCode>.wcp` is the file to host as is;
its sha256 is in the job log and in the release notes. The job fails when `<n>` differs from
`SERIES_VERSION`. Bump `SERIES_VERSION` when the series changes and tag the merged commit
`gn-<SERIES_VERSION>` to release it. A tag build applies the series on the upstream release named
in `UPSTREAM`; PR, branch and manual builds use the newest `FEX-*` tag (or the `upstream_ref` input).

## Series

One patch per source. The series is generic: nothing in it is keyed to a game, and every
behaviour that is not a plain correctness fix is behind an env var.

| Patch | From | What | Upstream |
|---|---|---|---|
| 0001 windows-fixes-for-protected-launchers | Dmage22/FEX-D2 `d2r/clean` (11 commits squashed, plus 2d8b53d393) | Non-image section views, OS query for unknown executable pages, fault raise with `hlt` and the right exception code, stale NoExec retry (on the host exception path and in the FEX-2611 synchronous fault handler, with `InSyscallCallback` set so the invalidation cannot re-enter the invalidation lock through `NotifyMemoryFree`), PF/AF through context conversion (needs the ntdll export), disk-cache extents, compiler restart at inaccessible pages, `0x67` MOVS/STOS and FS/GS decode | analysis in FEX-Emu/FEX#5328; no PR yet |
| 0002 windows-anti-tamper-stepping-and-fault-delivery | tarikbc 0004, 0006, 0009, 0012, 0013, 0014, 0017 (v1.6.0, f4a686a0) squashed | Guest-visible protection of trapped pages, raw syscall return registers, volatile code regions, 512 MB code buffer, translation reuse, guest exceptions delivered straight into `KiUserExceptionDispatcher` on the guest stack (fast raise). Env gates: `FEX_EXP_SKIP_CALLRET_RESET=1` opts in; `FEX_EXP_FASTRAISE=0` opts out. The trapless fault path of tarikbc 0017 (`FEX_EXP_FASTTRAP`) is upstream since FEX-2611 and was dropped here. Volatile code regions were on by default here; 0004 makes them opt-in | FEX-Emu/FEX#6022, #6023; Wine bug 60461 |
| 0003 arm64ec-export-btcpu64notifynonimageviews | GameNative | Exports `BTCpu64NotifyNonImageViews` so ntdll only reports non-image views to a FEX that can take them | pairs with GameNative/proton-wine `dlls_arm64ec_emulator_notifications.patch` |
| 0004 windows-make-volatile-code-regions-opt-in | GameNative | Volatile code region detection (from 0003) runs only with `FEX_EXP_VOLATILE=1`; any other value or unset is off. On by default it misfires on JIT runtimes: TMNT: Shredder's Revenge (FNA/.NET) recompiles on its main thread, runs about 10x slower and never creates a D3D device. Age of Empires IV needs it and sets it in its overlay. Env gate: `FEX_EXP_VOLATILE=1` opts in | GameNative only |
| 0005 fexcore-fence-plain-loads-before-volatile-metadata-tso-loads | GameNative | With PE volatile metadata, a listed (TSO) load gets a `dmb ishld` in front when a plain load may precede it in the same metadata block, restoring x86 load order. Counter-Strike 2's CTSQueue pop let node->next and the tail sequence drift past its sequence re-check and crashed reading NULL+8. Outside metadata blocks nothing changes | GameNative only for now |
| 0006 fexofflinecompiler-load-the-config-before-initializing-logging | GameNative | The Windows offline compiler read `SilentLog` before any config was loaded and crashed at startup | to be sent upstream |
| 0007 codecache-rebase-relocation-offsets-to-the-code-buffer | GameNative | Since upstream #5840 relocation offsets are per compiled unit; the cache writer still stored them as code-buffer offsets, so every offline cache carried stale host pointers and un-rebased guest addresses. Offsets are rebased when a cache is generated or validated, and sorted on save | to be sent upstream |
| 0008 fexofflinecompiler-quote-process-all-child-arguments | GameNative | `process-all` passed child arguments unquoted, so exe names with spaces broke | to be sent upstream |
| 0009 codecache-copy-cached-code-to-a-writable-buffer-on-wow64 | GameNative | The WoW64 loader patched relocations into the read-only cache file mapping and killed the guest at start-up; it now gets a writable copy like ARM64EC (upstream #5658 covered ARM64EC only) | to be sent upstream |
| 0010 wow64-handle-exceptions-raised-before-the-first-thread | GameNative | The WoW64 exception handler read the thread state without a null check; a fault during `BTCpuProcessInit` (cache validation) killed the process silently. The overcommit path now runs before any thread access | to be sent upstream |
| 0011 codecache-keep-the-main-dispatcher-config-when-creating-the-validation-context | GameNative | The validation context's `InitCore` overwrote the shared signal handler config | to be sent upstream |
| 0012 windows-log-the-code-cache-load-phases-and-pre-thread-exceptions | GameNative | INFO lines for each phase of an offline cache load (map, copy, relocate, register, finalize, enable), visible with `FEX_SILENTLOG=0` | GameNative only |
| 0013 windows-honor-extendedvolatilemetadata-ranges-and-whole-module-entries | GameNative | Since FEX-2608 a block is relaxed only when a listed instruction lies in it, so `FEX_EXTENDEDVOLATILEMETADATA` ranges and whole-module entries did nothing. Option ranges now sit in their own list: a block entirely inside one runs without TSO for integer loads and stores (listed instructions and the Unity displacement accesses keep it); a block crossing a range edge keeps TSO; modules with only PE volatile metadata are unchanged (0005 holds). An entry keyed by image ID (`unityplayer.dll-<16 hex>`, the name hash XOR `SizeOfImage << 32 \| TimeDateStamp`) applies only to that build; another build is skipped with an INFO line. Opt-in through the env var only | GameNative only |
| 0014 codemap-record-indirect-jump-and-call-targets | GameNative | Code maps also record the targets of indirect jumps and calls, as `{site, target}` records (reserved entry with offset `0xffffffdd`, then two 12-byte `{file id, offset}` entries; 36 bytes), so offline code caches can cover code that is only reached indirectly. A pair is taken when the target misses the thread's L1 lookup cache: the miss path stores the branch's guest RIP, the dispatcher checks a per-thread table of seen pairs and only a new pair calls into FEXCore. Returns are not recorded; the L1 hit path is unchanged. `FEX_CODEMAPINDIRECTRESAMPLEMS` (default 500, 0 = off) drops a 4096-entry slice of each thread's L1 at that interval, an eighth of it in the first two minutes, so pairs whose target was already cached are seen too. `ParseCodeMap` skips the record. Env gate: `FEX_CODEMAPINDIRECTBRANCHES=1` opts in | GameNative only |
| 0015 codemap-flush-the-code-map-when-the-process-ends | GameNative | On Windows the code map writer only wrote its 4 KiB buffer when it was full, so the last part of every map was lost. `ProcessTerm` (ARM64EC) and `BTCpuProcessTerm` (WoW64) now write it when the process ends itself: before the other threads are terminated (waits for the writer lock) and after (only tries the lock). After that each append is written at once, so code compiled during DLL detach is kept. A process terminated by another process still loses the last buffer. Map format unchanged | GameNative only |
| 0016 codemap-add-extension-records-and-the-codemapext | GameNative | Extension record for code maps: reserved entry with offset `0xffffffdc`, then kind (u8), version (u8), 0 (u16) and payload length (u32), then the payload, zero-padded to a multiple of the 12-byte entry size (the length includes the padding), so a reader can skip a kind it does not know. `FEX_CODEMAPEXTENSIONS` is a bit mask of the kinds to write (bit kind - 1); default 0 writes none and the map is byte-identical to gn-9. `ParseCodeMap` skips the record. APITests `CodeMap` test (not built by CI, which sets `BUILD_TESTING=False`) | GameNative only |
| 0017 codemap-record-code-pages-that-change-after-tran | GameNative | Extension kind 3 (36 bytes): file id, page offset and reasons (u8 bit set) for a 4 KiB page of a mapped file that held translated code when it was write-faulted (bit 0), made writable (bit 1), flushed from the instruction cache (bit 2) or written by another process (bit 4), or when an entry on it was translated again from different guest bytes (bit 3; FEX keeps a 64-bit hash of the guest bytes per translated entry in a file, at most 1M). Once per page and reason: each record has one bit. Env gate: `FEX_CODEMAPEXTENSIONS` bit 2 (value 4) | GameNative only |
| 0018 codemap-record-entries-after-a-context-restore-o | GameNative | Extension kind 2 (36 bytes): file id, entry offset and a flag, once per entry and flag. Bit 0: execution continued at the entry after the thread's context was replaced (ARM64EC `SyncThreadContext` with a new non-native RIP; WoW64 syscall after which RIP is not the return address). Bit 1 (ARM64EC): native code called or returned to the entry; the JIT entry from native code marks the indirect branch site field, and the dispatcher check from 0014 records it (with 0014 off only that check is emitted). Env gate: `FEX_CODEMAPEXTENSIONS` bit 1 (value 2) | GameNative only |
| 0019 codemap-record-the-guest-blocks-that-ran | GameNative | Extension kind 1: the start of each guest block of a mapped file that ran, also inside multiblock regions. Each block of such a region starts with one branch to a stub; the first run records the block and replaces the branch with a nop, so a block then costs one nop. The stub holds offsets only (no new relocation) and caches are saved before their code runs, so loaded code always has fresh markers. Record: file id, page count, then per 4 KiB page a LEB128 page gap and block count, a Rice parameter and the Rice-coded offset gaps (about 1 byte per block); at most 4000 payload bytes per record; a page can appear again with more blocks. Written when 131072 blocks are pending, after 10 s, and at exit. The bit changes the generated code, so it is part of the code cache key when set (caches must be generated with it). Env gate: `FEX_CODEMAPEXTENSIONS` bit 0 (value 1); with the bit clear the generated code, cache key and map are unchanged | GameNative only |
| 0020 codemap-count-how-often-guest-blocks-ran-and-wh | GameNative | Extension kind 4: for each guest block of a mapped file that ran, the number of runs up to 255 (255 = 255 or more) and a bucket of the time from process start to its first run (< 10 s, < 30 s, < 60 s, < 120 s, < 300 s, < 600 s, < 1800 s, later). The kind 1 marker is emitted and its stub counts runs inline (load, subtract, store: no flags, no spill, no call); it enters the handler on the first run and on the 255th run, which replaces the head branch with a nop, so a block then costs one nop. Counters sit in a padded area after the stubs; counts of freed code buffers are read before the free. Record: the kind 1 page coding of the offsets, a u8 count per block and a 4-bit bucket per block; new blocks written in kind 1's batches with their counts so far, and all blocks again at exit (readers take the larger count). Part of the code cache key when set. Env gate: `FEX_CODEMAPEXTENSIONS` bit 3 (value 8); with the bit clear the generated code, cache key and map are unchanged | GameNative only |
| 0021 codemap-record-the-instruction-families-decoded | GameNative | Extension kind 5 (36 bytes): file id and a bit set of instruction families decoded in the file's code (x87, MMX, SSE3, SSSE3, SSE4.1, SSE4.2, AVX, AVX2, FMA, BMI1, BMI2, LZCNT, POPCNT, AES, SHA, PCLMUL, RDRAND, RDSEED, F16C, REP string ops, SYSCALL/SYSENTER, INT n, 32-bit code), classified from instruction bytes at decode time. Each record is the file's families so far, written with kind 1/kind 4 batches (without those bits: on a decode at least 10 s after the last write) and at exit, only when the file's families changed; a batch that writes it commits the code map buffer, so killed processes keep it; after exit, new bits at once. Readers OR the records of a file. Env gate: `FEX_CODEMAPEXTENSIONS` bit 4 (value 16) | GameNative only |
| 0022 codemap-record-guest-instructions-with-unaligne | GameNative | Extension kind 6 (36 bytes): file id, instruction offset and class (1 atomic read-modify-write, 2 load-acquire/store-release) for a guest instruction whose host access the unaligned access handler handled; guest RIP from `RestoreRIPFromHostPC`; once per instruction and class of a mapped file, at most 32768 per class. Env gate: `FEX_CODEMAPEXTENSIONS` bit 5 (value 32) | GameNative only |
| 0023 codemap-summarize-the-guest-code-translated-by | GameNative | Extension kind 7 (72 bytes): regions, decoded blocks and guest bytes translated from mapped files and from other memory, counted at decode time; running totals written with the kind 5 state (batches, or the decode-time 10 s rule) and at exit, only when they changed (readers take the record with the larger totals, the maximum of each field). Env gate: `FEX_CODEMAPEXTENSIONS` bit 6 (value 64) | GameNative only |
| 0024 codemap-write-code-maps-without-code-caching | GameNative | `EnableCodeMap` (`FEX_ENABLECODEMAP`, default 0) makes the Windows image tracker write a code map like `EnableCodeCachingWIP` does, without turning on code caching: no cache is loaded or enabled and the code buffer does not start at its maximal size. Extension records and the kind 1/4 block markers depend only on the writer and `FEX_CODEMAPEXTENSIONS`, so they work with caching off. Not part of the code cache key. With the option off nothing changes. Env gate: `FEX_ENABLECODEMAP=1` opts in | GameNative only |
| 0025 windows-do-not-use-the-process-heap-under-thread | GameNative | Nothing under `ThreadCreationMutex` allocates from the Windows process heap any more: the image path (`GetSectionFilePath`) and the code cache path are converted into FEX's own memory, and the code map file is opened when the writer is created at process start instead of on the first append. A thread growing the heap holds the heap lock and waits for that mutex in `NotifyMemoryAlloc`, so a heap allocation in the image map path deadlocked at start with code caching on. Lock order and cache load order unchanged. Manual test: `tests/heap-loader-stress.c` | upstream code; issue to be filed |

Left out of 0002 on purpose: tarikbc 0002 (hides the emulator from the guest), 0007 (rewrites
ntdll export bytes to pass one game's hook check), 0008 (debug tool), 0010 (obsolete on Proton
11.0-2), 0016 (hooks `powrprof` from the exit thunk; the fix belongs in Wine, bug 60462).
Left out of 0001: dmage22's log-level change (cosmetic), the entry-block NoExec log cap (238fe0a6b9), ba8346d046 (superseded by 2d8b53d393), and the next-page probe for full NoExec faults (ba05439d66: it changes the fault address the guest sees, on WoW64 too).

Patch 0002 was rebased onto 0001 by hand: the volatile-code and translation-reuse hooks in
`Core.cpp` sit after 0001's compile restart point, and the fast raise replaces the final
`NtRaiseException` in `RaiseException`. FEX-2611 delivers JIT-raised guest faults on arm64ec
without a host trap itself, so 0002's own trapless path went at the 2611 rebase, and 0001's stale
NoExec retry hooks upstream's synchronous handler as well as the host exception path.

Dropped at FEX-2611 because upstream merged them: the `NtDllRedirectionLUTSize` 32-bit load
(FEX-Emu/FEX#6021) and the kept-guest-loads IR change (FEX-Emu/FEX#6069).

Applies on `FEX-2611.1` (`UPSTREAM`).

## When upstream changes

`gamenative-upstream-check.yml` applies the series on the newest release tag and on upstream `main`
every Monday. A red run names the patch that no longer applies.

To move the series:

    gamenative/rebase.sh FEX-2611

It clones upstream at that ref, applies the series with a 3-way merge, and rewrites `patches/`
and `series` from the result. On a conflict it leaves the checkout in place and prints the
next commands: fix the file, `git am --continue` (or `git am --skip` when upstream already has
the fix), then `rebase.sh --regen <checkout>`. Afterwards update the table above, write the new
ref to `UPSTREAM` and bump `SERIES_VERSION`. The patch headers (author, subject, body, upstream links) survive the rewrite.

## Adding a patch

1. `git format-patch --no-signature --zero-commit -1 <sha>` on top of the applied series.
2. Put it in `patches/`, append its name to `series`, add a row above with the upstream link.
3. Bump `SERIES_VERSION`.
