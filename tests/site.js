// node tests/site.js : checks the mask logic the documentation site's demos show.
const assert = require('assert');
const { analyze } = require('../docs/app.js');
const bits = a => a.join('');
let a = analyze('{"a":"hi","n":12}');
assert.strictEqual(bits(a.quote),      '01010100101010000');
assert.strictEqual(bits(a.inside),     '01100111001100000');
assert.strictEqual(bits(a.structural), '10001000010001001');
// an escaped quote does not end the string
a = analyze('"x\\"y":1');
assert.strictEqual(a.quote.reduce((p, q) => p + q, 0), 2);
assert.strictEqual(a.escapedQuote[3], 1);
assert.strictEqual(a.structural[a.text.indexOf(':')], 1);
assert.strictEqual(a.structural[a.text.indexOf('x')], 0);
// a backslash run: \\ then a quote closes the string
a = analyze('"a\\\\":1');
assert.strictEqual(a.quote[a.text.lastIndexOf('"')], 1);
assert.strictEqual(a.structural[a.text.indexOf(':')], 1);
// structure inside strings is ignored
a = analyze('["{[,:]}"]');
assert.deepStrictEqual(a.structural.map((v, i) => v ? a.text[i] : '').join(''), '[]');
console.log('docs/app.js mask logic: ok');
