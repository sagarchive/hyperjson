"""Python bindings for hyperjson (ctypes over libhyperjson; nothing to install).

    import hyperjson
    doc = hyperjson.parse('{"a": [1, 2, {"b": "c"}]}')      # a Document: a parsed tree, read lazily
    doc.root["a"][2]["b"]                                    # -> 'c'
    doc.pointer("/a/1")                                      # RFC 6901  -> 2
    hyperjson.loads('{"a": 1}')                              # plain Python objects, like json.loads
    hyperjson.edit(text, "replace", "/a/0", "99")            # change a value in the text, without a tree
    hyperjson.validate(text)                                 # raises JSONDecodeError with offset, line, column

Build the library first:  make lib   (it finds libhyperjson next to this file, in the repository's
build/ directory, or at $HYPERJSON_LIB).
"""
import ctypes
import json as _json
import os
import sys

__all__ = ["parse", "loads", "dumps", "validate", "edit", "Document", "Value", "JSONDecodeError", "isa", "version",
           "ALLOW_COMMENTS", "ALLOW_TRAILING_COMMAS", "ALLOW_NAN_INF", "ALLOW_INVALID_UNICODE"]

ALLOW_COMMENTS, ALLOW_TRAILING_COMMAS, ALLOW_NAN_INF, ALLOW_INVALID_UNICODE, NO_UTF8_CHECK = 1, 2, 4, 8, 16
_T_NULL, _T_BOOL, _T_INT64, _T_UINT64, _T_DOUBLE, _T_STRING, _T_ARRAY, _T_OBJECT, _T_INVALID = range(9)


def _find_lib():
    here = os.path.dirname(os.path.abspath(__file__))
    name = "libhyperjson.dylib" if sys.platform == "darwin" else "hyperjson.dll" if sys.platform == "win32" else "libhyperjson.so"
    for p in (os.environ.get("HYPERJSON_LIB"), os.path.join(here, name), os.path.join(here, "..", "..", "build", name)):
        if p and os.path.exists(p):
            return p
    raise ImportError("libhyperjson not found: run `make lib` or set HYPERJSON_LIB")


_lib = ctypes.CDLL(_find_lib())


class _Err(ctypes.Structure):
    _fields_ = [("code", ctypes.c_int), ("offset", ctypes.c_size_t), ("line", ctypes.c_size_t), ("column", ctypes.c_size_t), ("message", ctypes.c_char_p)]


class _Val(ctypes.Structure):
    _fields_ = [("doc", ctypes.c_void_p), ("index", ctypes.c_size_t)]


class _Iter(ctypes.Structure):
    _fields_ = [("doc", ctypes.c_void_p), ("next", ctypes.c_size_t), ("end", ctypes.c_size_t), ("is_object", ctypes.c_int)]


def _sig(fn, restype, *argtypes):
    f = getattr(_lib, fn)
    f.restype, f.argtypes = restype, list(argtypes)
    return f


