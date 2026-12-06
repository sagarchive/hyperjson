CXX ?= g++
CC ?= cc
CXXSTD := -std=c++20 -Wall -Wextra
CXXFLAGS_NATIVE := -O3 -march=native $(CXXSTD)
CXXFLAGS_PORTABLE := -O3 -DHYPERJSON_FORCE_SCALAR $(CXXSTD)
INC := -Iinclude
TP := -Ithird_party
B := build
HEADERS := $(wildcard include/hyperjson/*.hpp include/hyperjson/*.h)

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

# One binary per test suite (tests/<suite>.cpp -> build/test_<suite>); each takes the data
# directories it needs as arguments.
SUITES := core write dom mut edit stream serde
SUITE_ARGS = case $$t in dom) a="data";; mut) a="data third_party/jsonpatch";; stream) a="data third_party/jsontestsuite";; *) a="";; esac

.PHONY: all test test-tier test-c test-python test-portable test-sse test-simde-avx2 test-simde-avx512 test-asan test-big \
        prove exhaustive conformance fuzz fuzz-standalone fuzz-oracle bench bench-all bench-mem bench-paired bench-layout \
        bench-counters rs-bench coverage lib fetch-real fetch-extra gen-corpora clean

all: test bench

$(B):
	mkdir -p $@

$(B)/yyjson.o: third_party/yyjson.c | $(B)
	$(CC) -O3 -march=native -c $< -o $@

# ---------------------------------------------------------------- tests
$(B)/test_%: tests/%.cpp $(HEADERS) $(B)/yyjson.o
	$(CXX) $(CXXFLAGS_NATIVE) $(INC) $(TP) $< $(B)/yyjson.o -o $@

test: $(addprefix $(B)/test_,$(SUITES)) test-c
	@for t in $(SUITES); do echo "== $$t"; $(SUITE_ARGS); ./$(B)/test_$$t $$a || exit 1; done

# each suite again with a different instruction-set tier or a checker
define RUN_SUITES
	@mkdir -p $(B)
	$(CC) $(2) -c third_party/yyjson.c -o $(B)/$(3)_yyjson.o
	@for t in $(SUITES); do $(SUITE_ARGS); \
	  echo "== $$t ($(1))"; $(CXX) $(2) $(CXXSTD) $(INC) $(TP) tests/$$t.cpp $(B)/$(3)_yyjson.o -o $(B)/$(3)_$$t && $(4) ./$(B)/$(3)_$$t $$a || exit 1; done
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
lib: $(B)/$(LIBFILE)
$(B)/$(LIBFILE): src/hyperjson_c.cpp $(HEADERS) | $(B)
	$(CXX) $(CXXFLAGS_NATIVE) $(INC) $(SHARED) -fvisibility=hidden -DHJ_BUILDING src/hyperjson_c.cpp -o $@

test-c: tests/c_api.c src/hyperjson_c.cpp $(HEADERS) | $(B)
	$(CXX) $(CXXFLAGS_NATIVE) $(INC) -c src/hyperjson_c.cpp -o $(B)/hyperjson_c.o
	$(CC) -O2 -Wall -Wextra $(INC) -c tests/c_api.c -o $(B)/c_api.o
	$(CXX) $(B)/c_api.o $(B)/hyperjson_c.o -o $(B)/test_c_api
	./$(B)/test_c_api

test-python: lib
	python3 -I bindings/python/test_hyperjson.py

# > 4 GiB documents; needs about 5 GB of free RAM.
test-big: tests/big.cpp $(HEADERS) | $(B)
	$(CXX) $(CXXFLAGS_NATIVE) $(INC) $< -o $(B)/test_big
	./$(B)/test_big

# JSONTestSuite (nst/JSONTestSuite): y_ must pass validate(), n_ must fail.
conformance: tests/conformance.cpp $(HEADERS) | $(B)
	$(CXX) $(CXXFLAGS_NATIVE) $(INC) $< -o $(B)/conformance
	./$(B)/conformance third_party/jsontestsuite

# ---------------------------------------------------------------- proofs
prove:
	python3 -I proofs/prove.py

exhaustive: proofs/exhaustive.cpp $(HEADERS) | $(B)
	$(CXX) $(CXXFLAGS_NATIVE) $(INC) $< -o $(B)/exhaustive
	./$(B)/exhaustive

# ---------------------------------------------------------------- fuzzing
# Apple clang has no libFuzzer runtime: `fuzz` needs a full LLVM (FUZZ_CXX); the standalone driver
# (mutation fuzzing, no coverage feedback) works with any compiler.
FUZZ_CXX ?= /opt/homebrew/opt/llvm/bin/clang++
FUZZ_CC ?= /opt/homebrew/opt/llvm/bin/clang
FUZZ_FLAGS := -O1 -g -fsanitize=fuzzer,address,undefined -fno-sanitize-recover=undefined
FUZZ_SECONDS ?= 300
FUZZ_ITER ?= 300000
SAN := -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=undefined

$(B)/yyjson_san.o: third_party/yyjson.c | $(B)
	$(CC) $(SAN) -c $< -o $@
# simdjson is built uninstrumented (it trips UBSan on its own code and is the oracle, not the subject)
$(B)/simdjson.o: third_party/simdjson.cpp | $(B)
	$(CXX) -O2 -std=c++20 -c $< -o $@

$(B)/fuzz_differential: fuzz/fuzz_differential.cpp $(HEADERS) | $(B)
	$(FUZZ_CC) -O1 -g -fsanitize=address,undefined -c third_party/yyjson.c -o $(B)/yyjson_fuzz.o
	$(FUZZ_CXX) $(FUZZ_FLAGS) -std=c++20 $(INC) $(TP) fuzz/fuzz_differential.cpp $(B)/yyjson_fuzz.o -o $@

fuzz: $(B)/fuzz_differential
	mkdir -p fuzz/corpus
	cp third_party/jsontestsuite/y_*.json fuzz/corpus/ 2>/dev/null || true
	./$(B)/fuzz_differential fuzz/corpus -max_total_time=$(FUZZ_SECONDS) -max_len=4096 -print_final_stats=1

# fuzz-standalone: the differential, lenient and API harnesses, each driven by fuzz/standalone_fuzz.cpp.
fuzz-standalone: $(B)/yyjson_san.o
	$(CXX) $(SAN) $(CXXSTD) $(INC) $(TP) fuzz/fuzz_differential.cpp fuzz/standalone_fuzz.cpp $(B)/yyjson_san.o -o $(B)/fuzz_diff_standalone
	$(CXX) $(SAN) $(CXXSTD) $(INC) $(TP) fuzz/lenient_fuzz.cpp fuzz/standalone_fuzz.cpp $(B)/yyjson_san.o -o $(B)/fuzz_lenient_standalone
	$(CXX) $(SAN) $(CXXSTD) $(INC) $(TP) -Ifuzz fuzz/api_fuzz.cpp fuzz/standalone_fuzz.cpp $(B)/yyjson_san.o -o $(B)/fuzz_api_standalone
	./$(B)/fuzz_diff_standalone fuzz/corpus -n $(FUZZ_ITER)
	./$(B)/fuzz_lenient_standalone fuzz/corpus -n $(FUZZ_ITER)
	./$(B)/fuzz_api_standalone fuzz/corpus -n $(FUZZ_ITER)

# fuzz-oracle: hyperjson, yyjson, simdjson and serde_json (Rust) must agree on what is valid. Needs cargo.
fuzz-oracle: $(B)/yyjson_san.o $(B)/simdjson.o
	cd fuzz/serde_oracle && cargo build --release -q
	$(CXX) $(SAN) $(CXXSTD) $(INC) $(TP) fuzz/oracle_fuzz.cpp fuzz/standalone_fuzz.cpp $(B)/simdjson.o $(B)/yyjson_san.o \
	  fuzz/serde_oracle/target/release/libserde_oracle.a -o $(B)/fuzz_oracle_standalone
	./$(B)/fuzz_oracle_standalone fuzz/corpus -n $(FUZZ_ITER)

# ---------------------------------------------------------------- benchmarks
# bench/<name>.cpp -> build/bench_<name>. They link yyjson (and some simdjson) built from
# third_party: run `make fetch-real` once.
$(B)/bench_kernels: bench/kernels.cpp $(HEADERS) | $(B)
	$(CXX) $(CXXFLAGS_NATIVE) $(INC) $< -o $@
bench: $(B)/bench_kernels
	./$(B)/bench_kernels

$(B)/bench_real $(B)/bench_small $(B)/bench_dom $(B)/bench_stream $(B)/bench_mem: $(B)/bench_%: bench/%.cpp $(HEADERS) $(B)/yyjson.o
	$(CXX) $(CXXFLAGS_NATIVE) $(INC) $(TP) $< third_party/simdjson.cpp $(B)/yyjson.o -o $@
$(B)/bench_edit: bench/edit.cpp $(HEADERS) $(B)/yyjson.o
	$(CXX) $(CXXFLAGS_NATIVE) $(INC) $(TP) $< $(B)/yyjson.o -o $@

# Paired hyperjson / yyjson samples (alternating order, raw rows in CSV) for both the SIMD and
# the scalar build, then medians, bootstrap 95% CIs and verdicts (tools/paired_stats.py).
# Method and limitations: docs/performance/BENCHMARK_METHODOLOGY.md.
$(B)/bench_paired: bench/paired.cpp $(HEADERS) $(B)/yyjson.o
	$(CXX) $(CXXFLAGS_NATIVE) $(INC) $(TP) $< $(B)/yyjson.o -o $@
$(B)/bench_paired_scalar: bench/paired.cpp $(HEADERS) $(B)/yyjson.o
	$(CXX) $(CXXFLAGS_PORTABLE) $(INC) $(TP) $< $(B)/yyjson.o -o $@
LAUNCHES ?= 20
SAMPLES ?= 31
PAIRED_OUT ?= bench/results/paired
bench-paired: $(B)/bench_paired $(B)/bench_paired_scalar
	mkdir -p bench/results
	CXX="$(CXX)" CC="$(CC)" python3 -I tools/bench_meta.py $(PAIRED_OUT).meta.json launches=$(LAUNCHES) samples=$(SAMPLES) \
	  "simd_flags=$(CXXFLAGS_NATIVE)" "scalar_flags=$(CXXFLAGS_PORTABLE)" "yyjson_flags=-O3 -march=native"
	echo "build,launch,workload,lib,sample,ns_per_op,bytes" > $(PAIRED_OUT).csv
	for l in $$(seq 1 $(LAUNCHES)); do \
	  ./$(B)/bench_paired data $(PAIRED_OUT).csv simd $$l $(SAMPLES) && ./$(B)/bench_paired_scalar data $(PAIRED_OUT).csv scalar $$l $(SAMPLES) || exit 1; done
	python3 -I tools/paired_stats.py $(PAIRED_OUT).csv $(PAIRED_OUT)

# Build-to-build (code layout) noise: the unchanged SIMD source built with its code at
# different offsets (padding ahead of it, two link orders); launches interleave the builds.
LAYOUT_PADS ?= 0 16 32 48
LAYOUT_LAUNCHES ?= 5
bench-layout: $(B)/yyjson.o
	mkdir -p $(B)/layout
	for p in $(LAYOUT_PADS); do \
	  $(CXX) $(CXXFLAGS_NATIVE) $(INC) $(TP) -DHJ_LAYOUT_PAD=$$p bench/paired.cpp $(B)/yyjson.o -o $(B)/layout/pad$$p-a || exit 1; \
	  $(CXX) $(CXXFLAGS_NATIVE) $(INC) $(TP) -DHJ_LAYOUT_PAD=$$p $(B)/yyjson.o bench/paired.cpp -o $(B)/layout/pad$$p-b || exit 1; done
	CXX="$(CXX)" CC="$(CC)" python3 -I tools/bench_meta.py $(PAIRED_OUT)-layout.meta.json launches=$(LAYOUT_LAUNCHES) samples=$(SAMPLES) \
	  "pads=$(LAYOUT_PADS)" "simd_flags=$(CXXFLAGS_NATIVE)"
	echo "build,launch,workload,lib,sample,ns_per_op,bytes" > $(PAIRED_OUT)-layout.csv
	for l in $$(seq 1 $(LAYOUT_LAUNCHES)); do for p in $(LAYOUT_PADS); do for o in a b; do \
	  ./$(B)/layout/pad$$p-$$o data $(PAIRED_OUT)-layout.csv layout-pad$$p-$$o $$l $(SAMPLES) || exit 1; done; done; done
	python3 -I tools/paired_stats.py $(PAIRED_OUT)-layout.csv $(PAIRED_OUT)-layout

# Hardware counters per stage (macOS: run the binary with sudo; Linux: perf_event_paranoid <= 2).
$(B)/bench_counters: bench/counters.cpp $(HEADERS) $(B)/yyjson.o
	$(CXX) $(CXXFLAGS_NATIVE) $(INC) $(TP) $< $(B)/yyjson.o -o $@
$(B)/bench_counters_scalar: bench/counters.cpp $(HEADERS) $(B)/yyjson.o
	$(CXX) $(CXXFLAGS_PORTABLE) $(INC) $(TP) $< $(B)/yyjson.o -o $@
bench-counters: $(B)/bench_counters $(B)/bench_counters_scalar

# usage: make bench-all   (several minutes; run on a quiet machine)
bench-all: $(B)/bench_real $(B)/bench_small $(B)/bench_dom $(B)/bench_edit $(B)/bench_stream $(B)/bench_mem
	./$(B)/bench_real data
	./$(B)/bench_small data/gen
	./$(B)/bench_dom data
	./$(B)/bench_edit data/twitter.json
	./$(B)/bench_stream data
	@$(MAKE) --no-print-directory bench-mem

# peak resident memory of one parse (MB, the input copy subtracted), one process per library
bench-mem: $(B)/bench_mem
	@for f in data/twitter.json data/canada.json data/citm_catalog.json; do \
	  b=$$(./$(B)/bench_mem base $$f | cut -d' ' -f1); echo "$$f ($$(wc -c < $$f) bytes)"; \
	  for l in hj-sax hj-dom yyjson simdjson-dom simdjson-od; do m=$$(./$(B)/bench_mem $$l $$f | cut -d' ' -f1); echo "  $$l: $$(echo "$$m - $$b" | bc) MB"; done; done

# sonic-rs (Rust) on the same corpora and tasks; needs cargo.
rs-bench:
	cd bench/rust && RUSTFLAGS="-C target-cpu=native" cargo run --release -q -- ../../data

# ---------------------------------------------------------------- coverage (needs LLVM's llvm-cov)
LLVM_BIN ?= /opt/homebrew/opt/llvm/bin
coverage: $(B)/yyjson.o
	mkdir -p $(B)/cov
	@for t in $(SUITES); do $(SUITE_ARGS); \
	  $(CXX) -O0 -g -fprofile-instr-generate -fcoverage-mapping $(CXXSTD) $(INC) $(TP) tests/$$t.cpp $(B)/yyjson.o -o $(B)/cov/$$t && \
	  LLVM_PROFILE_FILE=$(B)/cov/$$t.profraw ./$(B)/cov/$$t $$a >/dev/null || exit 1; done
	$(LLVM_BIN)/llvm-profdata merge -o $(B)/cov/all.profdata $(B)/cov/*.profraw
	$(LLVM_BIN)/llvm-cov report $(B)/cov/core -instr-profile=$(B)/cov/all.profdata $(foreach t,$(filter-out core,$(SUITES)),-object $(B)/cov/$(t)) \
	  -sources $(filter-out %hyperjson_c.h %hyperjson_parallel.hpp,$(HEADERS))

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
	rm -rf $(B) bench/rust/target fuzz/serde_oracle/target
