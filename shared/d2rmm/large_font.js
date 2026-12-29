// ==== shared: large-font v1 ====
// The game's option Large Font Mode, made for 2560 x 1440. The SAME text in every Skorbis data mod: never edit it in a mod.js, edit
// shared/d2rmm/large_font.js and run tools/sync_shared.py.
// With the option on the game reads the layout profile _profilelv.json on top of _profilehd.json, the layout files stay the same. So a
// value that must differ becomes a name ($SkorbisLf...) that both profiles know: _profilehd.json gets the value the layout had, so the
// normal look can not change, _profilelv.json gets the large one. The controller profiles are based on the normal one and keep its values.
// Runs last in a mod.js, on the finished layouts. A layout that another Skorbis mod has done already is left as it is.
const SkorbisLargeFont = (() => {
  // ---- all numbers of the large look ----
  // The game makes its windows 1.16 times as large, at the screen edges, without side bars, on a strip of art. Ours are 206 taller: at 1.16 the
  // orbs and statues would stand in front of the gold and the page bars, and the stash with its page grid would reach into the inventory. 1.0909 is
  // the largest scale that covers nothing (tools/check_large_font.py) and 12 / 11 keeps every 11th unit on a whole pixel. The text makes up the rest.
  const WINDOW = { scale: 1.0909, top: -857, height: 1713 };
  const TEXT = 106;   // text in the scaled windows, percent: 1.0909 x 1.06 = 1.16 like the game's
  const FREE = 115;   // text in boxes that are not scaled: Status HUD, mercenary lists in the middle of the screen
  const PAGE = 108;   // Options > Extensions: not scaled, full lines
  // Below every window (not Advanced Stats, it has none in the normal look either: Skorbis) stands a base in the window's own width: the game's strip, made shorter (suite/ui-bundle/tools/gen_large_font_art.py, sprites
  // LfFoot_<width>). The UI Bundle's plugin hides the game's own strip there, it is wider than our windows (large_strip.cpp).
  // the game's text sizes (_profilehd.json)
  const SIZES = { $SmallFontSize: 22, $SmallPanelFontSize: 22, $MediumFontSize: 26, $MediumPanelFontSize: 26, $XMediumFontSize: 28, $XMediumPanelFontSize: 28,
    $MediumLargeFontSize: 32, $XMediumLargeFontSize: 34, $LargeFontSize: 38, $XLargeFontSize: 40 };
  const ENOUGH = 32;   // the game's own large size for normal text: nothing of ours grows above it, larger text (titles) stays

  const LAYOUTS = 'global\\ui\\layouts\\', MARK = '$SkorbisLf';
  const keys = {};
  const PROFILES = ['_profilehd.json', '_profilelv.json'];
  // without both profile files the names would mean nothing: then every layout stays as it is
  const ready = PROFILES.every((file) => {
    try { return D2RMM.readTxt(LAYOUTS + file).indexOf('{') >= 0; } catch (e) { console.log('Large Font Mode: ' + file + ' can not be read, its large look is left out.'); return false; }
  });
  const key = (name, normal, large) => { if (!ready) return normal; keys['SkorbisLf' + name] = [normal, large]; return MARK + name; };
  const grow = (size, percent) => Math.min(Math.floor((size * percent + 50) / 100), Math.max(size, ENOUGH));   // = SkLargeFont::Pt in the plugins
  const sizeKey = (value, percent) => {
    const size = typeof value === 'number' ? value : SIZES[value];
    if (!size || size >= ENOUGH) return value;
    return key((typeof value === 'number' ? 'Text' + value : value.slice(1).replace('FontSize', '')) + (percent === TEXT ? '' : 'At' + percent), value, grow(size, percent));
  };
  const each = (node, fn) => { (node.children || []).forEach((c) => { if (c) { fn(c); each(c, fn); } }); };
  // every text size in a widget, tooltips not (the game has its own large ones)
  const sizes = (fields, percent, value) => Object.keys(fields || {}).forEach((f) => {
    const v = fields[f];
    if (f === 'pointSize') { if (!value || v === value) fields[f] = sizeKey(v, percent); }
    else if (v && typeof v === 'object' && !Array.isArray(v) && !/tooltip/i.test(f)) sizes(v, percent, value);
  });

  // only = widget names to change (all), at = [[names, percent]] for a tight place, percent for the rest, size = change only this size
  function text(L, { only, at, percent, size } = {}) {
    each(L, (w) => {
      const name = w.name || '';
      if (!w.fields || (only && !only.test(name))) return;
      const own = (at || []).find(([re]) => re.test(name));
      sizes(w.fields, own ? own[1] : percent || TEXT, size);
    });
  }
  // the window at the screen edge; the side bar piece (outside the screen there) becomes the art below the window
  // (folder = the art folder of the bundle that builds the window, base = how wide the base is if the window is wider than its picture)
  function place(L, name, side, folder, base) {
    const r = L.fields && L.fields.rect;
    if (!r || typeof r !== 'object' || r.y !== WINDOW.top || typeof r.width !== 'number') return typeof r === 'string' && r.indexOf(MARK) === 0;
    const width = r.width;
    L.fields.rect = key('Rect' + name, r, Object.assign({}, r, { scale: WINDOW.scale, x: side === 'left' ? 0 : -Math.round(width * WINDOW.scale) }));
    const piece = (L.children || []).find((c) => c && c.fields && c.type === 'ImageWidget' && /SideBarTopL?$|^Sk[av]Side$/.test(c.name || ''));
    if (piece) {
      piece.fields.rect = key('FootRect' + name, piece.fields.rect, { x: 0, y: WINDOW.height });
      piece.fields.filename = key('Foot' + name, piece.fields.filename, folder + '\\LfFoot_' + (base || width));
    }
    return true;
  }
  // the sprite for place(), from the bundle's own art folder
  function art(folder, widths) {
    if (ready) widths.forEach((w) => ['.sprite', '.lowend.sprite'].forEach((end) => D2RMM.copyFile(folder + 'lffoot_' + w + end, folder + 'lffoot_' + w + end, true)));
  }
  // rect of one widget: values that differ in the large look
  function rect(w, name, large) {
    if (w && w.fields && w.fields.rect && typeof w.fields.rect === 'object') w.fields.rect = key(name, w.fields.rect, Object.assign({}, w.fields.rect, large));
  }
  // number fields of one widget
  function fields(w, name, large) {
    if (w && w.fields) Object.keys(large).forEach((f) => { if (typeof w.fields[f] === 'number') w.fields[f] = key(name + f, w.fields[f], large[f]); });
  }
  // change one layout file; not there or not readable = nothing to do
  function edit(file, fn) {
    if (!ready) return;
    let L;
    try { L = D2RMM.readJson(LAYOUTS + file); } catch (e) { return; }
    if (!L) return;
    const before = JSON.stringify(L);
    fn(L);
    if (JSON.stringify(L) !== before) D2RMM.writeJson(LAYOUTS + file, L);
  }
  // the names go into both profiles as TEXT: the game's file has a field twice in one object, reading and writing it as JSON would lose one
  function finish() {
    if (!ready) return;
    key('TextPercent', { pointSize: 100 }, { pointSize: TEXT });   // the plugins read these styles: the relation to TextBase = how much larger our text is
    key('FreePercent', { pointSize: 100 }, { pointSize: FREE });
    key('PagePercent', { pointSize: 100 }, { pointSize: PAGE });
    key('TextBase', { pointSize: 100 }, { pointSize: 100 });
    PROFILES.forEach((file, i) => {
      const text = D2RMM.readTxt(LAYOUTS + file);
      const at = text.indexOf('{') + 1;
      const add = Object.keys(keys).filter((k) => text.indexOf('"' + k + '"') < 0).map((k) => '\n    "' + k + '": ' + JSON.stringify(keys[k][i]) + ',').join('');
      if (at > 0 && add) D2RMM.writeTxt(LAYOUTS + file, text.slice(0, at) + add + text.slice(at));
    });
  }
  return { WINDOW, FREE, PAGE, key, text, place, art, rect, fields, edit, finish, each };
})();
// ==== end shared ====
