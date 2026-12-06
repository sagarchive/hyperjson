CXX ?= g++
CC ?= cc
CXXSTD := -std=c++20 -Wall -Wextra
CXXFLAGS_NATIVE := -O3 -march=native $(CXXSTD)
CXXFLAGS_PORTABLE := -O3 -DHYPERJSON_FORCE_SCALAR $(CXXSTD)
TP := -Ithird_party

# Pinned versions for reproducible head-to-head numbers.
SIMDJSON_TAG := v3.10.1
YYJSON_TAG := 0.10.0
SIMDE_TAG := v0.8.2
GH := https://raw.githubusercontent.com
DATA := $(GH)/simdjson/simdjson-data/master/jsonexamples

UNAME := $(shell uname -s)
ifeq ($(UNAME),Darwin)
LIBFILE := libhyperjson.dylib
SHARED := -dynamiclib
else
LIBFILE := libhyperjson.so
SHARED := -shared -fPIC
endif

# One binary per test suite; each takes the data directories it needs as arguments.
SUITES := tests_hyperjson tests_write tests_dom tests_mut tests_edit tests_stream tests_serde
ARGS_tests_dom := data
ARGS_tests_mut := data third_party/jsonpatch
ARGS_tests_stream := data third_party/jsontestsuite

.PHONY: bench-mem all test test-tier test-c test-python test-portable test-sse test-simde-avx2 test-simde-avx512 test-asan test-big \
        prove exhaustive conformance fuzz fuzz-standalone fuzz-oracle bench bench-all coverage lib \
        fetch-real fetch-extra gen-corpora clean

all: test bench

# ---------------------------------------------------------------- tests
$(SUITES): %: %.cpp $(wildcard hyperjson*.hpp) yyjson.o
	$(CXX) $(CXXFLAGS_NATIVE) $(TP) $< yyjson.o -o $@

test: $(SUITES) test-c
	@for t in $(SUITES); do echo "== $$t"; ./$$t $(ARGS_$$t) || exit 1; done

# each suite again with a different instruction-set tier or a checker
define RUN_SUITES
	$(CC) $(2) -c third_party/yyjson.c -o $(3)_yyjson.o
	@for t in $(SUITES); do \
	  case $$t in tests_dom) a="data";; tests_mut) a="data third_party/jsonpatch";; tests_stream) a="data third_party/jsontestsuite";; *) a="";; esac; \
	  echo "== $$t ($(1))"; $(CXX) $(2) $(CXXSTD) $(TP) $$t.cpp $(3)_yyjson.o -o $(3)_$$t && $(4) ./$(3)_$$t $$a || exit 1; done
endef

test-portable:
	$(call RUN_SUITES,scalar,-O2 -DHYPERJSON_FORCE_SCALAR,t_scalar,)

# SSE4.2 + PCLMUL; on Apple silicon this runs under Rosetta.
test-sse:
ifeq ($(shell uname -m),arm64)
	$(call RUN_SUITES,SSE4.2 under Rosetta,-O2 -arch x86_64 -msse4.2 -mpclmul,t_sse,arch -x86_64)
else
	$(call RUN_SUITES,SSE4.2,-O2 -msse4.2 -mpclmul,t_sse,)
endif

# Real hardware tier: make test-tier ISA_FLAGS="-mavx2 -mpclmul"
test-tier:
	$(call RUN_SUITES,$(ISA_FLAGS),-O2 $(ISA_FLAGS),t_tier,)

# AVX2 / AVX-512 emulated by SIMDe on any CPU: checks correctness, says nothing about speed.
test-simde-avx2:
	$(call RUN_SUITES,AVX2 via SIMDe,-O2 -DHYPERJSON_SIMDE_AVX2 $(TP) -Wno-pass-failed,t_avx2,)

test-simde-avx512:
	$(call RUN_SUITES,AVX-512 via SIMDe,-O2 -DHYPERJSON_SIMDE_AVX512 -DHYPERJSON_SIMDE_VBMI $(TP) -Wno-pass-failed,t_avx512,)

