const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');

const source = fs.readFileSync(path.join(__dirname, '../src/net.cpp'), 'utf8');
const page = source.slice(source.indexOf('const char UI_PAGE'));
new vm.Script(page.match(/<script>([\s\S]*?)<\/script>/)[1]);
const layout = source.slice(source.indexOf('function rectFor('), source.indexOf('function selectMetric('));
const context = {
  S: { display: { rotation: 0 }, header: { enabled: true },
    layout: { columns: 1, rowStyle: 'bar', custom: true,
      items: [{ key: 'cpu', x: 999, y: -4, w: 999, h: 999 }] } },
  metrics: [{ key: 'cpu' }],
};
context.screenSize = () => context.S.display.rotation === 90 ? [240, 320] : [320, 240];
vm.createContext(context);
vm.runInContext(layout, context);
const rect = () => {
  const p = context.rectFor(context.metrics[0], 0);
  return [p.x, p.y, p.w, p.h];
};
assert.deepEqual(rect(), [0, 35, 320, 205]);
context.S.display.rotation = 90;
assert.deepEqual(rect(), [0, 35, 240, 285]);
assert.equal(context.S.layout.items[0].x, 999);
context.S.layout.custom = false;
assert.deepEqual(rect(), [4, 38, 232, 30]);
context.S.header.enabled = false;
assert.deepEqual(rect(), [4, 2, 232, 30]);
context.S.layout.custom = true;
context.storeRect({ key: 'cpu', x: 8, y: 10, w: 100, h: 40 });
assert.equal(context.S.layout.items.length, 1);
assert.deepEqual(rect(), [8, 10, 100, 40]);
console.log('UI JavaScript syntax and layout geometry: OK');
