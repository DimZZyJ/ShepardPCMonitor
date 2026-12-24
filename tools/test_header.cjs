const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const vm = require('node:vm');

const source = fs.readFileSync(path.join(__dirname, '../src/net.cpp'), 'utf8');
const texts = [];
const canvas = { width: 320, height: 240, getContext: () => ({
  fillRect() {}, fillText(text) { texts.push(text); },
}) };
const fields = { prev: canvas, hShowTitle: {}, hTitle: {}, tz: { options: [{ value: 'UTC0' }] } };
const context = {
  $: id => fields[id] ??= {},
  S: {
    theme: {}, layout: { grid: {}, columns: 1 },
    header: { enabled: true, title: 'Test title', showIp: true, showClients: true, logo: -1, timeZone: 'UTC0' },
    display: {}, background: {},
  },
  bgImgs: [], icImgs: [], metrics: [], location: { hostname: '192.168.1.10' },
  screenSize: () => [320, 240],
};
vm.createContext(context);
vm.runInContext(source.slice(source.indexOf('function headerHeight(){'), source.indexOf('function gridGeometry(){')), context);
vm.runInContext(source.slice(source.indexOf('function fillForm(){'), source.indexOf('function apply(){')), context);
const previewStart = source.indexOf('function updatePreview(){');
vm.runInContext(source.slice(previewStart, source.indexOf('function sendCmd(', previewStart)), context);

context.fillForm();
assert.equal(fields.hShowTitle.checked, true, 'Old settings show the title by default');
assert.equal(context.headerHeight(), 35);
context.updatePreview();
assert.ok(texts.includes('Test title'));
fields.hShowTitle.checked = false;
context.readForm();
assert.equal(context.S.header.showTitle, false);
assert.equal(context.headerHeight(), 19);
assert.equal(context.S.header.title, 'Test title', 'Hiding the title preserves its text');
texts.length = 0;
context.updatePreview();
assert.ok(!texts.includes('Test title'));
assert.ok(texts.some(text => text.includes('IP: 192.168.1.10') && text.includes('WS: 1')));
context.fillForm();
assert.equal(fields.hShowTitle.checked, false);
fields.hShowTitle.checked = true;
context.readForm();
texts.length = 0;
assert.equal(context.headerHeight(), 35);
context.updatePreview();
assert.ok(texts.includes('Test title'));
for (let mask = 0; mask < 64; mask++) {
  const h = context.S.header;
  Object.assign(h, { enabled: true, title: 'Test title', showTitle: !!(mask & 1),
    showIp: !!(mask & 2), showClients: !!(mask & 4), showTime: !!(mask & 8),
    logo: mask & 16 ? 0 : -1 });
  if (mask & 32) h.title = '';
  const rows = Number(h.showTitle && !!h.title) + Number(h.showIp || h.showClients || h.showTime);
  assert.equal(context.headerHeight(), h.logo >= 0 ? 35 : rows ? 3 + 16 * rows : 0);
  context.updatePreview();
  h.enabled = false;
  assert.equal(context.headerHeight(), 0);
}
console.log('Header title visibility and 64 adaptive height configurations passed');