COMMA := ,
test-asan:
	$(call RUN_SUITES,ASan+UBSan,-O1 -g -fsanitize=address$(COMMA)undefined -fno-sanitize-recover=undefined,t_asan,)

# The C interface (compiled as C) and the Python binding.
lib: $(LIBFILE)
$(LIBFILE): hyperjson_c.cpp hyperjson_c.h $(wildcard hyperjson*.hpp)
	$(CXX) $(CXXFLAGS_NATIVE) $(SHARED) -fvisibility=hidden -DHJ_BUILDING hyperjson_c.cpp -o $@

test-c: tests_c.c hyperjson_c.cpp hyperjson_c.h $(wildcard hyperjson*.hpp)
	$(CXX) $(CXXFLAGS_NATIVE) -c hyperjson_c.cpp -o hyperjson_c.o
	$(CC) -O2 -Wall -Wextra -c tests_c.c -o tests_c.o
	$(CXX) tests_c.o hyperjson_c.o -o tests_c
	./tests_c

test-python: lib
	python3 -I bindings/python/test_hyperjson.py

# > 4 GiB documents; needs about 5 GB of free RAM.
test-big: tests_big.cpp $(wildcard hyperjson*.hpp)
	$(CXX) $(CXXFLAGS_NATIVE) $< -o tests_big
	./tests_big

# JSONTestSuite (nst/JSONTestSuite): y_ must pass validate(), n_ must fail.
conformance: conformance.cpp hyperjson.hpp
	$(CXX) $(CXXFLAGS_NATIVE) conformance.cpp -o conformance_hyperjson
	./conformance_hyperjson third_party/jsontestsuite

# ---------------------------------------------------------------- proofs
prove:
	python3 -I proofs/prove.py

exhaustive: proofs/exhaustive.cpp hyperjson_write.hpp
	$(CXX) $(CXXFLAGS_NATIVE) -I. $< -o proofs/exhaustive
	./proofs/exhaustive

# ---------------------------------------------------------------- fuzzing
# Apple clang has no libFuzzer runtime: `fuzz` needs a full LLVM (FUZZ_CXX); the standalone driver
# (mutation fuzzing, no coverage feedback) works with any compiler.
FUZZ_CXX ?= /opt/homebrew/opt/llvm/bin/clang++
FUZZ_CC ?= /opt/homebrew/opt/llvm/bin/clang
FUZZ_FLAGS := -O1 -g -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined
FUZZ_SECONDS ?= 300
FUZZ_ITER ?= 300000
SAN := -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined

yyjson.o: third_party/yyjson.c
	$(CC) -O3 -march=native -c $< -o $@
yyjson_san.o: third_party/yyjson.c
	$(CC) $(SAN) -c $< -o $@
# simdjson is built uninstrumented (it trips UBSan on its own code and is the oracle, not the subject)
simdjson.o: third_party/simdjson.cpp
	$(CXX) -O2 -std=c++20 -c $< -o $@

fuzz_differential: fuzz/fuzz_differential.cpp hyperjson.hpp
	$(FUZZ_CC) -O1 -g -fsanitize=address,undefined -c third_party/yyjson.c -o yyjson_fuzz.o
	$(FUZZ_CXX) $(FUZZ_FLAGS) -std=c++20 -I. $(TP) fuzz/fuzz_differential.cpp yyjson_fuzz.o -o fuzz_differential

fuzz: fuzz_differential
	mkdir -p fuzz/corpus
	cp third_party/jsontestsuite/y_*.json fuzz/corpus/ 2>/dev/null || true
	./fuzz_differential fuzz/corpus -max_total_time=$(FUZZ_SECONDS) -max_len=4096 -print_final_stats=1

