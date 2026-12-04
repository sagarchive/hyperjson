// sonic-rs on the same tasks as bench_real.cpp, same timing method (200 ms warm-up,
// 15 samples of ~20 ms, best and median).
use sonic_rs::{JsonContainerTrait, JsonValueTrait, Value};
use std::time::{Duration, Instant};

#[derive(Default, Clone, Copy)]
struct R { sum: f64, count: usize }

fn num(v: &Value) -> f64 {
    if let Some(u) = v.as_u64() { u as f64 } else if let Some(i) = v.as_i64() { i as f64 } else { v.as_f64().unwrap_or(0.0) }
}
fn walk(v: &Value, r: &mut R) {
    r.count += 1;
    if let Some(o) = v.as_object() { for (_, x) in o.iter() { walk(x, r); } }
    else if let Some(a) = v.as_array() { for x in a.iter() { walk(x, r); } }
    else if v.is_number() { r.sum += num(v); }
}
fn extract(v: &Value, r: &mut R) {
    if let Some(o) = v.as_object() {
        for (k, x) in o.iter() {
            if k == "retweet_count" { r.sum += num(x); r.count += 1; } else { extract(x, r); }
        }
    } else if let Some(a) = v.as_array() { for x in a.iter() { extract(x, r); } }
}
fn time(bytes: usize, f: &dyn Fn() -> R) -> (f64, f64) {
    let mut sink = 0.0; let mut calls = 0usize; let w0 = Instant::now();
    while w0.elapsed() < Duration::from_millis(200) { sink += f().sum; calls += 1; }
    let per = (calls / 10).max(1);
    let mut g: Vec<f64> = (0..15).map(|_| {
        let t0 = Instant::now(); for _ in 0..per { sink += f().sum; }
        (bytes * per) as f64 / 1e9 / t0.elapsed().as_secs_f64()
    }).collect();
    g.sort_by(|a, b| a.partial_cmp(b).unwrap());
    std::hint::black_box(sink);
    (g[14], g[7])
}
fn main() {
    let dir = std::env::args().nth(1).unwrap_or("data".into());
    for name in ["twitter.json", "canada.json", "citm_catalog.json"] {
        let s = std::fs::read(format!("{dir}/{name}")).unwrap();
        let w = || { let v: Value = sonic_rs::from_slice(&s).unwrap(); let mut r = R::default(); walk(&v, &mut r); r };
        let r = w(); let (b, m) = time(s.len(), &w);
        println!("walk {:<22} sonic-rs {:6.2} ({:5.2}) GB/s   count={} sum={:.17e}", name, b, m, r.count, r.sum);
        if name == "twitter.json" {
            let q = || { let v: Value = sonic_rs::from_slice(&s).unwrap(); let mut r = R::default();
                for st in v.get("statuses").unwrap().as_array().unwrap().iter() { r.sum += num(st.get("retweet_count").unwrap()); r.count += 1; } r };
            let r = q(); let (b, m) = time(s.len(), &q);
            println!("query retweet_count          sonic-rs {:6.2} ({:5.2}) GB/s   count={} sum={}", b, m, r.count, r.sum);
            let e = || { let v: Value = sonic_rs::from_slice(&s).unwrap(); let mut r = R::default(); extract(&v, &mut r); r };
            let r = e(); let (b, m) = time(s.len(), &e);
            println!("extract retweet_count*       sonic-rs {:6.2} ({:5.2}) GB/s   count={} sum={}", b, m, r.count, r.sum);
        }
    }
}
