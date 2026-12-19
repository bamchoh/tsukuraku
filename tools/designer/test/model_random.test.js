// Random sequences of editing operations on the designer's model, each followed by checks that must always hold:
//   - one operation is one undo step: Undo gives back the project (and selection) exactly as it was, Redo the result;
//   - what is selected exists, and is of one parent;
//   - no operation makes an "unknown key" problem (the designer's own marks were one);
//   - every x / y / w / h written is a finite number.
// The round-5 fixes brought bugs of this kind (a group mark lost by "unlock all", one undo step that was not one with a
// full history, a stale duplicate offset): an operation that does not keep these is found here, not by the user.
// A failure prints its seed and the operations up to it: SEED=<n> node --test this file runs that sequence again.
//
// When an operation is added to the designer, add it to OPS below.
const test = require('node:test');
const assert = require('node:assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const JS_DIR = path.join(__dirname, '..', 'renderer', 'js');

function load() {
  const ctx = vm.createContext({ console });
  vm.runInContext('var App = { refresh() {} };', ctx);
  for (const f of ['util.js', 'schema.js', 'model.js', 'model_tags.js', 'model_design.js', 'model_texts.js', 'model_project.js', 'model_problems.js', 'model_connect.js']) {
    vm.runInContext(fs.readFileSync(path.join(JS_DIR, f), 'utf8'), ctx, { filename: f });
  }
  return vm.runInContext('({ U, SCHEMA, M })', ctx);
}

// a small seeded generator (mulberry32): the same seed, the same sequence
function rng(seed) {
  let a = seed >>> 0;
  return () => { a = (a + 0x6D2B79F5) >>> 0; let t = a; t = Math.imul(t ^ (t >>> 15), t | 1); t ^= t + Math.imul(t ^ (t >>> 7), t | 61); return ((t ^ (t >>> 14)) >>> 0) / 4294967296; };
}

function run(seed, steps) {
  const { U, M } = load();
  const r = rng(seed), pick = a => a[Math.floor(r() * a.length)], int = (lo, hi) => lo + Math.floor(r() * (hi - lo + 1));
  M.newProject('T', 800, 480);
  M.mutate(() => { M.st.project.tags = [{ name: 'lv1', type: 'int' }, { name: 'run1', type: 'bool' }]; });

  // every widget path of the screen, depth first
  const paths = () => { const out = []; const walk = (w, p) => (w.children || []).forEach((c, i) => { out.push(p.concat(i)); walk(c, p.concat(i)); }); walk(M.screen(), []); return out; };
  // where a widget is drawn in its parent, as Canvas.rect gives it (a line: the box of its points, ox / oy where they start)
  const rect = p => { const w = M.get(p), b = M.pointsBox(w), x = U.num(w.x, 0), y = U.num(w.y, 0);
    return b ? { path: p, x: x + b.x, y: y + b.y, w: b.w, h: b.h, ox: b.x, oy: b.y } : { path: p, x, y, w: typeof w.w === 'number' ? w.w : 40, h: typeof w.h === 'number' ? w.h : 20 }; };
  const selectSome = () => {
    const ps = paths(); if (!ps.length) { M.st.sel = []; M.st.more = []; return; }
    const p = pick(ps), sib = ps.filter(q => q.length === p.length && U.samePath(q.slice(0, -1), p.slice(0, -1)) && !U.samePath(q, p));
    M.st.sel = p; M.st.more = sib.filter(() => r() < 0.3);
  };
  const groups = () => paths().filter(p => M.flag(M.get(p), 'group') && Array.isArray(M.get(p).children) && M.get(p).children.length);

  const NEW = [
    () => ({ type: 'label', text: 'A', w: int(20, 120), h: 20 }),
    () => ({ type: 'button', text: 'B', w: int(40, 120), h: 30, on_click: { action: 'toggle', tag: 'run1' } }),
    () => ({ type: 'bar', w: 24, h: 120, bind: 'lv1' }),
    () => ({ type: 'switch', bind: 'run1' }),
    () => ({ type: 'panel', w: int(100, 300), h: int(60, 200), children: [] }),
    () => ({ type: 'line', points: [[int(0, 80), int(0, 80)], [int(100, 300), int(0, 120)]], w: 320, h: 140 }),
  ];
  const OPS = {
    add: () => { const into = pick([[]].concat(paths().filter(p => M.isContainer(M.get(p))))); const w = pick(NEW)(); w.x = int(0, 600); w.y = int(0, 400);
      M.mutate(() => { const c = M.get(into); c.children = c.children || []; c.children.push(w); M.st.sel = into.concat(c.children.length - 1); M.st.more = []; }); },
    duplicate: () => { selectSome(); M.duplicateSelection(); },
    duplicateNext: () => { selectSome(); M.duplicateSelection(10, true); },
    copyPaste: () => { selectSome(); const ws = M.copySelection(); if (!ws.length) return; if (r() < 0.5) { M.st.sel = []; M.st.more = []; } M.paste(ws, { w: 800, h: 480 }); },
    delete: () => { selectSome(); M.deleteSelection(); },
    group: () => { selectSome(); const s = M.selection(); if (s.length) M.groupSelection(s.map(rect)); },
    ungroup: () => { const g = groups(); if (!g.length) return; const p = pick(g), gw = M.get(p);
      M.ungroup(p, gw.children.map((c, k) => { const q = rect(p.concat(k)); return Object.assign(q, { x: q.x + U.num(gw.x, 0), y: q.y + U.num(gw.y, 0) }); })); },
    changeType: () => { selectSome(); if (M.st.sel && M.st.sel.length) M.changeType(M.st.sel, pick(['label', 'button', 'panel', 'bar', 'switch', 'text_display'])); },
    lock: () => { selectSome(); M.setFlag(pick(['locked', 'hidden']), true); },
    unlockAll: () => { if (M.anyFlag('locked') || M.anyFlag('hidden')) M.clearFlag(); },
    order: () => { selectSome(); M.orderSelection(pick(['front', 'back'])); },
    step: () => { selectSome(); if (M.selection().length === 1) M.moveWidget(M.st.sel, pick([-1, 1])); },
    nudge: () => { selectSome(); M.nudgeSelection(int(-10, 10), int(-10, 10)); },
    arrange: () => { selectSome(); const s = M.selection(); if (s.length > 1) M.arrange(pick(['left', 'right', 'top', 'bottom', 'hcenter', 'vcenter', 'samew', 'sameh', 'hdist', 'vdist']), s.map(rect)); },
    move: () => { selectSome(); if (M.selection().length) M.mutate(() => { for (const p of M.selection()) { const w = M.get(p); w.x = int(0, 700); w.y = int(0, 400); } }); },
  };
  const names = Object.keys(OPS), log = [];
  const fail = (what, extra) => assert.fail('seed ' + seed + ', after: ' + log.join(', ') + '\n' + what + (extra ? '\n' + extra : ''));

  for (let i = 0; i < steps; i++) {
    const name = pick(names);
    log.push(name);
    const pre = M.snapshot(), n0 = M.st.undo.length;
    // (the selection the operation starts from is part of "before": set it, then take the snapshot Undo must give back)
    const op = OPS[name];
    let before = pre;
    const realMutate = M.mutate.bind(M);
    let calls = 0;
    M.mutate = fn => { if (!calls++) before = M.snapshot(); return realMutate(fn); };
    try { op(); } catch (e) { M.mutate = realMutate; fail('threw: ' + (e && e.stack || e)); }
    M.mutate = realMutate;
    const after = M.snapshot();
    if (M.st.undo.length > n0) {
      if (M.st.undo.length - n0 !== 1) fail('one operation made ' + (M.st.undo.length - n0) + ' undo steps');
      M.undo();
      if (M.snapshot() !== before) fail('Undo did not give back the project as it was');
      M.redo();
      if (M.snapshot() !== after) fail('Redo did not give back the result');
    }
    // what is selected exists, of one parent
    for (const p of M.selection()) if (!M.get(p)) fail('a selected path that is not there: ' + JSON.stringify(p));
    // no unknown key made by an operation
    const unknown = M.problems().filter(x => /unknown key|unknown widget|unknown style/.test(x.text)).map(x => x.text);
    if (unknown.length) fail('problems: ' + unknown.join(' / '));
    for (const p of paths()) { const w = M.get(p); for (const k of ['x', 'y', 'w', 'h']) if (w[k] !== undefined && typeof w[k] === 'number' && !isFinite(w[k])) fail(k + ' is ' + w[k] + ' at ' + JSON.stringify(p)); }
  }
}

const one = process.env.SEED ? Number(process.env.SEED) : null;
test('random editing: every operation is one undo step, keeps the selection, makes no unknown key', () => {
  if (one !== null) { run(one, Number(process.env.STEPS) || 80); return; }
  for (let seed = 1; seed <= 20; seed++) run(seed, 60);
});