# fuzz-standalone: the differential, lenient and API harnesses, each driven by fuzz/standalone_fuzz.cpp.
fuzz-standalone: yyjson_san.o
	$(CXX) $(SAN) $(CXXSTD) -I. $(TP) fuzz/fuzz_differential.cpp fuzz/standalone_fuzz.cpp yyjson_san.o -o fuzz_diff_standalone
	$(CXX) $(SAN) $(CXXSTD) -I. $(TP) fuzz/lenient_fuzz.cpp fuzz/standalone_fuzz.cpp yyjson_san.o -o fuzz_lenient_standalone
	$(CXX) $(SAN) $(CXXSTD) -I. $(TP) -Ifuzz fuzz/api_fuzz.cpp fuzz/standalone_fuzz.cpp yyjson_san.o -o fuzz_api_standalone
	./fuzz_diff_standalone fuzz/corpus -n $(FUZZ_ITER)
	./fuzz_lenient_standalone fuzz/corpus -n $(FUZZ_ITER)
	./fuzz_api_standalone fuzz/corpus -n $(FUZZ_ITER)

# fuzz-oracle: hyperjson, yyjson, simdjson and serde_json (Rust) must agree on what is valid. Needs cargo.
fuzz-oracle: yyjson_san.o simdjson.o
	cd fuzz/serde_oracle && cargo build --release -q
	$(CXX) $(SAN) $(CXXSTD) -I. $(TP) fuzz/oracle_fuzz.cpp fuzz/standalone_fuzz.cpp simdjson.o yyjson_san.o \
	  fuzz/serde_oracle/target/release/libserde_oracle.a -o fuzz_oracle_standalone
	./fuzz_oracle_standalone fuzz/corpus -n $(FUZZ_ITER)

# ---------------------------------------------------------------- benchmarks
# Each bench links yyjson and simdjson built from third_party (run `make fetch-real` once).
BENCH_DEPS := yyjson.o third_party/simdjson.cpp
bench_hyperjson: bench_hyperjson.cpp hyperjson.hpp
	$(CXX) $(CXXFLAGS_NATIVE) $< -o $@
bench: bench_hyperjson
	./bench_hyperjson

bench_real bench_small bench_dom bench_stream bench_mem: %: %.cpp $(wildcard hyperjson*.hpp) yyjson.o
	$(CXX) $(CXXFLAGS_NATIVE) $(TP) $< third_party/simdjson.cpp yyjson.o -o $@
bench_edit: bench_edit.cpp $(wildcard hyperjson*.hpp) yyjson.o
	$(CXX) $(CXXFLAGS_NATIVE) $(TP) $< yyjson.o -o $@

# Paired hyperjson / yyjson samples (alternating order, raw rows in CSV) for both the SIMD and
# the scalar build, then medians, paired bootstrap 95% CIs and verdicts (tools/paired_stats.py).
bench_paired: bench_paired.cpp $(wildcard hyperjson*.hpp) yyjson.o
	$(CXX) $(CXXFLAGS_NATIVE) $(TP) $< yyjson.o -o $@
bench_paired_scalar: bench_paired.cpp $(wildcard hyperjson*.hpp) yyjson.o
	$(CXX) $(CXXFLAGS_PORTABLE) $(TP) $< yyjson.o -o $@
# Hardware counters per stage (macOS: run with sudo; Linux: perf_event_paranoid <= 2).
bench_counters: bench_counters.cpp $(wildcard hyperjson*.hpp) yyjson.o
	$(CXX) $(CXXFLAGS_NATIVE) $(TP) $< yyjson.o -o $@ $(if $(filter Darwin,$(shell uname -s)),-ldl,)
bench_counters_scalar: bench_counters.cpp $(wildcard hyperjson*.hpp) yyjson.o
	$(CXX) $(CXXFLAGS_PORTABLE) $(TP) $< yyjson.o -o $@ $(if $(filter Darwin,$(shell uname -s)),-ldl,)
