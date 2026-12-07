# Experiments

Runs that support or reject a single change. Read each with its note: several ran under
conditions that make them unfit for comparison with the main baselines.

| Files | Change | How it ran | Use it for |
| --- | --- | --- | --- |
| `run-local.*` | tape builder on a local copy with the automaton inlined (rejected) | 3 launches, unloaded M5 | the regression on string-heavy files |
| `clinger-ab.*` | short decimals by Clinger's fast path (`f6b211d`, kept) | old (`f4d76c4`) and new binaries, launches interleaved old/new, SIMD and scalar, 8 launches; load average about 9 from unrelated processes | **the before/after comparison**: both sides ran under the same load |
| `clinger-f6b211d.*` | same change | `make bench-paired`, 10 launches, under the same heavy load | nothing on its own: every ratio, including files without numbers, is 8-13% below the unloaded baseline `head-af2238b`, so it measures the load, not the change |
| `writer-frames-ab.*` | writer keeps open containers in a local array with the object bit (kept) | old (`4bc99de`) and new binaries, launches interleaved, SIMD and scalar, 10 launches, quiet machine | the before/after comparison |
| `scalar-escape-swar-ab.*` | portable build: escape scan 8 bytes per step (SWAR) instead of one (kept) | old (`e1c444e`) and new portable binaries, launches interleaved, 10 launches, quiet machine | the before/after comparison (SIMD builds compile the same code as before) |
| `pretty-indent-ab.*` | pretty writer: indents as 16-byte stores of spaces instead of a memset call per line (kept) | old (`a6987fa`) and new binaries, 6 launches interleaved, minimum of 100 runs per launch; hyperjson indent 4 against `YYJSON_WRITE_PRETTY` | the before/after comparison (raw minima per launch; not in the paired suite, which measures compact output) |
