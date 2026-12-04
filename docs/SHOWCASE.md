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

**0:00, the hero (30 s).** Leave the page on the first screen. "That stream is JSON. Every row that crosses the line has been scanned 64 bytes at a time; the coloured bytes are the structure, the brackets, colons and commas. A normal parser reads those rows one byte at a time and tops out near one gigabyte a second."

**0:30, how it finds structure (45 s).** Scroll to section 01 and type into the box, ideally an escaped quote. "One compare finds every quote in 64 bytes. Each quote flips a switch, and six shift-and-XOR steps flip it for all 64 at once, so we know what is inside a string without reading it. The orange e is an escaped quote: it does not count."

**1:15, no tree (30 s).** Scroll to section 02; the race starts by itself. "Add up one field in 40 MB of tweets. simdjson and yyjson, the fastest libraries I know, walk the whole document. hyperjson answers from the bit masks: 3.6 times faster on one core, 15.7 times on ten."

**1:45, every core (20 s).** Section 03, click the chunks. "A chunk cut from the middle cannot know whether it starts inside a string, so it scans under both answers and a prefix XOR picks the right one. One bit crosses each boundary."

**2:05, the losses (35 s).** Section 04, click "Where yyjson wins". "And here is where it loses: dense documents made of tiny values, writing doubles, the no-SIMD fallback. Every number is reproducible with one make command."

**2:40, close (20 s).** Section 05: "Copy the headers, include, done", then the GitHub button.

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
