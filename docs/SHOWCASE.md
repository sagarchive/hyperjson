# Presenting hyperjson at a hackathon

A three-minute talk, a setup checklist, and answers to the questions judges tend to ask. The live page is at https://sagarchive.github.io/hyperjson/ and works offline: open `docs/index.html` from a clone.

## Before you go on stage

```bash
git clone https://github.com/sagarchive/hyperjson && cd hyperjson
make fetch-real        # corpora and the other libraries, needs a network
make bench_real        # builds the comparison
./bench_real data      # run once so the first run is not cold on stage
```

Keep a terminal with that last command ready and the page open in a browser tab. If the network fails, the page still works and the numbers on it are the ones from the README.

## The talk

**0:00, the problem (30 s).** "Every service that touches JSON reads one field out of a big document. The standard approach reads every byte one at a time and builds a tree of everything. That caps out around 1 GB per second per core, and most of the work is wasted."

**0:30, the race (30 s).** Open the page and run the race. "Same question, add up one field in 40 MB of tweets. Those four bars fill at each engine's real measured speed, slowed 350 times. The two on top are simdjson and yyjson, the fastest JSON libraries I know of. The bottom one is ours on all cores."

**1:00, what SIMD changes (45 s).** Scroll to the duel and press Play. "SIMD means one instruction looks at 16, 32 or 64 bytes. Both lanes find exactly the same structure. One takes 52 steps, the other takes 4." Then the masks demo: type a string with an escaped quote and press Show all. "A quote flips a switch. A few shift-and-XOR instructions flip it for 64 bytes at once, so we know which bytes are inside strings without reading them."

**1:45, the honest numbers (30 s).** Scroll to the numbers. "3.6 times faster on one core for field extraction, 15 times across cores. Here are the places we lose: writing trees back out on number-heavy files, and building trees from documents made of tiny values. yyjson is still faster there, and those are the next things I fix."

**2:15, live run (30 s).** Switch to the terminal and show `./bench_real data` output. Point at the `extract` and `query` lines.

**2:45, close (15 s).** "Headers only, no dependencies, C++20. Proofs for the bit tricks, fuzzed against three other parsers. Repository is on GitHub."

## Questions you will get

**Why not just use simdjson?** simdjson is excellent and uses the same stage-1 idea. The difference is what happens after it: hyperjson can answer a query or extract a field straight from the bit masks without building anything, and it can split one document across cores. On a full tree build the two are close.

**Are the numbers real?** Yes, from `make bench-all` on an Apple M5, best of 15 runs, every library checked to return the same answer. They are single-machine numbers.

**What about x86?** The AVX2, AVX-512 and SSE4.2 kernels pass every test, but only on an emulator or under Rosetta, so they are verified for correctness and not timed. Do not quote an x86 speed.

**How do you know it is correct?** All 283 required JSONTestSuite cases, 215 million fuzz inputs compared with yyjson, a four-parser agreement check, z3 proofs of the bit tricks, and sanitizer runs.

**What is the catch?** The instruction set is chosen at compile time, so x86 builds need `-mavx2` or `-march=native`. Input should be readable for 64 bytes past its end (the library copies when it cannot tell). Tree building is 25% slower than yyjson on documents made of many tiny values, and writing trees out is slower on number-heavy files.

**Who would use it?** Anything that scans a lot of JSON and keeps a little of it: log pipelines, API gateways, data loaders. That is the intended use, not a claim about existing users.

## Claims to avoid

- "Faster than everything": it is not, see the right-hand column on the page.
- Any x86 or AVX-512 throughput number.
- "Production ready": there is only one release so far, no license yet, and the CI files have not been run.
