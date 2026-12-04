import json
import math
import os
import sys
import unittest

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import hyperjson  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "..")


class Basics(unittest.TestCase):
    def test_access(self):
        d = hyperjson.parse('{"a": [1, 2, {"b": "c\\n\\u00e9"}], "n": null, "t": true, "f": 1.5, "big": 18446744073709551615}')
        r = d.root
        self.assertEqual(len(r), 5)
        self.assertEqual(r["a"][2]["b"].to_python(), "c\né")
        self.assertEqual(r["a"][-1]["b"].to_python(), "c\né")
        self.assertEqual(r.pointer("/a/1").to_python(), 2)
        self.assertIsNone(r.pointer("/a/9"))
        self.assertEqual(r["big"].to_python(), 18446744073709551615)
        self.assertEqual(r["f"].type, "float")
        self.assertEqual(sorted(r), ["a", "big", "f", "n", "t"])
        self.assertEqual([v.to_python() for v in r["a"]][:2], [1, 2])
        self.assertIn("t", r)
        self.assertNotIn("zz", r)
        with self.assertRaises(KeyError):
            r["zz"]
        with self.assertRaises(IndexError):
            r["a"][5]

    def test_errors(self):
        with self.assertRaises(hyperjson.JSONDecodeError) as c:
            hyperjson.loads('{"a":\n  [1,]}')
        e = c.exception
        self.assertEqual((e.lineno, e.colno, e.pos), (2, 6, 11))
        with self.assertRaises(hyperjson.JSONDecodeError):
            hyperjson.validate("[1 2]")
        self.assertIsNone(hyperjson.validate("[1, 2]"))
        self.assertEqual(hyperjson.loads("[1,2,] // c", hyperjson.ALLOW_TRAILING_COMMAS | hyperjson.ALLOW_COMMENTS), [1, 2])
        self.assertTrue(math.isnan(hyperjson.loads("NaN", hyperjson.ALLOW_NAN_INF)))

    def test_dumps_and_edit(self):
        d = hyperjson.parse('{"b": [1, 2.50, "x"], "a": null}')
        self.assertEqual(d.root.dumps(), '{"b":[1,2.5,"x"],"a":null}')
        self.assertEqual(d.root.dumps(indent=2), '{\n  "b": [\n    1,\n    2.5,\n    "x"\n  ],\n  "a": null\n}')
        self.assertEqual(hyperjson.dumps({"k": [1, 2]}), '{"k":[1,2]}')
        self.assertEqual(hyperjson.edit('{"a": 1, "b": [1, 2]}', "replace", "/b/0", "9"), '{"a": 1, "b": [9, 2]}')
        self.assertEqual(hyperjson.edit('{"a":1,"b":2}', "remove", "/a"), '{"b":2}')
        self.assertEqual(hyperjson.edit('{"a":1}', "set", "/c", '"x"'), '{"a":1,"c":"x"}')
        with self.assertRaises(hyperjson.JSONDecodeError):
            hyperjson.edit('{"a":1}', "replace", "/zz", "1")


class AgainstJson(unittest.TestCase):
    def test_every_corpus_file_matches_json_loads(self):
        n = 0
        for sub in ("data", os.path.join("data", "gen")):
            folder = os.path.join(ROOT, sub)
            if not os.path.isdir(folder):
                continue
            for name in sorted(os.listdir(folder)):
                if not name.endswith(".json"):
                    continue
                path = os.path.join(folder, name)
                if os.path.getsize(path) > 1_000_000:
                    continue  # ctypes conversion is slow; the big files are covered by the C++ suites
                with open(path, "rb") as f:
                    raw = f.read()
                self.assertEqual(hyperjson.loads(raw), json.loads(raw), name)
                self.assertEqual(json.loads(hyperjson.parse(raw).root.dumps()), json.loads(raw), name)
                n += 1
        self.assertGreater(n, 10)

    def test_jsontestsuite_agrees_with_json_module_on_validity(self):
        suite = os.path.join(ROOT, "third_party", "jsontestsuite")
        if not os.path.isdir(suite):
            self.skipTest("run `make fetch-real` for the JSONTestSuite files")
        checked = 0
        for name in sorted(os.listdir(suite)):
            if not name.endswith(".json") or name[:2] not in ("y_", "n_"):
                continue
            with open(os.path.join(suite, name), "rb") as f:
                raw = f.read()
            try:
                hyperjson.validate(raw)
                ok = True
            except hyperjson.JSONDecodeError:
                ok = False
            self.assertEqual(ok, name.startswith("y_"), name)
            checked += 1
        self.assertGreater(checked, 250)


if __name__ == "__main__":
    unittest.main(verbosity=2)