LAUNCHES ?= 20
SAMPLES ?= 31
PAIRED_OUT ?= bench/results/paired
bench-paired: bench_paired bench_paired_scalar
	mkdir -p bench/results
	CXX="$(CXX)" CC="$(CC)" python3 -I tools/bench_meta.py $(PAIRED_OUT).meta.json launches=$(LAUNCHES) samples=$(SAMPLES) \
	  "simd_flags=$(CXXFLAGS_NATIVE)" "scalar_flags=$(CXXFLAGS_PORTABLE)" "yyjson_flags=-O3 -march=native"
	echo "build,launch,workload,lib,sample,ns_per_op,bytes" > $(PAIRED_OUT).csv
	for l in $$(seq 1 $(LAUNCHES)); do \
	  ./bench_paired data $(PAIRED_OUT).csv simd $$l $(SAMPLES) && ./bench_paired_scalar data $(PAIRED_OUT).csv scalar $$l $(SAMPLES) || exit 1; done
	python3 -I tools/paired_stats.py $(PAIRED_OUT).csv $(PAIRED_OUT)

# Build-to-build (code layout) noise: the unchanged SIMD source built with its code at
# different offsets (padding ahead of it, two link orders); launches interleave the builds.
LAYOUT_PADS ?= 0 16 32 48
LAYOUT_LAUNCHES ?= 5
LAYOUT_DIR := bench/results/layout-bin
bench-layout: yyjson.o
	mkdir -p $(LAYOUT_DIR)
	for p in $(LAYOUT_PADS); do \
	  $(CXX) $(CXXFLAGS_NATIVE) $(TP) -DHJ_LAYOUT_PAD=$$p bench_paired.cpp yyjson.o -o $(LAYOUT_DIR)/pad$$p-a || exit 1; \
	  $(CXX) $(CXXFLAGS_NATIVE) $(TP) -DHJ_LAYOUT_PAD=$$p yyjson.o bench_paired.cpp -o $(LAYOUT_DIR)/pad$$p-b || exit 1; done
	CXX="$(CXX)" CC="$(CC)" python3 -I tools/bench_meta.py $(PAIRED_OUT)-layout.meta.json launches=$(LAYOUT_LAUNCHES) samples=$(SAMPLES) \
	  "pads=$(LAYOUT_PADS)" "simd_flags=$(CXXFLAGS_NATIVE)"
	echo "build,launch,workload,lib,sample,ns_per_op,bytes" > $(PAIRED_OUT)-layout.csv
	for l in $$(seq 1 $(LAYOUT_LAUNCHES)); do for p in $(LAYOUT_PADS); do for o in a b; do \
	  $(LAYOUT_DIR)/pad$$p-$$o data $(PAIRED_OUT)-layout.csv layout-pad$$p-$$o $$l $(SAMPLES) || exit 1; done; done; done
	python3 -I tools/paired_stats.py $(PAIRED_OUT)-layout.csv $(PAIRED_OUT)-layout

# usage: make bench-all   (several minutes; run on a quiet machine)
bench-all: bench_real bench_small bench_dom bench_edit bench_stream bench_mem
	./bench_real data
	./bench_small data/gen
	./bench_dom data
	./bench_edit data/twitter.json
	./bench_stream data
	@$(MAKE) --no-print-directory bench-mem

# peak resident memory of one parse (MB, the input copy subtracted), one process per library
bench-mem: bench_mem
	@for f in data/twitter.json data/canada.json data/citm_catalog.json; do \
	  b=$$(./bench_mem base $$f | cut -d' ' -f1); echo "$$f ($$(wc -c < $$f) bytes)"; \
	  for l in hj-sax hj-dom yyjson simdjson-dom simdjson-od; do m=$$(./bench_mem $$l $$f | cut -d' ' -f1); echo "  $$l: $$(echo "$$m - $$b" | bc) MB"; done; done

real-bench: bench_real
	./bench_real data

# sonic-rs (Rust) on the same corpora and tasks; needs cargo.
rs-bench:
	cd bench_rs && RUSTFLAGS="-C target-cpu=native" cargo run --release -q -- ../data

