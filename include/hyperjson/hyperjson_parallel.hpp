#pragma once
/**
 * hyperjson_parallel.hpp — multi-core key extraction (fused_for_each_field across cores).
 *
 * Every mainstream parser runs one document on one core: building a tape or DOM is a
 * sequential chain. The fused extraction writes nothing, so the only state that crosses a
 * chunk boundary is one bit: "is this byte inside a string?". Each chunk is scanned under
 * both hypotheses at once (the second hypothesis's string mask is the bitwise NOT of the
 * first), hits are recorded for both, and the true starting state of every chunk is then
 * resolved by a prefix XOR of the chunks' quote parities. Escapes crossing a boundary are
 * resolved exactly by counting the backslash run before the chunk.
 */
#include "hyperjson.hpp"

#include <atomic>
#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>
#include <vector>

namespace hyperjson {

// Minimal persistent pool: run(n, fn) calls fn(0..n-1) across the workers and the caller.
class ThreadPool {
public:
    explicit ThreadPool(unsigned threads = std::thread::hardware_concurrency()) {
        if (threads == 0) threads = 1;
        for (unsigned i = 1; i < threads; ++i) workers_.emplace_back([this] { loop(); });
    }
    ~ThreadPool() {
        { std::lock_guard<std::mutex> g(m_); stop_ = true; ++gen_; }
        cv_.notify_all();
        for (auto& t : workers_) t.join();
    }
    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

    unsigned size() const noexcept { return static_cast<unsigned>(workers_.size()) + 1; }

    void run(size_t n, const std::function<void(size_t)>& fn) {
        if (n == 0) return;
        {
            // Workers join a job only under this lock, so once active_ is 0 here no worker
            // can still be inside a previous job while the new one is published.
            std::unique_lock<std::mutex> lk(m_);
            while (active_.load(std::memory_order_acquire) != 0) {
                lk.unlock();
                std::this_thread::yield();
                lk.lock();
            }
            job_ = &fn; n_ = n; next_.store(0); done_.store(0);
            ++gen_;
        }
        cv_.notify_all();
        work();
        // ponytail: the caller spins for the stragglers; jobs here last microseconds.
        while (done_.load(std::memory_order_acquire) < n) std::this_thread::yield();
    }

private:
    void work() {
        for (size_t i; (i = next_.fetch_add(1)) < n_;) {
            (*job_)(i);
            done_.fetch_add(1, std::memory_order_release);
        }
    }
    void loop() {
        uint64_t seen = 0;
        while (true) {
            {
                std::unique_lock<std::mutex> lk(m_);
                cv_.wait(lk, [&] { return gen_ != seen; });
                seen = gen_;
                if (stop_) return;
                active_.fetch_add(1, std::memory_order_relaxed);
            }
            work();
            active_.fetch_sub(1, std::memory_order_release);
        }
    }

