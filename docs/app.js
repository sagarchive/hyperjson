// Pure analysis shared by the demos (and tested with node: see docs/test_app.js).
function analyze(text) {
  const n = text.length;
  const r = { text, backslash: Array(n).fill(0), quote: Array(n).fill(0), escapedQuote: Array(n).fill(0),
              inside: Array(n).fill(0), structural: Array(n).fill(0) };
  let inStr = false, esc = false;
  for (let i = 0; i < n; i++) {
    const c = text[i];
    const wasEsc = esc;
    esc = false;
    if (inStr) {
      if (wasEsc) { if (c === '"') r.escapedQuote[i] = 1; }
      else if (c === '\\') { esc = true; r.backslash[i] = 1; }
      else if (c === '"') { r.quote[i] = 1; inStr = false; }
    } else if (c === '"') { r.quote[i] = 1; inStr = true; }
    r.inside[i] = inStr ? 1 : 0;
    if (!inStr && !r.quote[i] && '{}[]:,'.includes(c)) r.structural[i] = 1;
  }
  return r;
}
if (typeof module !== 'undefined') module.exports = { analyze };

if (typeof document !== 'undefined') (function () {
  const $ = (q, el = document) => el.querySelector(q);
  const reduced = matchMedia('(prefers-reduced-motion: reduce)').matches;
  const clamp = (x, a = 0, b = 1) => Math.min(b, Math.max(a, x));
  const onView = (el, fn, threshold = 0.35) => {
    const io = new IntersectionObserver(es => es.forEach(e => { if (e.isIntersecting) { fn(); io.disconnect(); } }), { threshold });
    io.observe(el);
  };
  const copy = (text, btn) => navigator.clipboard && navigator.clipboard.writeText(text).then(() => {
    const t = btn.textContent; btn.textContent = 'Copied'; setTimeout(() => (btn.textContent = t), 1300);
  });
  document.querySelectorAll('[data-copy]').forEach(b => b.addEventListener('click', () => copy(b.dataset.copy, b)));

  // ---------------------------------------------------------------- hero: a stream of JSON lit as it passes the scan line
  const SPEC = [[90, 209, 255], [124, 242, 176], [255, 211, 107], [255, 138, 92]];
  const spec = t => { const x = t * 3, i = Math.min(2, Math.floor(x)), f = x - i, a = SPEC[i], b = SPEC[i + 1];
    return `rgb(${(a[0] + (b[0] - a[0]) * f) | 0},${(a[1] + (b[1] - a[1]) * f) | 0},${(a[2] + (b[2] - a[2]) * f) | 0})`; };
  const COLS = 64;
  let stream = '';
  const names = ['ann', 'bob', 'cleo', 'dev', 'eve'], words = ['say \\"hi\\"', 'fast, really', 'a{b}c', 'ok', 'José'];
  for (let i = 0; stream.length < COLS * 240; i++)
    stream += `{"id":${1000 + i * 37},"user":{"name":"${names[i % 5]}","tags":["x","y${i % 9}"]},"text":"${words[i % 5]}","ok":${i % 3 ? 'true' : 'false'},"score":${(i % 17) / 4}},`;
  const A = analyze(stream);
  const colour = [...stream].map((c, i) => A.structural[i] ? spec((i % COLS) / (COLS - 1)) : null);
  const cv = $('#lanes'), ctx = cv.getContext('2d');
  let W = 0, H = 0, cw = 0, lh = 0, x0 = 0, off = 0, last = 0, running = false;
  function size() {
    const dpr = Math.min(2, devicePixelRatio || 1), r = cv.getBoundingClientRect();
    W = r.width; H = r.height; cv.width = W * dpr; cv.height = H * dpr; ctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    const area = W > 900 ? W * 0.56 : W * 0.96;
    cw = area / COLS; lh = Math.max(12, cw * 1.55); x0 = W - area - (W > 900 ? W * 0.03 : 0) ;
    ctx.font = `500 ${Math.max(8, cw * 1.18)}px "JetBrains Mono", monospace`; ctx.textBaseline = 'middle'; ctx.textAlign = 'center';
  }
  function draw(dt) {
    off += dt * 0.022 * lh;
    const rows = stream.length / COLS, beam = H * 0.58;
    ctx.clearRect(0, 0, W, H);
    const first = Math.floor(off / lh), shift = off - first * lh;
    for (let r = 0; r * lh - shift < H + lh; r++) {
      const row = (first + r) % rows, y = r * lh - shift + lh / 2, lit = y < beam;
      for (let c = 0; c < COLS; c++) {
        const i = row * COLS + c, ch = stream[i];
        if (ch === ' ') continue;
        if (lit && colour[i]) { ctx.fillStyle = colour[i]; ctx.globalAlpha = 0.95; }
        else if (lit && A.inside[i]) { ctx.fillStyle = '#ffd36b'; ctx.globalAlpha = 0.16; }
        else { ctx.fillStyle = '#ffffff'; ctx.globalAlpha = lit ? 0.11 : 0.07; }
        ctx.fillText(ch, x0 + (c + 0.5) * cw, y);
      }
    }
    ctx.globalAlpha = 1;
    const g = ctx.createLinearGradient(x0, 0, x0 + COLS * cw, 0);
    SPEC.forEach((s, k) => g.addColorStop(k / 3, `rgba(${s[0]},${s[1]},${s[2]},0.9)`));
    ctx.fillStyle = g; ctx.fillRect(x0, beam, COLS * cw, 1.5);
    const glow = ctx.createLinearGradient(0, beam - 40, 0, beam);
    glow.addColorStop(0, 'rgba(124,242,176,0)'); glow.addColorStop(1, 'rgba(124,242,176,0.07)');
    ctx.fillStyle = glow; ctx.fillRect(x0, beam - 40, COLS * cw, 40);
  }
  function loop(t) { if (!running) return; draw(Math.min(50, t - (last || t))); last = t; requestAnimationFrame(loop); }
  size(); draw(0);
  addEventListener('resize', () => { size(); draw(0); });
  if (!reduced) new IntersectionObserver(es => es.forEach(e => {
    running = e.isIntersecting; last = 0; if (running) requestAnimationFrame(loop);
  })).observe(cv);

  // ---------------------------------------------------------------- 01 masks
  const inp = $('#mask-input'), mrows = $('#mrows'), mnote = $('#mnote');
  function masks() {
    const t = inp.value.slice(0, 64), a = analyze(t);
    const rows = [['text', i => ({ v: t[i], c: 't' })],
                  ['quote', i => ({ v: a.quote[i] ? '1' : a.escapedQuote[i] ? 'e' : '·', c: a.quote[i] ? 'q' : a.escapedQuote[i] ? 'e' : '' })],
                  ['inside', i => ({ v: a.inside[i] ? '1' : '·', c: a.inside[i] ? 'i' : '' })],
                  ['struct', i => ({ v: a.structural[i] ? '1' : '·', c: a.structural[i] ? 's' : '' })]];
    let html = '';
    for (let b = 0; b < Math.max(1, Math.ceil(t.length / 32)); b++)
      for (const [label, f] of rows) {
        html += `<div class="mr"><span class="l">${label}</span><div class="cells">`;
        for (let i = b * 32; i < b * 32 + 32; i++) {
          if (i >= t.length) { html += '<b></b>'; continue; }
          const { v, c } = f(i);
          html += `<b class="${c}">${(v === ' ' ? ' ' : v).replace('&', '&amp;').replace('<', '&lt;')}</b>`;
        }
        html += '</div></div>';
      }
    mrows.innerHTML = html;
    const s = a.structural.reduce((x, y) => x + y, 0), ins = a.inside.reduce((x, y) => x + y, 0);
    mnote.innerHTML = `<b>${s}</b> structural bytes to visit · <b>${ins}</b> bytes inside strings never looked at one by one`;
  }
  inp.addEventListener('input', masks); masks();

  // ---------------------------------------------------------------- 02 race (measured speeds, slowed 350x)
  const MB = 40.4, SLOW = 350;
  const eng = [['yyjson 0.10', 3.06], ['simdjson 3.10', 4.31], ['hyperjson · 1 core', 15.63, 1], ['hyperjson · 10 cores', 67.75, 1]];
  const race = $('#race');
  const L = eng.map(([n, g, hj]) => {
    const el = document.createElement('div'); el.className = 'race-l' + (hj ? ' hj' : '');
    el.innerHTML = `<span class="n">${n}</span><span class="tr"><i></i></span><span class="t">0.0 ms</span>`;
    race.appendChild(el);
    return { ms: MB / g, bar: $('i', el), t: $('.t', el) };
  });
  let raf = 0;
  function run() {
    cancelAnimationFrame(raf); const t0 = performance.now();
    L.forEach(l => l.t.classList.remove('done'));
    (function step(now) {
      const real = (now - t0) / SLOW; let live = false;
      L.forEach(l => { const p = clamp(real / l.ms); l.bar.style.width = p * 100 + '%';
        l.t.textContent = Math.min(real, l.ms).toFixed(l.ms < 1 ? 2 : 1) + ' ms'; if (p >= 1) l.t.classList.add('done'); else live = true; });
      if (live) raf = requestAnimationFrame(step);
    })(t0);
  }
  $('#again').addEventListener('click', run);
  onView(race, run);

  // ---------------------------------------------------------------- 03 chunks
  const ch = $('#chunks');
  const parity = [0, 1, 1, 0, 1, 0, 0, 1, 1, 0];   // quote-count parity of each chunk (illustrative)
  let inside = 0;
  const states = parity.map(p => { const s = inside; inside ^= p; return s; });
  ch.innerHTML = parity.map(() => '<div class="chunk"><i></i><em>? / ?</em></div>').join('');
  function cores() {
    [...ch.children].forEach((c, k) => { c.classList.remove('run', 'fix'); $('em', c).textContent = 'in / out'; void c.offsetWidth;
      setTimeout(() => c.classList.add('run'), k * 40); });
    setTimeout(() => [...ch.children].forEach((c, k) => setTimeout(() => { c.classList.add('fix'); $('em', c).textContent = states[k] ? 'starts in' : 'starts out'; }, k * 90)), 1900);
  }
  onView(ch, cores);
  ch.addEventListener('click', cores);

  // ---------------------------------------------------------------- 04 benchmarks
  const D = [  // [workload, detail, hyperjson, simdjson, yyjson, group]
    ['Extract a field', '40 MB, all 10 cores', 67.75, 4.31, 3.06, 'lead'],
    ['Extract a field', '40 MB, one core', 15.63, 4.31, 3.06, 'lead'],
    ['Path query', 'twitter.json', 12.16, 6.94, 5.10, 'lead'],
    ['Visit every value', 'twitter.json', 6.93, 4.39, 4.41, 'lead'],
    ['Visit every value', 'citm_catalog.json', 7.58, 4.56, 4.74, 'lead'],
    ['NDJSON', '1.2M documents, 10 cores', 23.09, 4.86, 2.35, 'lead'],
    ['Small messages', '110 bytes, million/s', 14.7, 9.4, 7.9, 'lead'],
    ['Build a tree', 'gsoc-2018.json', 7.69, 5.55, 5.19, 'lead'],
    ['Build a tree', 'github_events.json', 6.06, 4.98, 5.29, 'lead'],
    ['Write a tree', 'twitter.json', 11.95, 2.15, 9.65, 'lead'],
    ['Write a tree', 'gsoc-2018.json', 13.99, 1.06, 6.90, 'lead'],
    ['Write a tree', 'update-center.json', 9.82, 1.66, 7.57, 'lead'],
    ['Write a tree', 'github_events.json', 12.06, 1.94, 10.30, 'lead'],
    ['Write a tree', 'tiny_objects.json', 3.24, 0.88, 2.92, 'lead'],
    ['Pretty-print', 'twitter.json', 9.64, null, 6.28, 'lead'],
    ['Pretty-print', 'citm_catalog.json', 12.36, null, 10.50, 'lead'],
    ['Build a tree', 'records.json, dense', 2.42, 2.20, 2.89, 'lose'],
    ['Build a tree', 'tiny_objects.json, dense', 1.78, 1.37, 2.47, 'lose'],
    ['Write a tree', 'records.json', 3.38, 0.99, 4.36, 'lose'],
    ['Write a tree', 'mesh.json, doubles', 1.99, 0.51, 2.23, 'lose'],
    ['Write a tree', 'canada.json, doubles', 1.59, 0.52, 1.67, 'lose'],
    ['Pretty-print', 'tiny_objects.json', 1.79, null, 2.37, 'lose'],
    ['Pretty-print', 'records.json', 2.63, null, 3.58, 'lose'],
    ['Read into structs', '10 MB of records', 2.17, null, 2.29, 'lose'],
    ['Scalar build', 'no SIMD, build a tree, twitter.json', 1.79, null, 4.89, 'lose'],
  ];
  const bench = $('#bench');
  function show(group) {
    bench.innerHTML = D.filter(d => d[5] === group).map(d => {
      const others = [d[3], d[4]].filter(v => v != null), best = Math.max(...others), mx = Math.max(d[2], ...others), r = d[2] / best;
      const bar = (n, v, c) => v == null ? '' : `<div class="bar ${c}"><span>${n}</span><span class="tk"><i data-w="${(v / mx * 100).toFixed(1)}"></i></span><b>${v.toFixed(2)}</b></div>`;
      return `<div class="brow"><div class="w">${d[0]}<small>${d[1]}</small></div><div class="bars">${bar('hyperjson', d[2], 'hj')}${bar('simdjson', d[3], '')}${bar('yyjson', d[4], '')}</div><div class="x ${r >= 1 ? 'up' : 'down'}">${r >= 10 ? r.toFixed(1) : r.toFixed(2)}×</div></div>`;
    }).join('');
    requestAnimationFrame(() => requestAnimationFrame(() => bench.querySelectorAll('.tk i').forEach(i => (i.style.width = i.dataset.w + '%'))));
  }
  document.querySelectorAll('.tabs button').forEach(b => b.addEventListener('click', () => {
    document.querySelectorAll('.tabs button').forEach(x => x.setAttribute('aria-selected', x === b)); show(b.dataset.t);
  }));
  onView(bench, () => show('lead'), 0.1);

  // ---------------------------------------------------------------- 05 code
  const SNIP = {
    'Tree': `#include <hyperjson/hyperjson_dom.hpp>

hyperjson::Document doc;
if (doc.parse(text) == hyperjson::Error::Ok) {
    auto tweet = doc.root()["statuses"][0];
    int64_t n = tweet["retweet_count"].as_int64();
    // back to text; write(&len) skips the std::string copy
    std::string out = doc.root().to_string();
}
// where and why it failed: offset, line, column
hyperjson::ErrorInfo e = hyperjson::explain(text);`,
    'Extract': `#include <hyperjson/hyperjson.hpp>

// every value of a key at any depth, in one pass, no tree
hyperjson::PaddedBuffer buf(text);
hyperjson::Parser parser;
uint64_t sum = 0;
parser.fused_for_each_field(buf, "retweet_count", [&](const char* v) {
    uint64_t x = 0;
    hyperjson::detail::parse_u64_fast(v, x);
    sum += x;
});`,
    'Structs': `#include <hyperjson/hyperjson_serde.hpp>

struct User { int64_t id; std::string name; std::optional<std::string> email; };
HYPERJSON_FIELDS(User, id, name, email)

User u;
// unknown members are skipped
hyperjson::from_json(R"({"id":1,"name":"ann","x":[1]})", u);
std::string s = hyperjson::to_json(u);`,
    'Edit': `#include <hyperjson/hyperjson_edit.hpp>

// change one value; every other byte of the text stays as it was
hyperjson::Editor ed;
ed.open(text);
ed.replace("/user/name", "\\"new\\"");
std::string patched;
ed.apply(patched);`,
  };
  const hl = src => src.replace(/&/g, '&amp;').replace(/</g, '&lt;')
    .replace(/(\/\/[^\n]*)|(R"\(.*?\)")|("(?:[^"\\\n]|\\.)*")|\b(\d+)\b|\b(int64_t|uint64_t|auto|struct|const|char|if|return|for)\b/g,
      (m, c, r, s, n, k) => c ? `<span class="c">${c}</span>` : (r || s) ? `<span class="s">${m}</span>` : n ? `<span class="n">${n}</span>` : `<span class="k">${k}</span>`);
  const tabs = $('#ctabs'), pre = $('#cpre');
  let cur = 'Tree';
  function code(name) {
    cur = name; pre.innerHTML = hl(SNIP[name]);
    tabs.querySelectorAll('button').forEach(b => b.setAttribute('aria-selected', b.textContent === name));
  }
  tabs.innerHTML = Object.keys(SNIP).map(n => `<button role="tab">${n}</button>`).join('');
  tabs.querySelectorAll('button').forEach(b => b.addEventListener('click', () => code(b.textContent)));
  $('#ccopy').addEventListener('click', e => copy(SNIP[cur], e.target));
  code('Tree');
})();
