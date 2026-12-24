const assert = require('node:assert/strict');
const fs = require('node:fs');
const vm = require('node:vm');
const path = require('node:path');

const source = fs.readFileSync(path.join(__dirname, '../src/net.cpp'), 'utf8');
const page = source.slice(source.indexOf('const char UI_PAGE'));
new vm.Script(page.match(/<script>([\s\S]*?)<\/script>/)[1]);
const layout = source.slice(source.indexOf('function headerHeight('), source.indexOf('function selectMetric('));
const context = {
  S: { display: { rotation: 0 }, header: { enabled: true, title: 'PC Monitor', showTitle: true, showIp: true, logo: -1 },
    layout: { columns: 1, rowStyle: 'bar', custom: true,
      grid: { enabled: false, columns: 2, rows: 0, gap: 4, margin: 4 },
      items: [{ key: 'cpu', x: 999, y: -4, w: 999, h: 999 }] } },
  metrics: [{ key: 'cpu' }],
};
context.screenSize = () => [90, 270].includes(context.S.display.rotation) ? [240, 320] : [320, 240];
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
context.S.header.showTitle = false;
assert.deepEqual(rect(), [4, 22, 232, 30]);
context.S.header.showIp = false;
assert.deepEqual(rect(), [4, 2, 232, 30]);
context.S.header.logo = 0;
assert.deepEqual(rect(), [4, 38, 232, 30]);
context.S.header.logo = -1;
context.S.header.showTitle = true;
context.S.header.showIp = true;
context.S.header.enabled = false;
assert.deepEqual(rect(), [4, 2, 232, 30]);
context.S.layout.custom = true;
context.storeRect({ key: 'cpu', x: 8, y: 10, w: 100, h: 40 });
assert.equal(context.S.layout.items.length, 1);
assert.deepEqual(rect(), [8, 10, 100, 40]);
context.S.layout.custom = false;
context.S.layout.grid.enabled = true;
context.S.header.enabled = true;
context.S.display.rotation = 0;
context.metrics = Array.from({ length: 6 }, (_, i) => ({ key: `metric${i}` }));
assert.deepEqual(rect(), [4, 39, 154, 63]);
let second = context.rectFor(context.metrics[1], 1);
assert.deepEqual([second.x, second.y, second.w, second.h], [162, 39, 154, 63]);
context.S.layout.grid.rows = 4;
assert.equal(context.rectFor(context.metrics[0], 0).h, 46);
const snapped = { key: 'metric0', x: 150, y: 100, w: 80, h: 25 };
context.snapRect(snapped);
assert.deepEqual(snapped, { key: 'metric0', x: 162, y: 89, w: 154, h: 46 });
context.storeRect(snapped);
assert.deepEqual(rect(), [162, 89, 154, 46]);
assert.equal(context.S.layout.custom, false);
context.S.layout.custom = true;
const free = { key: 'metric0', x: 151, y: 103, w: 80, h: 25 };
context.snapRect(free);
assert.deepEqual(free, { key: 'metric0', x: 151, y: 103, w: 80, h: 25 });
context.storeRect(free);
assert.deepEqual(rect(), [151, 103, 80, 25]);
context.S.layout.custom = false;
context.S.layout.grid.enabled = false;
context.snapRect(free);
assert.deepEqual(free, { key: 'metric0', x: 151, y: 103, w: 80, h: 25 });
context.S.layout.grid.enabled = true;
context.S.layout.items = [];
for (const rotation of [0, 90]) {
  for (const enabled of [true, false]) {
    for (const columns of [1, 2, 3, 4]) {
      for (const rows of [0, 1, 10]) {
        for (const gap of [0, 4, 16]) {
          for (const margin of [0, 4, 16]) {
            context.S.display.rotation = rotation;
            context.S.header.enabled = enabled;
            Object.assign(context.S.layout.grid, { columns, rows, gap, margin });
            context.metrics = Array.from({ length: 10 }, (_, i) => ({ key: `m${i}` }));
            const [W, H] = context.screenSize();
            const rectangles = context.metrics.map(context.rectFor);
            const g = context.gridGeometry();
            const start = { x: -1000, y: -1000, w: 64, h: 20 };
            const end = { x: 1000, y: 1000, w: 64, h: 20 };
            context.snapRect(start); context.snapRect(end);
            assert.deepEqual([start.x, start.y, start.w, start.h], [margin, g.top + margin, g.w, g.h]);
            assert.deepEqual([end.x, end.y], [margin + (g.columns - 1) * (g.w + gap), g.top + margin + (g.rows - 1) * (g.h + gap)]);
            for (const p of rectangles) {
              assert.ok(p.w >= 64 && p.h >= 20);
              assert.ok(p.x >= 0 && p.y >= (enabled ? 35 : 0));
              assert.ok(p.x + p.w <= W && p.y + p.h <= H);
            }
            for (let i = 0; i < rectangles.length; i++) {
              for (let j = 0; j < i; j++) {
                const a = rectangles[i], b = rectangles[j];
                assert.ok(a.x >= b.x + b.w || b.x >= a.x + a.w || a.y >= b.y + b.h || b.y >= a.y + a.h,
                  `Grid overlap: ${JSON.stringify({ rotation, enabled, columns, rows, gap, margin, a, b })}`);
              }
            }
          }
        }
      }
    }
  }
}
for (const rotation of [0, 90, 180, 270]) {
  context.S.display.rotation = rotation;
  context.S.header.enabled = true;
  context.S.layout.custom = false;
  Object.assign(context.S.layout.grid, { enabled: true, columns: 2, rows: 3, gap: 4, margin: 4 });
  context.metrics = Array.from({ length: 4 }, (_, i) => ({ key: `swap${i}` }));
  context.S.layout.items = [];
  const before = context.metrics.map(context.rectFor);
  const positions = () => context.metrics.map((m, i) => {
    const p = context.rectFor(m, i);
    return [p.x, p.y, p.w, p.h];
  });
  const original = positions();
  before.forEach(p => context.storeRect({ ...p }));
  // Passing over another occupied cell must not move its metric.
  context.storeRect({ ...before[1], key: before[0].key });
  assert.deepEqual(positions()[1], original[1]);
  context.storeRect({ ...before[3], key: before[0].key });
  context.finishGridDrag(before, before[0].key);
  assert.deepEqual(positions(), [original[3], original[1], original[2], original[0]]);
  const swapped = context.metrics.map(context.rectFor);
  context.storeRect({ ...swapped[3], key: swapped[0].key });
  context.finishGridDrag(swapped, swapped[0].key);
  assert.deepEqual(positions(), original);
  // Moving to an empty cell leaves all other metrics untouched.
  const empty = { ...before[0], y: before[0].y + 2 * (before[0].h + 4) };
  context.storeRect(empty);
  context.finishGridDrag(before, before[0].key);
  assert.deepEqual(positions().slice(1), original.slice(1));
  assert.deepEqual(positions()[0], [empty.x, empty.y, empty.w, empty.h]);
  // Returning to the origin, and non-grid drags, do not swap anything.
  before.forEach(p => context.storeRect({ ...p }));
  context.finishGridDrag(before, before[0].key);
  assert.deepEqual(positions(), original);
  context.finishGridDrag(null, before[0].key);
  assert.deepEqual(positions(), original);
}
const cardSource = source.slice(source.indexOf('function graphUseful('), source.indexOf('function updatePreview('));
vm.runInContext(cardSource, context);
assert.equal(context.graphUseful('cpu'), true);
assert.equal(context.graphUseful('net_down'), true);
assert.equal(context.graphUseful('uptime'), false);
assert.equal(context.graphUseful('processes'), false);
assert.equal(context.cardLayout(154, 63, false, 5, true).graphH, 18);
assert.equal(context.cardLayout(154, 46, false, 5, true).graphH, 0);
assert.equal(context.cardLayout(154, 46, false, 5, true).stacked, true);
assert.equal(context.cardLayout(64, 100, true, 8, true).scale, 1);
assert.equal(context.cardLayout(154, 100, true, 5, true).scale, 2);
for (let w = 64; w <= 320; w++) {
  for (let h = 20; h <= 320; h++) {
    for (const big of [false, true]) {
      for (const useful of [false, true]) {
        const c = context.cardLayout(w, h, big, 7, useful);
        assert.ok(c.valueY >= (c.stacked ? 17 : 0));
        assert.ok(c.valueY + 16 * c.scale <= h);
        if (c.graphH) {
          assert.ok(useful && c.graphH >= 18);
          assert.ok(c.valueY + 16 * c.scale + 4 <= c.graphY);
          assert.ok(c.graphY + c.graphH <= h - 2);
          assert.equal(c.barH, 0);
        }
        if (c.barH) assert.ok(c.valueY + 16 * c.scale <= h - 3);
      }
    }
  }
}
console.log('UI JavaScript syntax, 432 grid configurations and adaptive card geometry: OK');
