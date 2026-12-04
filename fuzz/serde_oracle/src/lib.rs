//! A validity oracle for the differential fuzzer: does serde_json accept these bytes as exactly one JSON value?
//! (Deserializing into a Value, not IgnoredAny: ignoring a string skips its UTF-8 check.)
use serde::de::Deserialize;

/// 1 if `ptr[..len]` is a single valid JSON document according to serde_json (recursion limit off), else 0.
#[no_mangle]
pub extern "C" fn serde_json_valid(ptr: *const u8, len: usize) -> i32 {
    let bytes = if len == 0 { &[][..] } else { unsafe { std::slice::from_raw_parts(ptr, len) } };
    let mut de = serde_json::Deserializer::from_slice(bytes);
    de.disable_recursion_limit();
    match serde_json::Value::deserialize(&mut de) {
        Ok(v) => {
            let ok = i32::from(de.end().is_ok());
            drop_flat(v);
            ok
        }
        Err(_) => 0,
    }
}

/// Drops a Value without recursion (the default drop recurses once per level, and fuzz inputs
/// nest deeper than the stack allows): children are moved to a list before their parent goes.
fn drop_flat(v: serde_json::Value) {
    let mut stack = vec![v];
    while let Some(v) = stack.pop() {
        match v {
            serde_json::Value::Array(a) => stack.extend(a),
            serde_json::Value::Object(m) => stack.extend(m.into_iter().map(|(_, v)| v)),
            _ => {}
        }
    }
}
