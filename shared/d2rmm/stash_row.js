// ==== shared: stash-row v1 ====
// With a controller: the row Stash / Armory / Vault in the title bar over the stash, and the frame for the windows Armory and Vault when they were opened from there.
// Parts of the game's own frame (controlleroverlayhd.json), all far outside the screen until a plugin moves them in (shared/plugin/pad_row.h, numbers = there).
// The SAME text in the data mods of the QoL and the Safeguards Bundle, the second one finds it done: never edit it in a mod.js, edit shared/d2rmm/stash_row.js and
// run tools/sync_shared.py.
function skorbisStashRow() {
  const path = 'global\\ui\\layouts\\controller\\controlleroverlayhd.json';
  const find = (w, name) => { for (const c of (w && w.children) || []) { if (c.name === name) return c; const f = find(c, name); if (f) return f; } return null; };
  try {
    const L = D2RMM.readJson(path), anchor = find(L, 'Anchor'), back = find(L, 'Background');
    if (!anchor || !back || !back.fields || !back.fields.filename || find(L, 'SkrRow')) return;
    const frame = typeof L.fields.dualPanelBackgroundFrame === 'number' ? L.fields.dualPanelBackgroundFrame : 1;
    back.children = (back.children || []).concat([{ type: 'ImageWidget', name: 'SkrPlate', fields: { rect: { x: -6000, y: 0 }, filename: back.fields.filename, frame: frame } }]);
    const text = (name, width, t, fontColor) => ({ type: 'TextBoxWidget', name: name, fields: { rect: { x: -6000, y: 3, width: width, height: 90 }, text: t,
      style: { pointSize: '$MediumLargeFontSize', fontColor: fontColor, spacing: '$ReducedSpacing', alignment: { h: 'center', v: 'center' }, dropShadow: '$DefaultDropShadow', options: { lineWrap: false } } } });
    const tab = (name, n) => ({ type: 'ImageWidget', name: name, fields: { rect: { x: -6000, y: 12 }, filename: 'Controller/Panel/Controller_Top_Tab_7Tabs', frame: n } });
    const names = [['S', '@stash'], ['A', 'Armory'], ['V', 'Vault']];
    anchor.children.push({ type: 'Widget', name: 'SkrRow', fields: { rect: { x: -6000, y: 0, width: 2880, height: 103 } }, children: [
      ...names.map(([n]) => tab('SkrTab' + n, 0)), tab('SkrTabOn', 1),
      ...names.map(([n, t]) => text('SkrDim' + n, 390, t, '$FontColorLightGray')), ...names.map(([n, t]) => text('SkrLit' + n, 390, t, '$FontColorVeryLightGray')),
      text('SkrView', 80, '', '$FontColorWhite'), text('SkrRightI', 1305, '@strpanel4', '$FontColorVeryLightGray'), text('SkrRightP', 1305, 'Pages', '$FontColorVeryLightGray')] });
    D2RMM.writeJson(path, L);
  } catch (e) { console.warn('The row Stash / Armory / Vault for a controller is not there: ' + e); }
}
// ==== end shared ====