# ---------------------------------------------------------------- coverage (needs LLVM's llvm-cov)
LLVM_BIN ?= /opt/homebrew/opt/llvm/bin
coverage: yyjson.o
	mkdir -p cov
	@for t in $(SUITES); do \
	  case $$t in tests_dom) a="data";; tests_mut) a="data third_party/jsonpatch";; tests_stream) a="data third_party/jsontestsuite";; *) a="";; esac; \
	  $(CXX) -O0 -g -fprofile-instr-generate -fcoverage-mapping $(CXXSTD) $(TP) $$t.cpp yyjson.o -o cov/$$t && \
	  LLVM_PROFILE_FILE=cov/$$t.profraw ./cov/$$t $$a >/dev/null || exit 1; done
	$(LLVM_BIN)/llvm-profdata merge -o cov/all.profdata cov/*.profraw
	$(LLVM_BIN)/llvm-cov report cov/tests_hyperjson -instr-profile=cov/all.profdata $(foreach t,$(filter-out tests_hyperjson,$(SUITES)),-object cov/$(t)) -sources hyperjson.hpp hyperjson_write.hpp hyperjson_dom.hpp hyperjson_mut.hpp hyperjson_edit.hpp hyperjson_stream.hpp hyperjson_serde.hpp

# ---------------------------------------------------------------- data
fetch-real:
	mkdir -p third_party data
	curl -fsSL -o third_party/simdjson.h   $(GH)/simdjson/simdjson/$(SIMDJSON_TAG)/singleheader/simdjson.h
	curl -fsSL -o third_party/simdjson.cpp $(GH)/simdjson/simdjson/$(SIMDJSON_TAG)/singleheader/simdjson.cpp
	curl -fsSL -o third_party/yyjson.h     $(GH)/ibireme/yyjson/$(YYJSON_TAG)/src/yyjson.h
	curl -fsSL -o third_party/yyjson.c     $(GH)/ibireme/yyjson/$(YYJSON_TAG)/src/yyjson.c
	mkdir -p third_party/jsontestsuite
	curl -fsSL https://codeload.github.com/nst/JSONTestSuite/tar.gz/refs/heads/master | \
	  tar -xz -C third_party/jsontestsuite --strip-components=2 'JSONTestSuite-master/test_parsing'
	for f in twitter canada citm_catalog; do \
	  curl -fsSL -o data/$$f.json $(GH)/miloyip/nativejson-benchmark/master/data/$$f.json; done
	$(MAKE) fetch-extra

# More corpora, the SIMDe headers for the emulated AVX2 / AVX-512 tiers, and the JSON Patch suites.
fetch-extra:
	mkdir -p data third_party/jsonpatch
	for f in apache_builds gsoc-2018 github_events instruments marine_ik mesh mesh.pretty numbers random update-center \
	         twitterescaped twitter_timeline semanticscholar-corpus google_maps_api_response tree-pretty; do \
	  curl -fsSL -o data/$$f.json $(DATA)/$$f.json; done
	curl -fsSL -o data/amazon_cellphones.ndjson $(DATA)/amazon_cellphones.ndjson
	curl -fsSL -o third_party/jsonpatch/tests.json      $(GH)/json-patch/json-patch-tests/master/tests.json
	curl -fsSL -o third_party/jsonpatch/spec_tests.json $(GH)/json-patch/json-patch-tests/master/spec_tests.json
	mkdir -p third_party/simde
	curl -fsSL https://codeload.github.com/simd-everywhere/simde/tar.gz/refs/tags/$(SIMDE_TAG) | \
	  tar -xz -C third_party/simde --strip-components=2 'simde-$(SIMDE_TAG:v%=%)/simde'
	python3 -I bench/gen_corpora.py data/gen

gen-corpora:
	python3 -I bench/gen_corpora.py data/gen

clean:
	rm -f $(SUITES) tests_c tests_big tests_hyperjson_portable bench_hyperjson bench_real bench_small bench_dom bench_edit bench_stream bench_mem \
	      conformance_hyperjson fuzz_differential fuzz_*_standalone *.o proofs/exhaustive $(LIBFILE) t_*_tests_*
	rm -rf cov bench_rs/target fuzz/serde_oracle/target *.dSYM