_c = ctypes
_version = _sig("hj_version", _c.c_char_p)
_isa = _sig("hj_isa", _c.c_char_p)
_parse = _sig("hj_parse", _c.c_void_p, _c.c_char_p, _c.c_size_t, _c.c_uint, _c.POINTER(_Err))
_free = _sig("hj_free", None, _c.c_void_p)
_validate = _sig("hj_validate", _c.c_int, _c.c_char_p, _c.c_size_t, _c.c_uint, _c.POINTER(_Err))
_root = _sig("hj_root", _Val, _c.c_void_p)
_type = _sig("hj_get_type", _c.c_int, _Val)
_get_bool = _sig("hj_get_bool", _c.c_int, _Val, _c.POINTER(_c.c_int))
_get_i64 = _sig("hj_get_int64", _c.c_int, _Val, _c.POINTER(_c.c_int64))
_get_u64 = _sig("hj_get_uint64", _c.c_int, _Val, _c.POINTER(_c.c_uint64))
_get_f64 = _sig("hj_get_double", _c.c_int, _Val, _c.POINTER(_c.c_double))
_get_str = _sig("hj_get_string", _c.c_int, _Val, _c.POINTER(_c.c_void_p), _c.POINTER(_c.c_size_t))
_size = _sig("hj_size", _c.c_size_t, _Val)
_arr_get = _sig("hj_array_get", _Val, _Val, _c.c_size_t)
_obj_get = _sig("hj_object_get", _Val, _Val, _c.c_char_p, _c.c_size_t)
_pointer = _sig("hj_pointer", _Val, _Val, _c.c_char_p, _c.c_size_t)
_iter_begin = _sig("hj_iter_begin", _Iter, _Val)
_iter_next = _sig("hj_iter_next", _c.c_int, _c.POINTER(_Iter), _c.POINTER(_c.c_void_p), _c.POINTER(_c.c_size_t), _c.POINTER(_Val))
_write = _sig("hj_write", _c.c_void_p, _Val, _c.c_uint, _c.c_uint, _c.POINTER(_c.c_size_t))
_free_string = _sig("hj_free_string", None, _c.c_void_p)
_edit = _sig("hj_edit", _c.c_void_p, _c.c_char_p, _c.c_size_t, _c.c_int, _c.c_char_p, _c.c_char_p, _c.c_size_t, _c.POINTER(_c.c_size_t), _c.POINTER(_Err))

version = _version().decode()
isa = _isa().decode()


class JSONDecodeError(ValueError):
    """Like json.JSONDecodeError: msg, pos (byte offset), lineno, colno (1-based)."""

    def __init__(self, msg, pos, lineno, colno, code=0):
        super().__init__(f"{msg}: line {lineno} column {colno} (byte {pos})")
        self.msg, self.pos, self.lineno, self.colno, self.code = msg, pos, lineno, colno, code


def _raise(err):
    raise JSONDecodeError((err.message or b"invalid JSON").decode(), err.offset, err.line, err.column, err.code)


def _bytes(text):
    return text if isinstance(text, (bytes, bytearray)) else text.encode("utf-8")


def _put(target, key, value):
    if isinstance(target, dict):
        target[key] = value
    else:
        target.append(value)


class Value:
    """A value of a Document. Containers are read lazily; use to_python() to materialize one."""

    __slots__ = ("_doc", "_v")

    def __init__(self, doc, v):
        self._doc, self._v = doc, v

    def __bool__(self):
        return _type(self._v) != _T_INVALID

    @property
    def type(self):
        return ("null", "bool", "int", "int", "float", "str", "array", "object", "invalid")[_type(self._v)]

    def __len__(self):
        return _size(self._v)

    def __getitem__(self, key):
        if isinstance(key, str):
            r = _obj_get(self._v, key.encode(), len(key.encode()))
        elif isinstance(key, int):
            if key < 0:
                key += len(self)
            r = _arr_get(self._v, key) if key >= 0 else _Val(None, 0)
        else:
            raise TypeError("index with an int or a str")
        out = Value(self._doc, r)
        if not out:
            raise KeyError(key) if isinstance(key, str) else IndexError(key)
        return out

    def get(self, key, default=None):
        try:
            return self[key]
        except (KeyError, IndexError):
            return default

    def __contains__(self, key):
        return bool(self.get(key))

    def pointer(self, ptr):
        """The value at an RFC 6901 pointer, or None."""
        b = ptr.encode()
        out = Value(self._doc, _pointer(self._v, b, len(b)))
        return out if out else None

    def __iter__(self):
        """Elements of an array, keys of an object."""
        for k, v in self._items():
            yield v if k is None else k

    def items(self):
        return ((k, v) for k, v in self._items())

    def _items(self):
        it = _iter_begin(self._v)
        key, klen, val = _c.c_void_p(), _c.c_size_t(), _Val()
        while _iter_next(_c.byref(it), _c.byref(key), _c.byref(klen), _c.byref(val)):
            yield (None if key.value is None else _c.string_at(key.value, klen.value).decode("utf-8", "surrogateescape")), Value(self._doc, _Val(val.doc, val.index))

    def to_python(self):
        """Plain Python objects (dict, list, str, int, float, bool, None). Not recursive: any depth works."""
        result = []          # a one-element holder for the top value
        # each frame: the Python container being filled, an iterator over (key, Value) children
        stack = [(result, None, iter([(None, self)]))]
        while stack:
            target, key_of, it = stack[-1]
            nxt = next(it, None)
            if nxt is None:
                stack.pop()
                continue
            key, v = nxt
            t = _type(v._v)
            if t == _T_ARRAY or t == _T_OBJECT:
                child = [] if t == _T_ARRAY else {}
                _put(target, key, child)
                stack.append((child, None, v._items()))
            else:
                _put(target, key, v._scalar(t))
        return result[0]

    def _scalar(self, t):
        if t == _T_NULL:
            return None
        if t == _T_BOOL:
            b = _c.c_int()
            _get_bool(self._v, _c.byref(b))
            return bool(b.value)
        if t == _T_INT64:
            i = _c.c_int64()
            _get_i64(self._v, _c.byref(i))
            return i.value
        if t == _T_UINT64:
            u = _c.c_uint64()
            _get_u64(self._v, _c.byref(u))
            return u.value
        if t == _T_DOUBLE:
            f = _c.c_double()
            _get_f64(self._v, _c.byref(f))
            return f.value
        if t == _T_STRING:
            p, n = _c.c_void_p(), _c.c_size_t()
            _get_str(self._v, _c.byref(p), _c.byref(n))
            return _c.string_at(p.value, n.value).decode("utf-8", "surrogatepass") if n.value else ""
        raise ValueError("invalid value")

    def dumps(self, indent=0, ensure_ascii=False):
        """JSON text of this value (compact, or indented by `indent` spaces)."""
        n = _c.c_size_t()
        p = _write(self._v, 1 if ensure_ascii else 0, indent, _c.byref(n))
        if not p:
            raise ValueError("cannot write this value (NaN or Infinity?)")
        try:
            return _c.string_at(p, n.value).decode("utf-8")
        finally:
            _free_string(p)

    def __repr__(self):
        return f"<hyperjson.Value {self.type}>"


