# Presenting hyperjson at a hackathon

A three-minute talk, a setup checklist, and answers to the questions judges tend to ask. The live page is at https://sagarchive.github.io/hyperjson/ and works offline: open `docs/index.html` from a clone.

## Before you go on stage

```bash
git clone https://github.com/sagarchive/hyperjson && cd hyperjson
make fetch-real        # corpora and the other libraries, needs a network
make bench_real        # builds the comparison
./bench_real data      # run once so the first run is not cold on stage
```

Keep a terminal with that last command ready and the page open in a browser tab. Append `?noload` to the URL to skip the loader when you rehearse. If the network fails, the page still works and the numbers on it are the ones from the README.

## The talk

**0:00, the hero (40 s).** Let the loader play, then leave the page alone. "This line of JSON is being scanned right now. The orange bytes are the structure: brackets, colons, commas. Watch the counter: it takes five steps. Now I switch to one byte per step." Click "1 byte per step" and let it run. "Same answer, 139 steps. That gap is the whole idea."

**0:40, the problem (20 s).** Scroll one screen. The sentence lights up as you scroll. "Every program reads one field out of a big document. A normal parser reads every byte and builds a tree of everything. That caps it near one gigabyte a second."

**1:00, how it finds structure (50 s).** Scroll slowly through the pinned section; it advances on scroll, so you control the pace. At step two point at the orange `e`: "an escaped quote does not count." At step three: "each quote flips a switch, and a few shift-and-XOR instructions flip it for 64 bytes at once." At step four: "everything left over is structure, and we never looked inside the strings." If someone asks, type their own JSON into the field.

**1:50, the race (30 s).** The lines fill by themselves when the section scrolls into view. "Add up one field in 40 MB of tweets. Top two are simdjson and yyjson. Bottom two are us, on one core and on all ten. Slowed 350 times so you can watch."

**2:20, the numbers (30 s).** Hover the list. "Fifteen times the best other engine on all cores. And here are the rows we lose: writing trees back out on number-heavy files, tiny-value documents, the no-SIMD fallback. Those are the next things I fix."

**2:50, close (10 s).** Scroll to the orange screen. "Headers only, no dependencies. It is on GitHub."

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
