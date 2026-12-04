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
  const $ = (s, el = document) => el.querySelector(s);
  const $$ = (s, el = document) => [...el.querySelectorAll(s)];
  const clamp = (x, a = 0, b = 1) => Math.min(b, Math.max(a, x));
  const reduced = matchMedia('(prefers-reduced-motion: reduce)').matches;
  const doc = document.documentElement;

  // ------------------------------------------------------------------ loader
  const loader = $('#loader');
  const skipLoader = reduced || sessionStorage.getItem('hj-seen') || /noload/.test(location.search);
  function ready() { document.body.classList.add('ready'); setTimeout(() => loader.remove(), 1000); }
  if (skipLoader) { loader.remove(); document.body.classList.add('ready'); }
  else {
    document.body.style.overflow = 'hidden';
    const word = $('#ld-word'), num = $('#ld-n');
    const target = 'memory', alpha = 'abcdefghijklmnopqrstuvwxyz';
    const t0 = performance.now(), D = 1250;
    (function tick(now) {
      const p = clamp((now - t0) / D);
      num.textContent = String(Math.round(p * 100)).padStart(3, '0');
      word.textContent = [...target].map((c, i) => (p > (i + 1) / (target.length + 1) ? c : alpha[(Math.random() * 26) | 0])).join('');
      if (p < 1) requestAnimationFrame(tick);
      else setTimeout(() => { loader.classList.add('out'); document.body.style.overflow = ''; sessionStorage.setItem('hj-seen', '1'); ready(); }, 220);
    })(t0);
  }

  // ------------------------------------------------------------------ cursor and telemetry
  const cur = $('#cursor');
  addEventListener('pointermove', e => {
    cur.style.transform = `translate(${e.clientX}px,${e.clientY}px)`;
    cur.classList.add('on');
    cur.classList.toggle('big', !!e.target.closest('.ribbon, .row, a, button'));
  }, { passive: true });
  const clock = $('#t-clock'), fpsEl = $('#t-fps');
  setInterval(() => { clock.textContent = new Date().toLocaleTimeString([], { hour12: false }); }, 1000);
  clock.textContent = new Date().toLocaleTimeString([], { hour12: false });
  let frames = 0, last = performance.now();
  (function f(now) { frames++; if (now - last > 600) { fpsEl.textContent = Math.round(frames * 1000 / (now - last)) + ' fps'; frames = 0; last = now; } requestAnimationFrame(f); })(last);

  // ------------------------------------------------------------------ 01 hero: the scanner
  const SAMPLE = '{"user":{"id":8841,"name":"ann","tags":["a","b"]},"text":"say \\"hi\\", {not a brace}","retweets":42,"geo":null,"ok":true,"scores":[1.5,2,3]}';
  const ribbon = $('#ribbon');
  const info = analyze(SAMPLE);
  const cells = [...SAMPLE].map((ch, i) => {
    const c = document.createElement('i');
    c.textContent = ch;
    if (info.structural[i]) c.classList.add('s');
    else if (info.inside[i] && !info.quote[i]) c.classList.add('q');
    ribbon.appendChild(c);
    return c;
  });
  const N = cells.length;
  let W = 32, pos = 0, steps = 0, manual = false, hold = 0, timer = 0;
  const rOff = $('#r-off'), rEx = $('#r-ex'), rSt = $('#r-st');
  function clearScan() { cells.forEach(c => c.classList.remove('w', 'seen')); pos = 0; steps = 0; show(0, 0); }
  function show(off, ex) { rOff.textContent = String(off).padStart(4, '0'); rEx.textContent = ex; rSt.textContent = steps; }
  function paint(a) {
    cells.forEach(c => c.classList.remove('w'));
    for (let i = Math.max(0, a); i < Math.min(N, a + W); i++) { cells[i].classList.remove('seen'); cells[i].classList.add('w'); }
  }
  function mark(a, b) { for (let i = Math.max(0, a); i < Math.min(N, b); i++) cells[i].classList.add('seen'); }
  function step() {
    if (manual) return;
    if (hold) { if (--hold === 0) clearScan(); return; }
    mark(pos - W, pos);
    paint(pos);
    steps++;
    show(pos, Math.min(N, pos + W));
    pos += W;
    if (pos >= N) { mark(N - W, N); hold = Math.round(1700 / (W === 1 ? 40 : 170)); }
  }
  function restart() { clearInterval(timer); clearScan(); hold = 0; timer = setInterval(step, W === 1 ? 40 : 170); }
  function setMode(simd) {
    W = simd ? 32 : 1;
    $('#m-simd').setAttribute('aria-pressed', simd); $('#m-byte').setAttribute('aria-pressed', !simd);
    restart();
  }
  $('#m-simd').addEventListener('click', () => setMode(true));
  $('#m-byte').addEventListener('click', () => setMode(false));
  let leave = 0;
  ribbon.addEventListener('pointermove', e => {
    const c = e.target.closest('i'); if (!c) return;
    manual = true; clearTimeout(leave);
    const idx = cells.indexOf(c), a = clamp(idx - (W >> 1), 0, Math.max(0, N - W));
    for (let i = a; i < a + W; i++) cells[i] && cells[i].classList.add('seen');
    paint(a); steps++; show(idx, Math.min(N, a + W));
  });
  ribbon.addEventListener('pointerleave', () => { leave = setTimeout(() => { manual = false; restart(); }, 1400); });
  if (!reduced) restart(); else { cells.forEach(c => c.classList.add('seen')); }

  // ------------------------------------------------------------------ 01 problem: words light up as you scroll
  const p1 = $('#p1'), keys = (p1.dataset.k || '').split('|');
  const text = p1.textContent; p1.textContent = '';
  const words = [];
  (function build() {
    let i = 0;
    while (i < text.length) {
      const hit = keys.find(k => text.startsWith(k, i));
      const w = document.createElement('span');
      w.className = 'w' + (hit ? ' k' : '');
      if (hit) { w.textContent = hit + ' '; i += hit.length + 1; }
      else { let j = text.indexOf(' ', i); if (j < 0) j = text.length; w.textContent = text.slice(i, j + 1); i = j + 1; }
      p1.appendChild(w); words.push(w);
    }
  })();
  function scrollWords() {
    const r = p1.getBoundingClientRect(), vh = innerHeight;
    const p = reduced ? 1 : clamp((vh * 0.82 - r.top) / (r.height + vh * 0.2));
    const n = Math.round(p * words.length);
    words.forEach((w, i) => w.classList.toggle('on', i < n));
  }

  // ------------------------------------------------------------------ 02 pinned: quote, flip, keep
  const grid = $('#grid'), input = $('#mask-input');
  const caps = [
    ['The input', '64 bytes of JSON, read with one load. No loop over characters.'],
    ['Compare', 'One instruction compares all 64 bytes against a quote and returns a 64-bit number, one bit per byte. A quote after an odd number of backslashes does not count: that is the orange one.'],
    ['Flip', 'Each quote flips a switch. A prefix XOR, six shift-and-XOR steps, turns the quote bits into a mask of everything inside a string.'],
    ['Keep', 'Brackets, colons and commas that are not inside a string are the structure. The bytes inside strings are never looked at one by one.'],
  ];
  let inside = [], total = 0;
  function renderGrid() {
    const txt = input.value.slice(0, 64), a = analyze(txt);
    grid.innerHTML = ''; inside = [];
    for (let b = 0; b < 2; b++) {
      const from = b * 32, to = Math.min(txt.length, from + 32);
      if (from >= txt.length) break;
      const blk = document.createElement('div'); blk.className = 'blk';
      const rl = document.createElement('div'); rl.className = 'rl'; rl.innerHTML = '<span>text</span><span>quote</span><span>inside</span><span>struct</span>';
      const rows = document.createElement('div'); rows.className = 'rows'; rows.style.setProperty('--n', 32);
      const rowCells = [[], [], [], []];
      for (let r = 0; r < 4; r++) for (let i = from; i < from + 32; i++) {
        const sp = document.createElement('span'); const has = i < to;
        if (r === 0) { sp.className = 't' + (has && a.structural[i] ? ' sx' : ''); sp.textContent = has ? (txt[i] === ' ' ? ' ' : txt[i]) : ''; }
        else {
          sp.className = 'r ' + 'qis'[r - 1];
          if (has) {
            const on = r === 1 ? (a.quote[i] || a.escapedQuote[i]) : r === 2 ? a.inside[i] : a.structural[i];
            sp.textContent = r === 1 ? (a.quote[i] ? '1' : a.escapedQuote[i] ? 'e' : '·') : (on ? '1' : '·');
            if (on) sp.dataset.on = '1';
            if (r === 1 && a.escapedQuote[i]) sp.classList.add('esc');
            if (r === 3) rowCells[3].push(sp);
          }
          if (r === 2) inside.push(sp);
        }
        rows.appendChild(sp);
      }
      blk.appendChild(rl); blk.appendChild(rows); grid.appendChild(blk);
    }
    total = inside.length;
    applyPin(true);
  }
  const pin = $('#simd'), capStep = $('#cap-step'), capP = $('#cap-p');
  let lastStep = -1;
  function applyPin(force) {
    const r = pin.getBoundingClientRect(), span = r.height - innerHeight;
    const p = clamp(-r.top / span);
    const stepI = p < 0.14 ? 0 : p < 0.4 ? 1 : p < 0.72 ? 2 : 3;
    if (stepI !== lastStep || force) {
      lastStep = stepI;
      grid.className = 'grid-wrap' + (stepI >= 1 ? ' show-q' : '') + (stepI >= 2 ? ' show-i' : '') + (stepI >= 3 ? ' show-s dim-s' : '');
      capStep.textContent = `Step ${stepI + 1} of 4 · ${caps[stepI][0]}`;
      capP.textContent = caps[stepI][1];
      $$('.r.q', grid).forEach(c => c.classList.toggle('on', !!c.dataset.on));
      $$('.r.s', grid).forEach(c => c.classList.toggle('on', !!c.dataset.on));
    }
    // the flip sweeps left to right through step 3, filling the inside mask
    const sweep = stepI < 2 ? 0 : stepI > 2 ? 1 : clamp((p - 0.4) / 0.32);
    const upto = Math.round(sweep * total);
    inside.forEach((c, i) => c.classList.toggle('on', !!c.dataset.on && i < upto));
  }
  input.addEventListener('input', renderGrid);
  renderGrid();

  // ------------------------------------------------------------------ 03 race
  const SIZE_MB = 40.4, SLOW = 350;
  const engines = [
    { n: 'yyjson 0.10', gbs: 3.06 }, { n: 'simdjson 3.10', gbs: 4.31 },
    { n: 'hyperjson · 1 core', gbs: 15.63, hj: 1 }, { n: 'hyperjson · 10 cores', gbs: 67.75, hj: 1 },
  ];
  const lanes = $('#lanes');
  const L = engines.map(e => {
    const el = document.createElement('div'); el.className = 'lane' + (e.hj ? ' hj' : '');
    el.innerHTML = `<div class="nm">${e.n}</div><div class="tr"><i></i></div><div class="tm">0.0 ms</div>`;
    lanes.appendChild(el);
    return { ms: SIZE_MB / e.gbs, bar: $('i', el), tm: $('.tm', el) };
  });
  let raf = 0;
  function runRace() {
    cancelAnimationFrame(raf);
    const t0 = performance.now();
    L.forEach(l => { l.bar.style.width = '0'; l.tm.classList.remove('done'); });
    (function step(now) {
      const real = (now - t0) / SLOW; let live = false;
      L.forEach(l => {
        const p = clamp(real / l.ms);
        l.bar.style.width = p * 100 + '%';
        l.tm.textContent = Math.min(real, l.ms).toFixed(l.ms < 1 ? 2 : 1) + ' ms';
        if (p >= 1) l.tm.classList.add('done'); else live = true;
      });
      if (live) raf = requestAnimationFrame(step);
    })(t0);
  }
  $('#again').addEventListener('click', runRace);
  let raced = false;
  new IntersectionObserver(es => es.forEach(e => { if (e.isIntersecting && !raced) { raced = true; runRace(); } }), { threshold: 0.4 }).observe($('#lanes'));

  // ------------------------------------------------------------------ 04 numbers: an index, not a chart
  // [workload, unit, hyperjson, simdjson, yyjson, group]
  const DATA = [
    ['Extract one field · 40 MB · 10 cores', 'GB/s', 67.75, 4.31, 3.06, 'lead'],
    ['Extract one field · one core', 'GB/s', 15.63, 4.31, 3.06, 'lead'],
    ['Path query · twitter.json', 'GB/s', 12.16, 6.94, 5.10, 'lead'],
    ['Visit every value · twitter.json', 'GB/s', 6.93, 4.39, 4.41, 'lead'],
    ['Visit every value · citm_catalog.json', 'GB/s', 7.58, 4.56, 4.74, 'lead'],
    ['NDJSON · 1.2 M documents · 10 cores', 'GB/s', 23.09, 4.86, 2.35, 'lead'],
    ['110-byte messages · parse and walk', 'M msg/s', 14.7, 9.4, 7.9, 'lead'],
    ['Build a tree · gsoc-2018.json', 'GB/s', 7.91, 5.54, 5.42, 'lead'],
    ['Build a tree · github_events.json', 'GB/s', 6.17, 4.97, 5.30, 'lead'],
    ['Build a tree · records.json, tiny values', 'GB/s', 2.22, 2.18, 3.00, 'lose'],
    ['Write a tree out · citm_catalog.json', 'GB/s', 10.9, 4.6, 18.4, 'lose'],
    ['Write a tree out · twitter.json', 'GB/s', 8.09, 1.97, 9.45, 'lose'],
    ['Read into structs · 10 MB of records', 'GB/s', 1.36, null, 2.66, 'lose'],
    ['Scalar fallback · no SIMD', 'GB/s', 0.9, null, 4.5, 'lose'],
  ];
  const fmt = v => v.toFixed(2);
  const ratio = d => d[2] / Math.max(d[3] || 0, d[4]);
  const rx = r => (r >= 10 ? r.toFixed(1) : r.toFixed(2)) + '×';
  const list = $('#list'), insp = $('#insp');
  let sel = -1;
  function inspect(i) {
    if (sel === i) return; sel = i;
    const d = DATA[i], r = ratio(d), mx = Math.max(d[2], d[3] || 0, d[4]);
    $$('.row', list).forEach((b, j) => { if (j !== i) b.removeAttribute('aria-current'); else b.setAttribute('aria-current', 'true'); });
    const rows = [['hyperjson', d[2], 'hjb'], ['simdjson', d[3], ''], ['yyjson', d[4], '']].filter(x => x[1] != null);
    insp.innerHTML = `<div class="lab">Nº ${String(i + 1).padStart(2, '0')} · ${d[5] === 'lead' ? 'hyperjson leads' : 'yyjson wins'}</div>
      <div><div class="ttl">${d[0]}</div><div class="big" style="color:${d[5] === 'lose' ? 'var(--hot)' : 'inherit'}">${r >= 10 ? r.toFixed(1) : r.toFixed(2)}<small>${d[5] === 'lead' ? 'times the best other engine' : 'of yyjson\'s speed'}</small></div></div>
      <div class="mini">${rows.map(x => `<div class="${x[2]}"><span>${x[0]}</span><span class="t"><i style="width:0"></i></span><b>${fmt(x[1])}</b></div>`).join('')}</div>
      <div class="lab">${d[1]} · higher is better · Apple M5</div>`;
    requestAnimationFrame(() => $$('.mini .t i', insp).forEach((el, k) => { el.style.width = (rows[k][1] / mx * 100) + '%'; }));
  }
  let group = '';
  DATA.forEach((d, i) => {
    if (d[5] !== group) {
      group = d[5];
      const g = document.createElement('div'); g.className = 'grp' + (group === 'lose' ? ' lose' : '');
      g.innerHTML = group === 'lead' ? '<span>Where hyperjson leads</span><span>× best other</span>' : '<span>Where yyjson still wins</span><span>× yyjson</span>';
      list.appendChild(g);
    }
    const b = document.createElement('button'); b.className = 'row' + (d[5] === 'lose' ? ' lose' : ''); b.setAttribute('role', 'listitem');
    b.innerHTML = `<span class="n">${String(i + 1).padStart(2, '0')}</span><span>${d[0]}</span><span class="v">${fmt(d[2])}</span><span class="x">${rx(ratio(d))}</span>`;
    b.addEventListener('pointerenter', () => inspect(i)); b.addEventListener('focus', () => inspect(i)); b.addEventListener('click', () => inspect(i));
    list.appendChild(b);
  });
  inspect(0);

  // ------------------------------------------------------------------ 05 copy
  $('#copy').addEventListener('click', e => {
    const t = $('#code pre').textContent;
    (navigator.clipboard ? navigator.clipboard.writeText(t) : Promise.reject()).then(() => { e.target.textContent = 'Copied'; setTimeout(() => (e.target.textContent = 'Copy'), 1400); }).catch(() => {});
  });

  // ------------------------------------------------------------------ one scroll handler
  const chapter = $('#chapter'), secs = $$('[data-ch]');
  let tick = false;
  function onScroll() {
    tick = false;
    scrollWords(); applyPin(false);
    let name = secs[0].dataset.ch;
    secs.forEach(s => { if (s.getBoundingClientRect().top < innerHeight * 0.45) name = s.dataset.ch; });
    if (chapter.textContent !== name) chapter.textContent = name;
    const under = secs.find(s => { const r = s.getBoundingClientRect(); return r.top <= 30 && r.bottom > 30; });
    $('.bar').classList.toggle('dark', !!under && under.classList.contains('race'));
  }
  addEventListener('scroll', () => { if (!tick) { tick = true; requestAnimationFrame(onScroll); } }, { passive: true });
  addEventListener('resize', onScroll);
  onScroll();
})();
