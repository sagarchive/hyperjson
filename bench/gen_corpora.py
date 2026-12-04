"""Deterministic synthetic and adversarial JSON corpora for the benchmarks.

    python3 -I bench/gen_corpora.py [outdir]     (default: data/gen)

Every file is valid JSON (checked with the json module before it is written).
"""
import json
import os
import random
import sys

out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "data", "gen")
os.makedirs(out, exist_ok=True)
rng = random.Random(20240601)


def write(name, text):
    json.loads(text)  # must be valid
    with open(os.path.join(out, name), "w", encoding="utf-8", newline="") as f:
        f.write(text)
    print(f"{name:28s} {len(text.encode('utf-8')):>10,d} bytes")


def dumps(v, **kw):
    return json.dumps(v, ensure_ascii=kw.pop("ensure_ascii", False), separators=kw.pop("separators", (",", ":")), **kw)


# numbers
write("doubles_fraction.json", dumps([round(rng.uniform(-1000, 1000), rng.randint(1, 15)) for _ in range(60000)]))
write("doubles_shortest.json", dumps([rng.uniform(-1e3, 1e3) for _ in range(60000)]))  # repr(): up to 17 digits
write("doubles_exponent.json", dumps([rng.choice([-1, 1]) * rng.random() * 10 ** rng.randint(-30, 30) for _ in range(60000)]))
write("doubles_all_ranges.json", dumps([rng.choice([-1, 1]) * rng.random() * 10.0 ** rng.randint(-300, 300) for _ in range(40000)]))
write("ints_small.json", dumps([rng.randint(-1000, 100000) for _ in range(150000)]))
write("ints_large.json", dumps([rng.randint(-(2**63), 2**64 - 1) for _ in range(50000)]))
write("bools_nulls.json", dumps([rng.choice([True, False, None]) for _ in range(200000)]))

# strings
words = ["alpha", "beta", "gamma", "delta", "lorem", "ipsum", "dolor", "sit", "amet", "consectetur", "adipiscing", "elit"]
write("strings_ascii.json", dumps([" ".join(rng.choice(words) for _ in range(rng.randint(1, 8))) for _ in range(30000)]))
cjk = "日本語の文章中文字符한국어текстעבריתالعربية😀🎉🚀é ñ ü ß"
write("strings_unicode.json", dumps([("".join(rng.choice(cjk) for _ in range(rng.randint(2, 40)))) for _ in range(30000)]))
write("strings_unicode_escaped.json", dumps([("".join(rng.choice(cjk) for _ in range(rng.randint(2, 40)))) for _ in range(30000)], ensure_ascii=True))
write("strings_escape_heavy.json", dumps(["".join(rng.choice(['a', 'b', '\n', '"', '\\', '\t', '/', 'é', 'xyz']) for _ in range(rng.randint(5, 60))) for _ in range(30000)]))
write("long_string.json", dumps({"s": "".join(rng.choice("abcdefghij klmnop") for _ in range(2_000_000))}))
write("long_string_escapes.json", dumps({"s": "".join(rng.choice(['a', 'b', '\n', '"', '\\']) for _ in range(1_000_000))}))

# structure
write("deep_arrays.json", "[" * 1000 + "]" * 1000)
write("deep_objects.json", '{"a":' * 1000 + "1" + "}" * 1000)
write("tiny_objects.json", dumps([{"a": i} for i in range(150000)]))
write("objects_many_keys.json", dumps({f"key_{i}": i for i in range(100000)}))
write("array_of_arrays.json", dumps([[i, i + 1, i + 2] for i in range(100000)]))
write("records.json", dumps([{"id": i, "name": f"user{i}", "email": f"user{i}@example.com", "active": i % 3 == 0, "score": i * 0.37, "tags": ["a", "b", "c"][: i % 4]} for i in range(30000)]))
with open(os.path.join(out, "..", "twitter.json"), encoding="utf-8") as f:
    tw = json.load(f)
write("twitter_compact.json", dumps(tw))
write("twitter_pretty4.json", json.dumps(tw, indent=4, ensure_ascii=False))
write("whitespace_heavy.json", " " * 1_000_000 + dumps({"a": [1, 2, 3]}) + "\n" * 1000)

# small messages: one document per line, for the per-message benchmarks
def small(size):
    docs = []
    for i in range(2000):
        rec = {"id": i, "user": f"u{i}", "ok": i % 2 == 0, "v": rng.random()}
        while len(dumps(rec)) < size:
            rec[f"k{len(rec)}"] = rng.choice([i, f"s{i}", rng.random(), [1, 2, 3], {"x": i}])
        docs.append(dumps(rec))
    return "\n".join(docs) + "\n"


for sz in (100, 1000, 4000):
    text = small(sz)
    for line in text.splitlines():
        json.loads(line)
    with open(os.path.join(out, f"small_{sz}.ndjson"), "w", encoding="utf-8", newline="") as f:
        f.write(text)
    print(f"small_{sz}.ndjson".ljust(28), f"{len(text):>10,d} bytes")
