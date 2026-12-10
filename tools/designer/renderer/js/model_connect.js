// Project model (part of `M`, loaded after model_problems.js): how the parts of a project are connected (#491,
// stage 1) - as `hml_runtime --check` says it (src/check_connect.cpp), in the same words, as advice: the project runs
// as it is written.
//   1. a button that does nothing when it is pressed
//   2. a tag that is shown, or used by an alarm, and that nothing gives a value
//   3. a tag that is written and used nowhere
//   4. a screen that nothing opens
// A script cannot be read: a tag or a screen named anywhere in the code of a script counts as used and as written, and
// a script that builds a name (tag["m" .. i], goto_screen("page" .. n)) covers every name that holds its quoted parts
// (no advice that may be wrong; a miss is better). The code of a script file is what the host read when the project
// was opened (M.st.scriptFiles).
'use strict';

Object.assign(M, {
  // Does the widget write the tag of this binding ('' = "bind": "tag")? As the runtime decides it (ui_binding.cpp:
  // parse_bindings; src/check_screens.cpp bind_writes).
  bindWrites(w, kind, spec) {
    if (spec && typeof spec === 'object' && !Array.isArray(spec) && typeof spec.two_way === 'boolean') return spec.two_way;
    const t = typeof w.type === 'string' ? w.type : '', display = ['numeric_display', 'text_display', 'password_display'].includes(t);
    const entered = t === 'textarea' || (display && (typeof w.input === 'boolean' ? w.input : t === 'password_display'));
    const turned = ['slider', 'arc', 'dropdown', 'roller', 'datetime_input'].includes(t);
    const pressed = t === 'switch' || t === 'checkbox' || (t === 'button' && w.checkable === true);
    if (!kind) return entered || turned || pressed;
    if (kind === 'text') return entered;
    if (kind === 'value') return entered || turned;
    return (kind === 'checked' || kind === 'on') && pressed;
  },

  // A name a script builds: tag["m" .. i .. "_state"], goto_screen("page" .. n). -> { pieces: the texts in quotes of
  // such expressions, any: an expression without one (tag[name]) - any name may be meant }. A plain tag["x"] is left
  // alone: the name itself is in the code. (src/check_connect.cpp built_names)
  builtNames(code, open, close) {
    const pieces = new Set();
    let any = false;
    for (let a = code.indexOf(open); a >= 0; a = code.indexOf(open, a + 1)) {
      if (a > 0 && /[A-Za-z0-9_.:]/.test(code[a - 1])) continue;
      let depth = 0, expr = '';
      for (let i = a + open.length; i < code.length; i++) {
        const ch = code[i];
        if (ch === '"' || ch === "'") {
          const e = code.indexOf(ch, i + 1);
          if (e < 0) break;
          expr += code.slice(i, e + 1);
          i = e;
          continue;
        }
        if (ch === '(' || ch === '[') depth++;
        else if (ch === ')' || ch === ']') { if (depth === 0) break; depth--; }
        else if (ch === '\n' || (ch === ',' && close === ')' && depth === 0)) break;
        expr += ch;
      }
      expr = expr.replace(/^[ \t]+|[ \t]+$/g, '');
      if (!expr) continue;
      const q = expr[0];
      if ((q === '"' || q === "'") && expr.length >= 2 && expr[expr.length - 1] === q && expr.indexOf(q, 1) === expr.length - 1) continue;
      let found = false;
      for (let s = 0; s < expr.length; s++) {
        if (expr[s] !== '"' && expr[s] !== "'") continue;
        const t = expr.indexOf(expr[s], s + 1);
        if (t < 0) break;
        if (t > s + 1) { pieces.add(expr.slice(s + 1, t)); found = true; }
        s = t;
      }
      if (!found) any = true;
    }
    return { pieces, any };
  },

  // -> [{ advice: true, text, screen, path } | { advice: true, text, view: 'tags', index } | { advice: true, text, screen, path: [] }]
  connectionFindings() {
    const st = this.st, p = st.project;
    if (!p) return [];
    const out = [];
    const GET = 1, PUT = 2, USE = 4, NEED = 8;
    const tagList = Array.isArray(p.tags) ? p.tags : [];
    const tagName = t => typeof t === 'string' ? t : t && typeof t === 'object' && typeof t.name === 'string' ? t.name : '';
    const tags = new Set(tagList.map(tagName).filter(Boolean));
    const role = new Map(), refs = new Set();
    let code = '';
    const mark = (t, f) => { if (typeof t === 'string' && tags.has(t)) role.set(t, (role.get(t) || 0) | f); };
    const isObj = v => v && typeof v === 'object' && !Array.isArray(v);
    const lower = s => String(s).toLowerCase();
    const hasAction = v => isObj(v) ? typeof v.action === 'string' && v.action !== '' : Array.isArray(v) ? v.some(hasAction) : false;

    // every text of an action list (or of anything else): what the actions write is PUT, the rest is only known to be there
    const generic = (j, f, keys) => {
      if (typeof j === 'string') { mark(j, f); return; }
      if (Array.isArray(j)) { for (const x of j) generic(x, f, keys); return; }
      if (!isObj(j)) return;
      if (typeof j.action === 'string') {
        const name = lower(j.action);
        if (['set', 'toggle', 'inc', 'dec'].includes(name)) { mark(j.tag === undefined ? '' : j.tag, PUT | GET); return; }
        if (name === 'popup') { if (isObj(j.set)) for (const k of Object.keys(j.set)) mark(k, PUT | GET); return; }
        if (name !== 'script' && name !== 'call') return;
      }
      for (const [k, v] of Object.entries(j)) {
        if (k === 'code' || k === 'name' || k === 'title') continue;
        if (keys) mark(k, f);
        generic(v, f, keys);
      }
    };
    // the tags a binding or an animation reads: { "tag": "x" } and the conditions { "gt": { "tag": "y" } }
    const shownAny = (j, strings) => {
      if (typeof j === 'string') { if (strings) mark(j, USE | NEED); return; }
      if (Array.isArray(j)) { for (const x of j) shownAny(x, strings); return; }
      if (!isObj(j)) return;
      for (const [k, v] of Object.entries(j)) {
        if (typeof v === 'string') { if (['tag', 'x_tag', 'y_tag', 'when'].includes(k)) mark(v, USE | NEED); }
        else shownAny(v, false);
      }
    };
    const bindRoles = (w, b) => {
      if (typeof b === 'string') { mark(b, USE | NEED | (this.bindWrites(w, '', b) ? PUT | GET : 0)); return; }
      if (!isObj(b)) return;
      for (const [kind, spec] of Object.entries(b)) {
        const put = this.bindWrites(w, kind, spec) ? PUT | GET : 0;
        if (typeof spec === 'string') { mark(spec, USE | NEED | put); continue; }
        if (!isObj(spec)) continue;
        for (const [k, v] of Object.entries(spec)) {
          if (k === 'tag') mark(v, USE | NEED | put);
          else if (isObj(v)) shownAny(v, false);
        }
      }
    };
    const who = w => { const n = typeof w.name === 'string' && w.name ? w.name : typeof w.text === 'string' ? w.text : ''; return n ? ' "' + n + '"' : ''; };
    const presses = ['on_click', 'on_press', 'on_release', 'on_long_press', 'on_long_press_repeat'];
    const widget = (w, si, path, emit, screen) => {
      if (!isObj(w)) return;
      const type = screen ? '' : typeof w.type === 'string' ? w.type : '';
      let press = false, acts = false;
      for (const [k, v] of Object.entries(w)) {
        if (k === 'children') { if (Array.isArray(v)) v.forEach((c, i) => widget(c, si, path.concat(i), emit, false)); }
        else if (k.startsWith('on_')) {
          generic(v, GET | USE, false);
          if (presses.includes(k)) press = true;
          if (hasAction(v)) acts = true;
        }
        else if (k === 'bind') bindRoles(w, v);
        else if (k === 'animate') shownAny(v, false);
        else if (k === 'tag' || k === 'x_tag' || k === 'y_tag') mark(v, USE | NEED);
        else if (k === 'tags' || k === 'series' || k === 'held_feedback') shownAny(v, true);
        else if (k === 'rows' || k === 'columns' || k === 'cells') shownAny(v, false);
        else if (k === 'filter_tag' || k === 'clear_tag') mark(v, GET | USE);
      }
      if (!emit || screen || !type || acts) return;
      if (type === 'button') { if (w.checkable === true && w.bind !== undefined) return; }     // (a checked, bound button writes its tag)
      else if (!press || w.bind !== undefined) return;
      const what = type === 'button' ? 'give it an action (on_click), or make it a label' : 'give it an action, or take its empty on_click out';
      out.push({ advice: true, text: type + who(w) + ': pressing it does nothing - ' + what, screen: si, path });
    };
    const collectCode = j => {
      if (Array.isArray(j)) { for (const x of j) collectCode(x); return; }
      if (!isObj(j)) return;
      for (const [k, v] of Object.entries(j)) {
        if (k === 'code') {
          if (typeof v === 'string') code += v + '\n';
          else if (Array.isArray(v)) for (const l of v) if (typeof l === 'string') code += l + '\n';
        }
        else collectCode(v);
      }
    };
    const collectRefs = j => {
      if (typeof j === 'string') { refs.add(j); return; }
      if (Array.isArray(j)) { for (const x of j) collectRefs(x); return; }
      if (!isObj(j)) return;
      for (const [k, v] of Object.entries(j)) if (k !== 'name' && k !== 'text' && k !== 'title') collectRefs(v);
    };
    // "${name}" of a template: the text the instance gives
    const substitute = (j, args) => {
      if (typeof j === 'string') return j.replace(/\$\{([^}]*)\}/g, (m, n) => Object.prototype.hasOwnProperty.call(args, n) ? args[n] : m);
      if (Array.isArray(j)) return j.map(x => substitute(x, args));
      if (isObj(j)) { const o = {}; for (const [k, v] of Object.entries(j)) o[k] = substitute(v, args); return o; }
      return j;
    };

    collectCode(Object.fromEntries(Object.entries(p).filter(([k]) => k !== 'screens')));
    for (const s of st.screens) collectCode(s.data);
    const files = st.scriptFiles || {};
    for (const s of Array.isArray(p.scripts) ? p.scripts : []) if (isObj(s) && typeof s.file === 'string' && typeof files[s.file] === 'string') code += files[s.file] + '\n';

    // ---- the sections of project.json
    for (const [key, v] of Object.entries(p)) {
      if (['tags', 'texts', 'languages', 'screens'].includes(key) || !key || key[0] === '_') continue;
      collectRefs(v);
      if (key === 'drivers' && Array.isArray(v)) {
        for (const d of v) {
          if (!isObj(d)) continue;
          for (const [dk, dv] of Object.entries(d)) {
            if (dk === 'publish') { generic(dv, USE, false); continue; }
            if (dk === 'map' && Array.isArray(dv)) { for (const row of dv) generic(row, isObj(row) && lower(typeof row.access === 'string' ? row.access : '') === 'wo' ? USE : GET | USE, false); continue; }
            generic(dv, GET | USE, false);
          }
        }
      }
      else if (key === 'simulation' && isObj(v)) {
        if (Array.isArray(v.items)) for (const row of v.items) {
          if (!isObj(row)) continue;
          mark(row.tag, GET | USE); mark(row.target, USE); mark(row.when, USE);
        }
      }
      else if (key === 'alarms' && isObj(v)) {
        if (Array.isArray(v.items)) for (const a of v.items) {
          if (!isObj(a)) continue;
          mark(a.tag, USE | NEED); mark(a.value_tag, USE | NEED);
          for (const av of Object.values(a)) if (av && typeof av === 'object') generic(av, GET | USE, false);
        }
        for (const [ak, av] of Object.entries(v)) if (ak !== 'items' && av && typeof av === 'object') generic(av, GET | USE, false);
      }
      else if (key === 'transfers' && Array.isArray(v)) {
        for (const t of v) { if (!isObj(t)) continue; mark(t.from, USE); mark(t.to, GET | USE); }
      }
      else generic(v, GET | USE, true);
    }
    // a data log group without "tags" records every tag
    let logAll = false;
    const groups = isObj(p.data_log) && Array.isArray(p.data_log.groups) ? p.data_log.groups : [];
    for (const g of groups) {
      const list = isObj(g) && Array.isArray(g.tags) ? g.tags.filter(t => typeof t === 'string') : [];
      if (!list.length) logAll = true;
      for (const t of list) mark(t, USE);
    }

    // ---- the screens: their widgets, and what a template builds into them
    const byName = new Map();
    for (const s of st.screens) if (isObj(s.data) && !byName.has(s.data.name)) byName.set(s.data.name, s.data);
    st.screens.forEach((s, si) => {
      if (!isObj(s.data)) return;
      const name = typeof s.data.name === 'string' ? s.data.name : '';
      widget(s.data, si, [], true, true);
      collectRefs(s.data);
      const args = { screen: name };
      if (isObj(s.data.template_args))
        for (const [k, v] of Object.entries(s.data.template_args)) args[k] = typeof v === 'string' ? v : typeof v === 'boolean' ? String(v) : JSON.stringify(v);
      const seen = new Set([name]);
      for (let next = typeof s.data.template === 'string' ? s.data.template : ''; next && seen.size <= 8;) {
        const t = byName.get(next);
        if (!t || seen.has(next) || t.popup === true) break;
        seen.add(next);
        if (Array.isArray(t.children)) widget({ children: substitute(t.children, args) }, si, [], false, true);
        next = typeof t.template === 'string' ? t.template : '';
      }
    });

    // ---- the names a script builds
    const builtTags = this.builtNames(code, 'tag[', ']'), builtScreens = this.builtNames(code, 'goto_screen(', ')');
    const hasPiece = (n, pieces) => [...pieces].some(x => n.includes(x));

    // ---- the tags
    const said = new Set();
    if (!builtTags.any) tagList.forEach((def, index) => {
      const t = tagName(def);
      if (!t || said.has(t)) return;
      said.add(t);
      let r = role.get(t) || 0;
      if (code && code.includes(t)) r |= GET | PUT | USE;
      if (hasPiece(t, builtTags.pieces)) r |= GET | PUT | USE;
      // a starting value that is not nothing (0, "", false): a fixed value, such as a set point or a limit
      if (isObj(def) && def.init !== undefined && def.init !== null && def.init !== 0 && def.init !== '' && def.init !== false) r |= GET;
      if (logAll) r |= USE;
      if ((r & NEED) && !(r & (GET | PUT)))
        out.push({ advice: true, view: 'tags', index, text: 'tag "' + t + '": it is shown (or used by an alarm), but nothing gives it a value - map it to a PLC address, add it to "simulation", '
          + 'or write it from an action, a script or a transfer' });
      else if ((r & PUT) && !(r & (USE | NEED)))
        out.push({ advice: true, view: 'tags', index, text: 'tag "' + t + '": it is written, but nothing uses it - show it, use it in an alarm or a data log, map it to a PLC address, '
          + 'or delete it' });
    });

    // ---- the screens that nothing opens
    let start = typeof p.start_screen === 'string' ? p.start_screen : '';
    if (!start) { const first = st.screens.find(s => isObj(s.data)); if (first) start = typeof first.data.name === 'string' ? first.data.name : ''; }
    if (!builtScreens.any) st.screens.forEach((s, si) => {
      if (!isObj(s.data)) return;
      const name = typeof s.data.name === 'string' ? s.data.name : '';
      if (!name || name === start || name.startsWith('__') || refs.has(name) || (code && code.includes(name)) || hasPiece(name, builtScreens.pieces)) return;
      out.push({ advice: true, screen: si, path: [], text: 'screen "' + name + '": nothing opens it - make it the start screen, or open it with a goto or popup action '
        + '(or from a script), or delete it' });
    });
    return out;
  },
});