class Document:
    """A parsed document; owns its text and tree."""

    def __init__(self, text, flags=0):
        data = _bytes(text)
        err = _Err()
        self._h = _parse(data, len(data), flags, _c.byref(err))
        if not self._h:
            _raise(err)

    @property
    def root(self):
        return Value(self, _root(self._h))

    def pointer(self, ptr):
        return self.root.pointer(ptr)

    def __del__(self):
        h, self._h = getattr(self, "_h", None), None
        if h:
            _free(h)


def parse(text, flags=0):
    return Document(text, flags)


def loads(text, flags=0):
    """Like json.loads (parsed by hyperjson, then converted)."""
    return Document(text, flags).root.to_python()


def dumps(obj, indent=None, ensure_ascii=False):
    """JSON text of a hyperjson Value / Document, or of plain Python objects (via json)."""
    if isinstance(obj, Document):
        obj = obj.root
    if isinstance(obj, Value):
        return obj.dumps(indent or 0, ensure_ascii)
    return _json.dumps(obj, indent=indent, ensure_ascii=ensure_ascii, separators=(",", ":") if indent is None else None)


def validate(text, flags=0):
    """Returns None for valid JSON; raises JSONDecodeError (with position) otherwise."""
    data = _bytes(text)
    err = _Err()
    if _validate(data, len(data), flags, _c.byref(err)):
        _raise(err)


def edit(text, op, pointer, value_json=None):
    """Replace / remove / set the value at an RFC 6901 pointer inside a JSON text (no tree is built)."""
    data = _bytes(text)
    val = None if value_json is None else _bytes(value_json)
    err, n = _Err(), _c.c_size_t()
    code = {"replace": 0, "remove": 1, "set": 2}[op]
    p = _edit(data, len(data), code, pointer.encode(), val, 0 if val is None else len(val), _c.byref(n), _c.byref(err))
    if not p:
        raise JSONDecodeError(f"edit failed ({(err.message or b'').decode()})", err.offset, err.line, err.column, err.code)
    try:
        return _c.string_at(p, n.value).decode("utf-8")
    finally:
        _free_string(p)
