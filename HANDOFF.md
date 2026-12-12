# OffsetFix3

Branch: `offset-fix`, baseline `3cc01d29`, worktree `C:/recomp-fast/OffsetFix/wt`.

State: the vertex-index-offset fix is implemented and builds. OffsetFix2's source findings (hardware min/max clamp absent; `AllocateBeyond` byte-base underflow; the translated shader shifting the wrapped byte base before the vertex displacement, a dword 2^30 too high; 16-bit restart markers excluded from the high-index census) are all addressed:

- `vertex_window.h`: `Index(index,offset,least,most)` clamps between the chip's bounds and wraps through 24 bits; `Reach` reports whether a counted range crosses the wrap; `Dword`/`Texel` add the vertex's byte displacement to the biased byte base BEFORE shifting to dwords/texels.
- `shader_translator.cpp`: the vertex fetch keeps the base in bytes, adds `index*stride*4`, then shifts (`>>2` dwords, `>>4` texels).
- `renderer_arena.cpp`: `AllocateBeyond` removed (always `Allocate`); `WriteIndices`/`WriteCountedIndices`/`WriteMappedIndices` map each index through `Index`, set `DrawPlace::indexed`/`nonlinear`, and count wrapped biased bases; `EncodeIndices16` includes the 0xFFFF restart marker in the high-index census.
- `renderer_draw.cpp`: counted draws the offset clamps or wraps are given an index buffer (`WriteCountedIndices`); op emission covers `place.indexed`.
- `renderer_state.h` / `renderer_diagnostics.cpp`: counters and the end-of-run report updated (`windowsWrappedBase`, `drawsPastIndexBounds`).
- `tests/vertex_window_test.cpp`: rewritten for the new API; passes.

PC evidence (RTX 5080, robust buffer access + GPU-assisted validation, `MW2_INDEX_OFFSET=1`, `MW2_TRACE_INDEX_WINDOWS=1`):
- BO3 multiplayer (`D:/recomp/OffsetFix/bo3-off2-stderr.log`): 5333 offset draws, all mapped per index (clamp/wrap applied); 0 GPU-AV out-of-bounds errors; no faults.
- BO2 campaign (`D:/recomp/OffsetFix/bo2-camp.log`): offset draws mapped per index; 0 validation errors; no faults.
- Baseline comparison (`D:/recomp/OffsetFix/bo3-old-stderr.log`): offset=65534 draws TRUNCATED (window past the buffer's declared extent), the faulty arithmetic the fix replaces.

Next: commit on `offset-fix`; Flip proof queued through Main (fault repro then fixed-vs-old ABBA, >=6 runs/arm) once `device-locks/flip.lock/owner.txt` frees; write `D:/recomp/OffsetFix/report.md`.

Evidence: `D:/recomp/OffsetFix/`. Existing fault log: `D:/recomp/NextFinal/flip/logs/dmesg-bo2-new1-after.txt`, lines 14654–14660, UCHE read translation fault at 0x16C5F05000.