    std::vector<std::thread> workers_;
    std::mutex m_;
    std::condition_variable cv_;
    const std::function<void(size_t)>* job_ = nullptr;
    size_t n_ = 0;
    std::atomic<size_t> next_{0}, done_{0}, active_{0};
    uint64_t gen_ = 0;
    bool stop_ = false;
};

namespace detail {

struct ChunkScan {
    std::vector<size_t> hits[2];  // value offsets if the chunk starts outside [0] / inside [1] a string
    uint64_t parity = 0;          // 1 if the chunk holds an odd number of unescaped quotes
    bool utf8_ok = true;
};

// Scans bytes [begin, end) of data (begin a multiple of 64; end == len or a multiple of 64).
inline void scan_chunk(const uint8_t* data, size_t len, size_t begin, size_t end, std::string_view key,
                       bool validate_utf8, ChunkScan& out) noexcept {
    const size_t klen = key.size();
    const char* const kdata = key.data();
    const char* const d = reinterpret_cast<const char*>(data);

    // Exact escape state at `begin`: parity of the backslash run just before it.
    size_t run = 0;
    while (run < begin && data[begin - 1 - run] == '\\') ++run;
    uint64_t prev_escaped = run & 1;
    uint64_t prev_s = 0;  // hypothesis 0: the chunk starts outside a string

    Isa::Utf8 utf8;
    if (begin >= Isa::Utf8::kSeed) utf8.seed(data + begin - Isa::Utf8::kSeed);
    alignas(64) uint8_t tail[64];

    for (size_t idx = begin; idx < end; idx += 64) {
        const uint8_t* p = data + idx;
        if (end - idx < 64) {
            std::memset(tail, ' ', 64);
            std::memcpy(tail, p, end - idx);
            p = tail;
        }
        const auto blk = Isa::load(p);
        if (validate_utf8) utf8.block(p, Isa::is_ascii(blk));
        uint64_t q = Isa::eq(blk, '"');
        const uint64_t bs = Isa::eq(blk, '\\');
        const uint64_t k0m = Isa::eq(blk, static_cast<uint8_t>(kdata[0]));
        if (HYPERJSON_UNLIKELY((bs | prev_escaped) != 0)) q &= ~compute_escaped_mask_branchless(bs, prev_escaped);
        const uint64_t s = prefix_xor(q) ^ prev_s;  // in-string mask under hypothesis 0
        prev_s = static_cast<uint64_t>(static_cast<int64_t>(s) >> 63);
        out.parity ^= popcnt64(q) & 1;

        // A quote is an opening quote under hypothesis 0 iff its s bit is set, else under 1.
        // Quotes followed by the key's first byte (bit 63's next byte is in the next block).
        for (uint64_t cand = q & ((k0m >> 1) | (1ULL << 63)); cand; cand &= cand - 1) {
            const unsigned bit = ctz64(cand);
            const size_t pos = idx + bit;
            if (d[pos + 1] != kdata[0] || pos + klen + 2 >= len || d[pos + 1 + klen] != '"' ||
                std::memcmp(d + pos + 1, kdata, klen) != 0) {
                continue;
            }
            const char* after = skip_ws(d + pos + klen + 2);
            if (*after != ':') continue;
            out.hits[((s >> bit) & 1) ? 0 : 1].push_back(static_cast<size_t>(skip_ws(after + 1) - d));
        }
    }
    if (validate_utf8) {
        if constexpr (Isa::kIncrementalUtf8) {
            out.utf8_ok = (end == len) ? utf8.is_ok() : utf8.body_ok();
        } else {
            size_t start = begin;  // back up to a character boundary
            while (start > 0 && begin - start < 3 && (data[start] & 0xC0) == 0x80) --start;
            out.utf8_ok = validate_utf8_until(data, start, end, len) != SIZE_MAX;
        }
    }
}

}  // namespace detail

// Same results, in the same order, as Parser::fused_for_each_field; work is split across
// the pool once the input is large enough (min_chunk bytes per chunk, rounded to 64).
template <typename Fn>
Error fused_for_each_field_parallel(ThreadPool& pool, const char* in, size_t len, std::string_view key, Fn&& fn,
                                    bool validate_utf8 = true, size_t min_chunk = 256 * 1024) {
    if (len == 0 || key.empty()) return Error::UnexpectedEnd;
    const uint8_t* data = reinterpret_cast<const uint8_t*>(in);
    min_chunk = std::max<size_t>(64, (min_chunk + 63) & ~size_t(63));
    size_t chunks = std::min<size_t>(len / min_chunk, size_t(pool.size()) * 4);
    if (chunks < 2) {
        Parser p;
        return p.fused_for_each_field(in, len, key, std::forward<Fn>(fn), validate_utf8);
    }
    const size_t step = ((len / chunks) + 63) & ~size_t(63);
    chunks = (len + step - 1) / step;
    std::vector<detail::ChunkScan> res(chunks);
    pool.run(chunks, [&](size_t i) {
        const size_t b = i * step, e = std::min(len, b + step);
        detail::scan_chunk(data, len, b, e, key, validate_utf8, res[i]);
    });
    uint64_t in_string = 0;
    bool utf8_ok = true;
    for (const auto& r : res) {
        for (size_t off : r.hits[in_string]) fn(in + off);
        in_string ^= r.parity;
        utf8_ok = utf8_ok && r.utf8_ok;
    }
    if (in_string) return Error::UnclosedString;
    if (validate_utf8 && !utf8_ok) return Error::InvalidUtf8;
    return Error::Ok;
}

template <typename Fn>
Error fused_for_each_field_parallel(ThreadPool& pool, const PaddedBuffer& buf, std::string_view key, Fn&& fn,
                                    bool validate_utf8 = true, size_t min_chunk = 256 * 1024) {
    return fused_for_each_field_parallel(pool, buf.data(), buf.size(), key, std::forward<Fn>(fn), validate_utf8, min_chunk);
}

// Any memory: in place when the bytes after the document are readable, else on a copy
// (values passed to fn point into whichever buffer was scanned: use them inside fn).
template <typename Fn>
Error fused_for_each_field_parallel(ThreadPool& pool, std::string_view json, std::string_view key, Fn&& fn,
                                    bool validate_utf8 = true, size_t min_chunk = 256 * 1024) {
    detail::InputGuard in(json.data(), json.size());
    return fused_for_each_field_parallel(pool, in.data(), json.size(), key, std::forward<Fn>(fn), validate_utf8, min_chunk);
}

}  // namespace hyperjson
