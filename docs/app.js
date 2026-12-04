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
  const reduced = matchMedia('(prefers-reduced-motion: reduce)').matches;

  // ---- 1. Same question, four engines (real throughput numbers, slowed down) ----
  const SIZE_MB = 40.4;                       // twitter.json x64
  const engines = [
    { name: 'yyjson 0.10', gbs: 3.06, cls: 'other' },
    { name: 'simdjson 3.10', gbs: 4.31, cls: 'other' },
    { name: 'hyperjson, 1 core', gbs: 15.63, cls: 'hj' },
    { name: 'hyperjson, 10 cores', gbs: 67.75, cls: 'hj' },
  ];
  const SLOW = 350;                           // 1 ms of real time = 0.35 s on screen
  const race = $('#race');
  const rows = engines.map(e => {
    const ms = SIZE_MB / e.gbs;               // MB / (GB/s) = ms
    const row = document.createElement('div');
    row.className = 'lane ' + e.cls;
    row.innerHTML = `<div class="lane-name">${e.name}</div><div class="track"><div class="fill"></div></div><div class="lane-time">—</div>`;
    race.appendChild(row);
    return { e, ms, fill: $('.fill', row), time: $('.lane-time', row) };
  });
  let raf = 0, t0 = 0;
  function runRace() {
    cancelAnimationFrame(raf);
    rows.forEach(r => { r.fill.style.width = '0%'; r.time.textContent = '…'; r.done = false; });
    t0 = performance.now();
    const step = now => {
      const real = (now - t0) / SLOW;         // elapsed "real" milliseconds
      let alive = false;
      rows.forEach(r => {
        const p = Math.min(1, real / r.ms);
        r.fill.style.width = (p * 100).toFixed(1) + '%';
        if (p >= 1 && !r.done) { r.done = true; r.time.textContent = r.ms.toFixed(r.ms < 1 ? 2 : 1) + ' ms'; r.time.classList.add('done'); }
        if (p < 1) alive = true;
      });
      if (alive) raf = requestAnimationFrame(step);
    };
    rows.forEach(r => r.time.classList.remove('done'));
    raf = requestAnimationFrame(step);
  }
  $('#race-run').addEventListener('click', runRace);

  // ---- 2. Byte at a time vs 64 at a time ----
  const SAMPLE = '{"id":1,"q":"say \\"hi\\"","tags":["a","b"],"ok":true}';
  const WIN = 16;                              // shown as 16 so it fits; the real kernels take 32 or 64
  const lanes = { scalar: $('#lane-scalar'), simd: $('#lane-simd') };
  const info = analyze(SAMPLE);
  function build(lane) {
    lane.innerHTML = '';
    return [...SAMPLE].map((ch, i) => {
      const s = document.createElement('span');
      s.className = 'cell';
      s.textContent = ch === ' ' ? ' ' : ch;
      lane.appendChild(s);
      return s;
    });
  }
  let cells = { scalar: build(lanes.scalar), simd: build(lanes.simd) };
  let sTick = 0, vTick = 0, timer = 0, playing = false;
  const sCount = $('#scalar-steps'), vCount = $('#simd-steps');
  function mark(cs, a, b) {
    for (let i = a; i < b && i < cs.length; i++) {
      cs[i].classList.remove('now'); cs[i].classList.add('done');
      if (info.structural[i]) cs[i].classList.add('struct');
      else if (info.inside[i] && !info.quote[i]) cs[i].classList.add('instr');
    }
  }
  function frame() {
    const n = SAMPLE.length;
    if (sTick < n) {
      cells.scalar.forEach(c => c.classList.remove('now'));
      cells.scalar[sTick].classList.add('now');
      mark(cells.scalar, sTick, sTick + 1);
      sTick++;
    }
    if (vTick * WIN < n) {
      cells.simd.forEach(c => c.classList.remove('now'));
      for (let i = vTick * WIN; i < Math.min(n, (vTick + 1) * WIN); i++) cells.simd[i].classList.add('now');
      mark(cells.simd, vTick * WIN, (vTick + 1) * WIN);
      vTick++;
    }
    sCount.textContent = sTick; vCount.textContent = vTick;
    if (sTick >= n && vTick * WIN >= n) stop();
  }
  function play() { if (playing) return; playing = true; $('#duel-play').textContent = 'Pause'; timer = setInterval(frame, 260); }
  function stop() { playing = false; clearInterval(timer); $('#duel-play').textContent = 'Play'; }
  $('#duel-play').addEventListener('click', () => (playing ? stop() : play()));
  $('#duel-reset').addEventListener('click', () => {
    stop(); sTick = vTick = 0; cells = { scalar: build(lanes.scalar), simd: build(lanes.simd) }; sCount.textContent = vCount.textContent = 0;
  });

  // ---- 3. The masks, step by step ----
  const input = $('#mask-input');
  const out = $('#mask-rows');
  const stepsEl = $('#mask-steps');
  const labels = [
    ['text', 'the input, 64 bytes at a time'],
    ['quote', 'one SIMD compare against \'"\' gives a bit per byte (an escaped quote does not count)'],
    ['inside', 'prefix XOR of the quote bits: 1 from an opening quote up to its closing quote'],
    ['structural', 'one of { } [ ] : , and not inside a string: the only bytes the grammar needs to look at'],
  ];
  let shown = 1;
  function renderMasks() {
    const text = input.value.slice(0, 64);
    const a = analyze(text);
    out.innerHTML = '';
    labels.forEach(([key, note], idx) => {
      const row = document.createElement('div');
      row.className = 'mrow' + (idx < shown ? ' on' : '');
      const cellsHtml = [...text].map((ch, i) => {
        let cls = '', v = ch === ' ' ? ' ' : ch;
        if (key === 'quote') { v = a.quote[i] ? '1' : a.escapedQuote[i] ? 'e' : '·'; cls = a.quote[i] ? 'hit' : a.escapedQuote[i] ? 'esc' : ''; }
        if (key === 'inside') { v = a.inside[i] ? '1' : '·'; cls = a.inside[i] ? 'in' : ''; }
        if (key === 'structural') { v = a.structural[i] ? '1' : '·'; cls = a.structural[i] ? 'hit' : ''; }
        return `<span class="mc ${cls}">${v.replace('&', '&amp;').replace('<', '&lt;')}</span>`;
      }).join('');
      row.innerHTML = `<div class="mlabel"><b>${key}</b><small>${note}</small></div><div class="mcells">${cellsHtml}</div>`;
      out.appendChild(row);
    });
    const s = a.structural.reduce((x, y) => x + y, 0), ins = a.inside.reduce((x, y) => x + y, 0);
    stepsEl.textContent = shown >= labels.length
      ? `${s} structural bytes found; ${ins} bytes inside strings are never looked at one by one.`
      : `Step ${shown} of ${labels.length}`;
  }
  $('#mask-next').addEventListener('click', () => { shown = shown >= labels.length ? 1 : shown + 1; renderMasks(); });
  $('#mask-all').addEventListener('click', () => { shown = labels.length; renderMasks(); });
  input.addEventListener('input', renderMasks);
  renderMasks();

  // ---- 4. Bars grow when scrolled into view ----
  const io = new IntersectionObserver(es => es.forEach(e => { if (e.isIntersecting) { e.target.classList.add('in'); io.unobserve(e.target); } }), { threshold: 0.25 });
  document.querySelectorAll('.reveal, .bars').forEach(el => io.observe(el));
  if (!reduced) { runRace(); setTimeout(play, 600); }
  else { document.querySelectorAll('.reveal, .bars').forEach(el => el.classList.add('in')); }
})();
