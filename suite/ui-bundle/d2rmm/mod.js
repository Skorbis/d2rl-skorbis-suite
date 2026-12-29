// Skorbis UI Bundle - data part (D2RMM mod).
// Every feature EDITS the game files it needs (read -> change -> write), so it also works on top of other D2RMM mods.
// Each feature has its own on/off option in mod.json.

// The plugin: in the release its DLL is in this mod's folder (d2rloader\plugins), so one folder is the whole bundle. D2RMM installs it
// with the mod. No such folder here (a build from source, the DLL is on D2RMM's Plugins tab) = nothing is copied.
D2RMM.copyFile('d2rloader\\plugins', '..\\..\\d2rloader\\plugins', true);

// Top-level child of a layout by name (first match).
function findChild(layout, name) {
  return (layout.children || []).find((c) => c && c.name === name);
}

// Art: copy our sprite (+ its .lowend) from the mod folder into the output mod (made by tools/gen_extensions_art.py).
const ART = 'hd\\global\\ui\\panel\\skorbis\\';
function copyArt(name) {
  D2RMM.copyFile(ART + name + '.sprite', ART + name + '.sprite', true);
  D2RMM.copyFile(ART + name + '.lowend.sprite', ART + name + '.lowend.sprite', true);
}

// the red lines, rows and arrow the plugin colours for a search colour of one's own (tools/gen_note_letters.py)
function copyOwnLines() { [4, 8, 16, 32, 64, 128, 256, 512].map((w) => 'sl_ln_' + w).concat(['sl_row_256', 'sl_row_512']).forEach(copyArt); }

// Move a widget down by dy (only when its rect is a plain {x, y} object, not a $variable).
function shiftY(widget, dy) {
  const r = widget && widget.fields && widget.fields.rect;
  if (r && typeof r === 'object' && typeof r.y === 'number') r.y += dy;
}

function setRect(widget, rect) {
  if (widget && widget.fields) widget.fields.rect = rect;
}

// Widget below the layout by a path of names ("a/b/c").
function findPath(layout, path) {
  let node = layout;
  for (const part of path.split('/')) {
    node = (node.children || []).find((c) => c && (c.name || '') === part);
    if (!node) return null;
  }
  return node;
}

// Text keys in the same style as the layout we edit (D2RLoader namespace "@d2r:" or plain "@").
function keyPrefix(text) {
  return typeof text === 'string' && text.indexOf('@d2r:') === 0 ? '@d2r:' : '@';
}

// Strings: features register their keys; flushStrings() writes them once at the end (ui.json + our own strings file).
const LANGS = ['enUS', 'zhTW', 'deDE', 'esES', 'frFR', 'itIT', 'koKR', 'plPL', 'esMX', 'jaJP', 'ptBR', 'ruRU', 'zhCN'];
const STRINGS = {};
function addStrings(entries) {
  Object.assign(STRINGS, entries);
}
function flushStrings() {
  const keys = Object.keys(STRINGS);
  if (keys.length === 0) return;
  const uiPath = 'local\\lng\\strings\\ui.json';
  const ui = D2RMM.readJson(uiPath);
  const own = [];
  keys.forEach((key) => {
    const existing = ui.find((r) => r.Key === key);
    const row = existing || { id: D2RMM.getNextStringID(), Key: key };
    LANGS.forEach((lang) => { row[lang] = STRINGS[key]; });
    if (!existing) ui.push(row);
    own.push(Object.assign({}, row));
  });
  D2RMM.writeJson(uiPath, ui);
  D2RMM.writeJson('local\\lng\\strings\\skorbis-ui-bundle.json', own);
}

// ---------------------------------------------------------------------------------------
// Windows and grids. The left windows (Character, Mercenary, Stash, Cube) and the Inventory are 1713 high instead of 1507,
// growing upward (bottom edge unchanged). Art: tools/copy_window_art.py.
// SAVE NOTE (grids): items outside the vanilla grid only exist while the option is on.
// ---------------------------------------------------------------------------------------
const TALL_DY = 206;
const SIDEBAR_TOP = { type: 'ImageWidget', name: 'SkorbisSideBarTopL',
  fields: { rect: { x: -236, y: 0 }, filename: 'PANEL\\Skorbis\\Stash_SideBarTop' } };

// Left window frame: rect, click catcher, background, hinge + the side bar top piece above the hinge.
function tallLeftFrame(L, width, background, catcherName) {
  L.fields.rect = { x: 236, y: -857, width: width, height: 1713 };
  L.children.forEach((c) => {
    if (c.type === 'ClickCatcherWidget' && (catcherName ? c.name === catcherName : !c.name)) {
      c.fields.rect = { x: 0, y: 0, width: width, height: 1713 };
    }
  });
  const bg = findChild(L, catcherName ? 'background' : 'Background');
  if (bg) bg.fields.filename = background;
  const hinge = findChild(L, 'LeftHinge');
  setRect(hinge, { x: -236, y: 836 });
  L.children.splice(hinge ? L.children.indexOf(hinge) + 1 : 2, 0, JSON.parse(JSON.stringify(SIDEBAR_TOP)));
}

// Title (game look) with a description tooltip. The values come with Stat Tooltips.
function fieldTitle(name, text, tooltip, x, y) {
  return { type: 'TextBoxWidget', name: name,
    fields: { rect: { x: x, y: y, width: 319, height: 58 }, text: text,
      style: { fontColor: '$FontColorWhite', fontFace: 'Formal', pointSize: '$SmallPanelFontSize', spacing: '$ReducedSpacing',
        alignment: { h: 'center', v: 'center' } } },
    children: [{ type: 'FocusableWidget', name: 'Tooltip', fields: { fitToParent: true, tooltipString: tooltip,
      tooltipStyle: { fontStyle: { options: { newlineHandling: 'standard' } } } } }] };
}

// ---- Stat Tooltips widgets (the plugin fills values + tooltips; without it the boxes say "--") -------------------------
const TIP_STYLE = { fontStyle: { options: { newlineHandling: 'standard' } } };
function hoverArea(name, rect, label) {
  return { type: 'FocusableWidget', name: name,
    fields: { rect: rect, tooltipString: label + ': needs the Skorbis UI Bundle plugin.', tooltipStyle: TIP_STYLE } };
}
// value box Skorbis<Base>Text with its hover area Skorbis<Base>Tip
function valueWidget(name, label, x, y) {
  return { type: 'TextBoxWidget', name: name,
    fields: { rect: { x: x, y: y, width: 153, height: 58 }, text: '--',
      style: { pointSize: '$MediumPanelFontSize', alignment: { h: 'center', v: 'center' } } },
    children: [{ type: 'FocusableWidget', name: name.replace(/Text$/, 'Tip'),
      fields: { fitToParent: true, tooltipString: label + ': needs the Skorbis UI Bundle plugin.', tooltipStyle: TIP_STYLE } }] };
}
// a stock number shrinks to 0 px high through its centre: it still draws (the game keeps its colour), its own tooltip is gone
function flatten(w) {
  const r = w.fields.rect;
  if (r.height > 0) w.fields.rect = { x: r.x, y: r.y + Math.floor(r.height / 2), width: r.width, height: 0 };
}

// attributes: the stock value moves off screen and copies Skorbis<Stat>Value (+ Blue / Red / Gold copies: text boxes ignore
// colour codes) take its place with our hover area; resistances: the stock value is flattened and our area covers it
const STAT_TIPS = [
  ['StrengthStat', 'SkorbisStrengthTip', 'Strength'], ['DexStat', 'SkorbisDexterityTip', 'Dexterity'],
  ['VitalityStat', 'SkorbisVitalityTip', 'Vitality'], ['EnergyStat', 'SkorbisEnergyTip', 'Energy'],
  ['FireText', 'SkorbisFireTip', 'Fire Resistance'], ['ColdText', 'SkorbisColdTip', 'Cold Resistance'],
  ['LightningText', 'SkorbisLightningTip', 'Lightning Resistance'], ['PoisonText', 'SkorbisPoisonTip', 'Poison Resistance'],
];
function statTips(L) {
  STAT_TIPS.forEach(([valueName, tipName, label]) => {
    const v = findChild(L, valueName);
    const vr = v && v.fields && v.fields.rect;
    if (!vr || typeof vr.x !== 'number') { console.warn('Stat Tooltips: ' + valueName + ' not found, skipped.'); return; }
    const area = { x: vr.x, y: vr.y, width: vr.width, height: vr.height };
    if (/Text$/.test(valueName)) {
      flatten(v);
      L.children.splice(L.children.indexOf(v) + 1, 0, hoverArea(tipName, area, label));
      return;
    }
    const copy = JSON.parse(JSON.stringify(v));
    copy.name = tipName.replace(/Tip$/, 'Value');
    copy.fields.text = '';
    copy.children = [{ type: 'FocusableWidget', name: tipName,
      fields: { fitToParent: true, tooltipString: label + ': needs the Skorbis UI Bundle plugin.', tooltipStyle: TIP_STYLE } }];
    v.fields.rect = { x: -5000, y: -5000, width: vr.width, height: vr.height };
    const tinted = [['Blue', '$FontColorBlue'], ['Red', '$FontColorRed'], ['Gold', '$FontColorGold']].map(([suffix, colour]) => {
      const t = JSON.parse(JSON.stringify(copy));
      t.name = copy.name + suffix;
      t.children = [];
      t.fields.style = Object.assign({}, t.fields.style, { fontColor: colour });
      return t;
    });
    copy.fields.style = Object.assign({}, copy.fields.style, { fontColor: '$FontColorWhite' });
    L.children.splice(L.children.indexOf(v) + 1, 0, ...tinted, copy);
  });
}

// Life, Mana, Stamina (current / max) and Defense: the stock numbers are flattened, our area covers the whole value
const POOL_TIPS = [
  ['CurrentHP', 'MaxHP', 'SkorbisLifeTip', 'Life'], ['CurrentMana', 'MaxMana', 'SkorbisManaTip', 'Mana'],
  ['CurrentStamina', 'MaxStamina', 'SkorbisStaminaTip', 'Stamina'], ['ArmorClass', 'ArmorClass', 'SkorbisDefenseTip', 'Defense'],
];
function poolTips(L) {
  POOL_TIPS.forEach(([firstName, lastName, tipName, label]) => {
    const a = findChild(L, firstName), b = findChild(L, lastName);
    const ar = a && a.fields && a.fields.rect, br = b && b.fields && b.fields.rect;
    if (!ar || !br || typeof ar.x !== 'number' || typeof br.x !== 'number') {
      console.warn('Stat Tooltips: ' + firstName + '/' + lastName + ' not found, skipped.');
      return;
    }
    const x = Math.min(ar.x, br.x), right = Math.max(ar.x + ar.width, br.x + br.width);
    const area = { x: x, y: ar.y, width: right - x, height: ar.height };
    flatten(a);
    if (b !== a) flatten(b);
    L.children.splice(L.children.indexOf(b) + 1, 0, hoverArea(tipName, area, label));
  });
}

// Attack Damage + Attack Rating of both skill blocks: the stock numbers are flattened, our area covers the value column of each
// block (Skorbis<Left|Right><Damage|Rating>Tip) and a second one the title (...TitleTip: critical chance, on hit, extras).
const ATTACK_TIPS = [
  ['LeftSkillStats', 'Damage', 'AttackDamage', 'SkorbisLeftDamageTip', 'Attack Damage'],
  ['LeftSkillStats', 'Rating', 'AttackRating', 'SkorbisLeftRatingTip', 'Attack Rating'],
  ['RightSkillStats', 'Damage', 'AttackDamage', 'SkorbisRightDamageTip', 'Attack Damage'],
  ['RightSkillStats', 'Rating', 'AttackRating', 'SkorbisRightRatingTip', 'Attack Rating'],
];
function attackTips(L) {
  ATTACK_TIPS.forEach(([sideName, blockName, base, tipName, label]) => {
    const side = findChild(L, sideName);
    const block = side && findChild(side, blockName);
    if (!block || !block.children) { console.warn('Stat Tooltips: ' + sideName + '/' + blockName + ' not found, skipped.'); return; }
    if (findChild(block, tipName)) return;
    let left = Infinity, top = Infinity, right = -Infinity, bottom = -Infinity, last = -1;
    [base + 'Stat', base + 'StatTop', base + 'StatBottom'].forEach((name) => {
      const w = findChild(block, name);
      const r = w && w.fields && w.fields.rect;
      if (!r || typeof r.x !== 'number') return;
      left = Math.min(left, r.x); top = Math.min(top, r.y);
      right = Math.max(right, r.x + r.width); bottom = Math.max(bottom, r.y + r.height);
      flatten(w);
      last = Math.max(last, block.children.indexOf(w));
    });
    if (last < 0) { console.warn('Stat Tooltips: no value widgets in ' + sideName + '/' + blockName + ', skipped.'); return; }
    block.children.splice(last + 1, 0, hoverArea(tipName, { x: left, y: top, width: right - left, height: bottom - top }, label));
    const title = findChild(block, base + 'Title');
    const tr = title && title.fields && title.fields.rect;
    if (tr) block.children.splice(block.children.indexOf(title) + 1, 0,
      hoverArea(tipName.replace(/Tip$/, 'TitleTip'), { x: tr.x, y: tr.y, width: tr.width, height: tr.height }, label));
  });
}

// Mercenary window: a hover area per skill icon. Far outside the screen until the plugin has a text of its own and takes the place of
// the game's tooltip (merc_tips.cpp PlaceSkillTip): without the plugin the window is as before.
function mercSkillTips(L) {
  for (let i = 0; i < MERC_SKILLS; i += 1) {
    const w = findChild(L, 'Skill' + i);
    const r = w && w.fields && w.fields.rect;
    if (!r || typeof r.y !== 'number' || findChild(L, 'SkorbisMercSkill' + i + 'Tip')) continue;
    L.children.splice(L.children.indexOf(w) + 1, 0, hoverArea('SkorbisMercSkill' + i + 'Tip', { x: -6000, y: r.y, width: Math.round(130 * (r.scale || 1)), height: Math.round(130 * (r.scale || 1)) }, 'Skill'));
  }
}

// Mercenary window: resistance values + titles flattened (the game shows its value tooltip over both), our areas on top
// (title area = the Character window's description string); Life / Strength / Dexterity / Damage / Defense areas.
function mercTips(L, p) {
  ['Fire', 'Cold', 'Lightning', 'Poison'].forEach((e) => {
    const v = findChild(L, e + 'Text');
    const vr = v && v.fields && v.fields.rect;
    if (!vr || typeof vr.x !== 'number') return;
    const area = { x: vr.x, y: vr.y, width: vr.width, height: vr.height };
    v.fields.rect = { x: vr.x, y: vr.y + Math.floor(vr.height / 2) - 1, width: vr.width, height: 2 };
    const t = findChild(L, e + 'ResistanceTitle');
    const tr = t && t.fields && t.fields.rect;
    if (tr && typeof tr.x === 'number') {
      t.fields.rect = { x: tr.x, y: tr.y + Math.floor(tr.height / 2) - 1, width: tr.width, height: 2 };
      t.children = (t.children || []).filter((c) => c.type !== 'FocusableWidget');
      L.children.splice(L.children.indexOf(t) + 1, 0, { type: 'FocusableWidget', name: 'SkorbisMerc' + e + 'TitleTip',
        fields: { rect: { x: tr.x, y: tr.y, width: tr.width, height: tr.height },
          tooltipString: p + 'CharacterStatsTooltip' + e + 'Resistance', tooltipStyle: TIP_STYLE } });
    }
    L.children.splice(L.children.indexOf(v) + 1, 0, hoverArea('SkorbisMerc' + e + 'Tip', area, e + ' Resistance'));
  });
  [['HPStat', 'SkorbisMercLifeTip', 'Life'], ['StrengthStat', 'SkorbisMercStrengthTip', 'Strength'],
    ['DexStat', 'SkorbisMercDexterityTip', 'Dexterity'], ['Damage', 'SkorbisMercDamageTip', 'Damage'],
    ['ArmorClass', 'SkorbisMercDefenseTip', 'Defense']].forEach(([valueName, tipName, label]) => {
    const v = findChild(L, valueName);
    const vr = v && v.fields && v.fields.rect;
    if (!vr || typeof vr.x !== 'number' || findChild(L, tipName)) return;
    const area = { x: vr.x, y: vr.y, width: vr.width, height: vr.height };
    if (valueName !== 'Damage') flatten(v);   // Damage is a container (DamageStat / Top / Bottom): moving it moves the number
    L.children.splice(L.children.indexOf(v) + 1, 0, hoverArea(tipName, area, label));
  });
}

// ---- Character window: taller, one box of 10 fields (art has it). The 4 resistances move into the box (the game fills them);
// the other 6 show their names - Stat Tooltips adds the values (widgets Skorbis<Base>Text next to the titles).
const CHAR_PATH = 'global\\ui\\layouts\\characterstatspanelhd.json';
const CHAR_STRINGS = {
  skMovementSpeed: 'Movement Speed', skAttackSpeed: 'Attack Speed', skCastSpeed: 'Cast Speed',
  skHitRecovery: 'Hit Recovery', skBlockRecovery: 'Block Recovery', skPhysicalResist: 'Physical Resistance',
  skTipMovementSpeed: 'Increases how fast you walk\nand run.', skTipAttackSpeed: 'Increases the speed of your attacks.',
  skTipCastRate: 'Reduces the time it takes\nto cast spells.', skTipHitRecovery: 'Reduces the time you are stunned\nafter being hit.',
  skTipBlockRate: 'Reduces the time it takes\nto block an attack.', skTipPhysicalResist: 'Reduces Physical damage received.',
};
// box: 5 rows; titles x 93 / 598 (w 319), values x 415 / 921 (w 153), h 58
const ROWS = [1192, 1260, 1328, 1396, 1464];
const COL = { left: { title: 93, value: 415 }, right: { title: 598, value: 921 } };

function characterWindow() {
  const L = D2RMM.readJson(CHAR_PATH);
  if (findChild(L, 'SkorbisSideBarTopL')) {
    console.warn('Character window: already changed, skipped.');
    return;
  }
  const title = findChild(L, 'StatsPanelTitle');
  const p = keyPrefix(title && title.fields && title.fields.text);
  tallLeftFrame(L, 1162, 'PANEL\\Skorbis\\Character_BG');

  // the vanilla resistance widgets leave their place and come back inside the box
  const res = {};
  let insertAt = -1;
  ['Fire', 'Cold', 'Lightning', 'Poison'].forEach((e) => {
    [e + 'ResistanceTitle', e + 'Text'].forEach((n) => {
      const w = findChild(L, n);
      if (!w) return;
      const i = L.children.indexOf(w);
      if (insertAt < 0 || i < insertAt) insertAt = i;
      res[n] = w;
    });
  });
  L.children = L.children.filter((c) => !(c && res[c.name] === c));

  // everything else follows the taller top frame (+10), except frame, title, name and close button
  const FIXED = ['Background', 'LeftHinge', 'SkorbisSideBarTopL', 'StatsPanelTitle', 'CharacterName', 'CloseButton'];
  L.children.forEach((c) => {
    if (c.type === 'ClickCatcherWidget' || FIXED.indexOf(c.name) >= 0) return;
    if (c.name === 'LevelUpInfo' && !(c.fields && c.fields.rect)) {
      (c.children || []).forEach((b) => shiftY(b, 10));
      return;
    }
    shiftY(c, 10);
  });
  // Advanced Stats button + unused-points line keep their vanilla screen spot (+206 in all)
  shiftY(findChild(L, 'AdvancedStats'), TALL_DY - 10);
  shiftY(findChild(L, 'CombinedPointsInfo'), TALL_DY - 10);

  const box = [];
  ['Fire', 'Cold', 'Lightning', 'Poison'].forEach((e, row) => {
    const t = res[e + 'ResistanceTitle'], v = res[e + 'Text'];
    if (t) { t.fields.rect = { x: COL.right.title, y: ROWS[row], width: 319, height: 58 }; box.push(t); }
    if (v) { v.fields.rect = { x: COL.right.value, y: ROWS[row], width: 153, height: 58 }; box.push(v); }
  });
  // names stay as Stat Tooltips expects them
  [['PhysResist', 'skPhysicalResist', 'skTipPhysicalResist', 'right', 4],
    ['MoveSpeed', 'skMovementSpeed', 'skTipMovementSpeed', 'left', 0],
    ['AttackSpeed', 'skAttackSpeed', 'skTipAttackSpeed', 'left', 1],
    ['CastRate', 'skCastSpeed', 'skTipCastRate', 'left', 2],
    ['HitRecovery', 'skHitRecovery', 'skTipHitRecovery', 'left', 3],
    ['BlockRate', 'skBlockRecovery', 'skTipBlockRate', 'left', 4],
  ].forEach(([base, key, tip, col, row]) => {
    box.push(fieldTitle('Skorbis' + base + 'Title', p + key, p + tip, COL[col].title, ROWS[row]));
    box.push(valueWidget('Skorbis' + base + 'Text', CHAR_STRINGS[key], COL[col].value, ROWS[row]));   // Stat Tooltips fills it
  });
  const adv = L.children.indexOf(findChild(L, 'AdvancedStats'));
  L.children.splice(insertAt >= 0 ? insertAt : (adv >= 0 ? adv : L.children.length), 0, ...box);
  statTips(L);
  poolTips(L);
  attackTips(L);

  D2RMM.writeJson(CHAR_PATH, L);
  addStrings(CHAR_STRINGS);
  copyArt('character_bg');
  copyArt('stash_sidebartop');
}

// ---- Mercenary window: the window itself is the shared block below (same text in the Skorbis Merc Bundle). The UI adds its parts:
// hover areas for Stat Tooltips and the skill tooltips, and the strings of the Physical Resistance row (the plugin shows that row).
// ==== shared: merc-window v1 ====
// The tall Mercenary window. The SAME text in the Skorbis UI Bundle and the Skorbis Merc Bundle data mods: never edit it in a mod.js,
// edit shared/d2rmm/merc_window.js and run tools/sync_shared.py (--check fails when a copy differs).
// Whoever runs first builds the window; the other one finds SkorbisSideBarTopL and only adds its own parts (UI: tooltip areas,
// Merc: slots, page bar, skill places). Everything is inside SkorbisMercWindow, so no name clashes with the mod around it.
// The window: as tall as the other Skorbis windows (1713, growing upward), clean background with head / torso / weapon boxes, skills in
// one row under the gear (Skill0 .. Skill5), Fire / Cold / Lightning / Poison next to Life .. Defense, a Physical Resistance row in the
// 5th place. That row stands outside the screen: the UI Bundle plugin brings it in and fills it (merc_tips.cpp), without it nothing shows.
// Art (the same files in both mods; only the builder copies them, so no file has two writers): hd\global\ui\panel\skorbis\merc_panel_ui +
// merc_sidebartop (.sprite + .lowend.sprite; merc_sidebartop = the UI Bundle's stash_sidebartop under its own name, the UI copies that one
// for its other windows).
const SkorbisMercWindow = (() => {
  const PATH = 'global\\ui\\layouts\\hirelinginventorypanelhd.json';
  const ART = 'hd\\global\\ui\\panel\\skorbis\\';
  const TALL_DY = 206;
  const SKILLS = 6;   // the game fills Skill0 .. Skill5 by name, as many as the mercenary's row in hireling.txt has, and hides the rest
  const OUTSIDE = -6000;
  const TIP_STYLE = { fontStyle: { options: { newlineHandling: 'standard' } } };
  const findChild = (L, name) => (L.children || []).find((c) => c && c.name === name);
  const setRect = (w, rect) => { if (w && w.fields) w.fields.rect = rect; };
  const shiftY = (w, dy) => {
    const r = w && w.fields && w.fields.rect;
    if (r && typeof r === 'object' && typeof r.y === 'number') r.y += dy;
  };
  // text keys in the same style as the layout ("@d2r:" for D2RLoader's namespace, or plain "@")
  const keyPrefix = (text) => (typeof text === 'string' && text.indexOf('@d2r:') === 0 ? '@d2r:' : '@');
  const copyArt = (name) => {
    D2RMM.copyFile(ART + name + '.sprite', ART + name + '.sprite', true);
    D2RMM.copyFile(ART + name + '.lowend.sprite', ART + name + '.lowend.sprite', true);
  };

  // true = built now, false = it was there already
  function build() {
    const L = D2RMM.readJson(PATH);
    if (findChild(L, 'SkorbisSideBarTopL')) return false;
    const title = findChild(L, 'Title');
    const p = keyPrefix(title && title.fields && title.fields.text);

    // frame: rect, click catcher, background, hinge + the side bar top piece above the hinge
    const width = 1162;
    L.fields.rect = { x: 236, y: -857, width, height: 1713 };
    L.children.forEach((c) => {
      if (c.type === 'ClickCatcherWidget' && !c.name) c.fields.rect = { x: 0, y: 0, width, height: 1713 };
    });
    const bg = findChild(L, 'Background');
    if (bg) bg.fields.filename = 'PANEL\\Skorbis\\Merc_Panel_UI';
    const hinge = findChild(L, 'LeftHinge');
    setRect(hinge, { x: -236, y: 836 });
    L.children.splice(hinge ? L.children.indexOf(hinge) + 1 : 2, 0,
      { type: 'ImageWidget', name: 'SkorbisSideBarTopL', fields: { rect: { x: -236, y: 0 }, filename: 'PANEL\\Skorbis\\Merc_SideBarTop' } });

    // gear slots at the character's paperdoll spots (boxes painted in the art)
    const SLOTS = {
      slot_head: { x: 482, y: 195, width: 196, height: 196 },
      slot_torso: { x: 482, y: 438, width: 196, height: 294 },
      slot_right_arm: { x: 108, y: 242, width: 196, height: 392 },
      slot_left_arm: { x: 860, y: 242, width: 196, height: 392 },
    };
    Object.keys(SLOTS).forEach((n) => setRect(findChild(L, n), SLOTS[n]));

    // name, XP, left stat column and Advanced Stats button keep their vanilla screen spot
    ['CharacterName', 'HireTypeText', 'XpProgress', 'HPTitle', 'HPStat', 'StrengthTitle', 'StrengthStat',
      'DexTitle', 'DexStat', 'DamageTitle', 'Damage', 'ArmorClassTitle', 'ArmorClass', 'AdvancedStats',
    ].forEach((n) => shiftY(findChild(L, n), TALL_DY));

    // right column = the rows of the left column: Fire, Cold, Lightning, Poison, Physical
    const rowY = ['HPTitle', 'StrengthTitle', 'DexTitle', 'DamageTitle', 'ArmorClassTitle'].map((n) => {
      const r = (findChild(L, n) || {}).fields;
      return r && r.rect && typeof r.rect.y === 'number' ? r.rect.y : null;
    });
    ['Fire', 'Cold', 'Lightning', 'Poison'].forEach((e, i) => {
      [e + 'ResistanceTitle', e + 'Text'].forEach((n) => {
        const w = findChild(L, n);
        if (w && rowY[i] !== null && w.fields.rect && typeof w.fields.rect === 'object') w.fields.rect.y = rowY[i];
      });
    });
    // Physical Resistance: title + value, outside the screen (x) until the plugin (UI Bundle, else Merc Bundle) moves them under Fire's x
    const fireT = findChild(L, 'FireResistanceTitle');
    if (fireT && rowY[4] !== null) {
      const t = JSON.parse(JSON.stringify(fireT));
      t.name = 'SkorbisMercPhysResistTitle';
      t.fields.text = p + 'skPhysicalResist';
      t.fields.rect.x = OUTSIDE;
      t.fields.rect.y = rowY[4];
      t.children = [{ type: 'FocusableWidget', name: 'Tooltip', fields: { fitToParent: true, tooltipString: p + 'skTipPhysicalResist', tooltipStyle: TIP_STYLE } }];
      const fireV = findChild(L, 'FireText');
      const v = fireV && JSON.parse(JSON.stringify(fireV));
      if (v) {
        v.name = 'SkorbisMercPhysResistText';
        v.fields.text = '--';
        v.fields.rect.x = OUTSIDE;
        v.fields.rect.y = rowY[4];
        v.children = [{ type: 'FocusableWidget', name: 'SkorbisMercPhysResistTip', fields: { fitToParent: true, tooltipString: '', tooltipStyle: TIP_STYLE } }];
      }
      const at = L.children.indexOf(findChild(L, 'PoisonText'));
      L.children.splice(at >= 0 ? at + 1 : L.children.length, 0, ...(v ? [t, v] : [t]));
    }

    // skills: one row under the gear, 88 apart (room for 11). Laid out for 3 in the middle; the UI Bundle plugin centres any other number
    const lastSkill = findChild(L, 'Skill2');
    for (let i = 3; i < SKILLS && lastSkill; i += 1) {
      if (findChild(L, 'Skill' + i)) continue;
      const more = JSON.parse(JSON.stringify(lastSkill));
      more.name = 'Skill' + i;
      L.children.splice(L.children.indexOf(findChild(L, 'Skill' + (i - 1))) + 1, 0, more);
    }
    for (let i = 0; i < SKILLS; i += 1) {
      const w = findChild(L, 'Skill' + i);
      if (w && w.fields && w.fields.rect) { w.fields.rect.x = 455 + 88 * i; w.fields.rect.y = 894; }
    }

    D2RMM.writeJson(PATH, L);
    copyArt('merc_panel_ui');
    copyArt('merc_sidebartop');
    buildPad();
    return true;
  }

  // The game's window for a controller keeps its place, width, letters and skill icons. New: the slots stand as in the window above (closer
  // together, room for the other gear), the bar with the name is lower, five rows of values on both sides, room for the Merc Bundle's bar below.
  // Picture pad_merc and its numbers: merc-bundle/tools/make_controller_doll.py. Slots, bar and hover areas come from the two mods.
  const PAD_FILES = ['controller\\hirelinginventorypanelhd.json', 'controller\\pc\\handheld\\hirelinginventorypanelhd.json'];
  const PAD_SLOTS = { head: { x: 553, y: 26 }, torso: { x: 553, y: 246 }, right_arm: { x: 179, y: 50 }, left_arm: { x: 931, y: 50 } };
  const PAD_Y = { CharacterName: 665, XpProgress: 774, HireTypeText: 770, Skill0: 713, Skill1: 713, Skill2: 713 };
  const PAD_ROWS = { top: 876, step: 88 };
  const PAD_LINES = [['HPTitle', 'HPStat', 'FireResistanceTitle', 'FireText'], ['StrengthTitle', 'StrengthStat', 'ColdResistanceTitle', 'ColdText'],
    ['DexTitle', 'DexStat', 'LightningResistanceTitle', 'LightningText'], ['DamageTitle', 'Damage', 'PoisonResistanceTitle', 'PoisonText'], ['ArmorClassTitle', 'ArmorClass']];
  function buildPad() {
    const M = D2RMM.readJson(PATH), copy = (w) => JSON.parse(JSON.stringify(w));
    let done = 0;
    PAD_FILES.forEach((file) => {
      const path = 'global\\ui\\layouts\\' + file, L = D2RMM.readJson(path);
      const names = ['Background', ...Object.keys(PAD_SLOTS).map((n) => 'slot_' + n), ...Object.keys(PAD_Y), ...PAD_LINES.reduce((all, line) => all.concat(line), [])];
      const rectOf = (n) => ((findChild(L, n) || {}).fields || {}).rect;
      if (!L.fields || L.fields.rect !== '$ConsoleLeftPanelRect' || !findChild(L, 'Background') || names.slice(1).some((n) => !rectOf(n) || typeof rectOf(n).y !== 'number')) {
        console.warn('Mercenary window: another mod changed ' + file + ', left as it is.');
        return;
      }
      findChild(L, 'Background').fields.filename = 'PANEL\\Skorbis\\Pad_Merc';
      Object.keys(PAD_SLOTS).forEach((n) => Object.assign(rectOf('slot_' + n), PAD_SLOTS[n]));
      Object.keys(PAD_Y).forEach((n) => { rectOf(n).y = PAD_Y[n]; });
      PAD_LINES.forEach((line, i) => line.forEach((n) => { rectOf(n).y = PAD_ROWS.top + PAD_ROWS.step * i + (i < 4 && line.indexOf(n) > 1 ? 11 : 8); }));
      // two weapons = two values of Damage. The game puts them at the upper and the lower edge of 65, so larger letters come closer together and lie on
      // each other. Here the middle of each line stands where it is with the normal letters, whatever their size.
      [['DamageStatTop', -21], ['DamageStatBottom', 11]].forEach(([n, y]) => {
        const w = findChild(findChild(L, 'Damage'), n), f = (w && w.fields) || {};
        if (!f.rect || f.rect.y !== -5 || f.rect.height !== 65 || !f.style || typeof f.style !== 'object') return;
        f.rect.y = y;
        f.style.alignment = Object.assign({}, f.style.alignment, { v: 'center' });
      });
      // Physical Resistance: the fifth row on the right, outside the screen until the UI Bundle plugin brings it in
      [['SkorbisMercPhysResistTitle', 'FireResistanceTitle'], ['SkorbisMercPhysResistText', 'FireText']].forEach(([name, like]) => {
        const from = findChild(M, name);
        if (!from || findChild(L, name)) return;
        const w = copy(findChild(L, like));
        w.name = name;
        w.children = copy(from.children || []);
        w.fields.text = from.fields.text;
        Object.assign(w.fields.rect, { x: OUTSIDE, y: PAD_ROWS.top + PAD_ROWS.step * 4 + 11 });
        L.children.push(w);
      });
      D2RMM.writeJson(path, L);
      done += 1;
    });
    if (done) copyArt('pad_merc');
  }

  return { PATH, SKILLS, PAD_FILES, build, buildPad };
})();
// ==== end shared ====

const MERC_PATH = SkorbisMercWindow.PATH;
const MERC_SKILLS = SkorbisMercWindow.SKILLS;

function mercenaryWindow() {
  if (!SkorbisMercWindow.build()) console.log('Mercenary window: built already (Skorbis Merc Bundle above this mod), adding the UI parts.');
  const L = D2RMM.readJson(MERC_PATH);
  if (findChild(L, 'SkorbisMercFireTip')) {
    console.warn('Mercenary window: the UI parts are there already, skipped.');
    return;
  }
  const title = findChild(L, 'Title');
  mercTips(L, keyPrefix(title && title.fields && title.fields.text));
  mercSkillTips(L);
  D2RMM.writeJson(MERC_PATH, L);
}

// ---- Advanced Stats window as tall as the Character / Mercenary window (same layout opens next to both):
// window moves up TALL_DY, list + scroll bar grow by TALL_DY.
const ADV_PATH = 'global\\ui\\layouts\\advancedstatspanelhd.json';

function advancedStatsWindow() {
  const L = D2RMM.readJson(ADV_PATH);
  const bg = findChild(L, 'Background');
  if (bg && bg.fields.filename === 'PANEL\\Skorbis\\AdvancedStats_BG') {
    console.warn('Advanced Stats window: already present, skipped.');
    return;
  }
  shiftY(L, -TALL_DY);
  if (bg) bg.fields.filename = 'PANEL\\Skorbis\\AdvancedStats_BG';
  const sb = findChild(L, 'ScrollBackground');
  if (sb) sb.fields.filename = 'PANEL\\Skorbis\\AdvancedStats_ScrollBar';
  ['ClickCatcher', 'ScrollBar', 'ListContainer'].forEach((n) => {
    const w = findChild(L, n);
    if (w && w.fields && w.fields.rect && typeof w.fields.rect.height === 'number') w.fields.rect.height += TALL_DY;
  });
  D2RMM.writeJson(ADV_PATH, L);
  copyArt('advancedstats_bg');
  copyArt('advancedstats_scrollbar');
}

// ---- Stat book in the tall Advanced Stats window: "Filter:" + dropdown, search slot, 25 row slots, dropdown list.
// Everything starts hidden; the plugin (advanced_stats.cpp - every position must match its geometry) hides the game's list,
// shows these and fills them. A text per colour, because the game draws colour codes in plugin text literally.
// Look picked by Skorbis 2026-12-05. Design credit: Nugwa, d2r-advanced-stats (MIT).
function statBook() {
  const L = D2RMM.readJson(ADV_PATH);
  if (findChild(L, 'SbDdBox')) {
    console.warn('Stat book: already present, skipped.');
    return;
  }
  const X0 = 122, X1 = 752, LABW = 455, VALX = 583, VALW = 169, SLOTS = 25, Y0 = 354, PITCH = 52, ROWH = 46;
  const st = (size, color, h, face) => Object.assign({ pointSize: size, fontColor: color, alignment: { h: h || 'left', v: 'center' },
    dropShadow: '$DefaultDropShadow', spacing: '$ReducedSpacing', options: { lineWrap: false } }, face ? { fontFace: face } : {});
  const text = (name, x, y, w, h, t, style) => ({ type: 'TextBoxWidget', name: name,
    fields: Object.assign({ rect: { x: x, y: y, width: w, height: h }, style: style, visible: false }, t ? { text: t } : {}) });
  const rectW = (name, x, y, w, h, color) => ({ type: 'RectangleWidget', name: name,
    fields: { rect: { x: x, y: y, width: w, height: h }, color: color, visible: false } });
  const grow = (name, x, y, w, h, base) => ({ type: 'GrowableImageWidget', name: name,
    fields: { rect: { x: x, y: y, width: w, height: h }, filename: base + '_Center', 'leftCap/filename': base + '_Left',
      'rightCap/filename': base + '_Right', visible: false } });
  // a cell = outline + fill rectangle (fill 8,8,8 / outline 40,40,40). The game's Cell nine-tile art drew dark
  // blocks at its right end at these sizes (Skorbis' review) -> plain rectangles: outline widget + fill widget.
  const cell = (outline, fill, x, y, w, h) => [rectW(outline, x, y, w, h || ROWH, [40 / 255, 40 / 255, 40 / 255, 1]),
    rectW(fill, x + 2, y + 2, w - 4, (h || ROWH) - 4, [8 / 255, 8 / 255, 8 / 255, 1])];
  const LBL = '$MediumFontSize', ROW = 24, GOLD = '$FontColorGoldYellow', LINE = [120 / 255, 100 / 255, 55 / 255, 1];
  const HLB = { r: 130, g: 197, b: 255, a: 255 }, HLP = { r: 190, g: 100, b: 255, a: 255 };   // search blue / purple = the stash search's
  const VALCOL = [['W', '$FontColorWhite'], ['R', '$FontColorRed'], ['B', '$FontColorBlue'], ['Y', '$FontColorYellow'],
    ['G', '$FontColorGreen'], ['M', '$FontColorLightPurple'], ['O', GOLD], ['Gr', '$FontColorGray']];   // plugin Col order
  const c = [];
  c.push(text('SbFilter', X0, 216, 96, 50, 'Filter:', st(LBL, GOLD, 'left', 'Formal')));
  c.push(grow('SbDdBox', 218, 216, X1 - 218, 50, 'PANEL\\DropdownButton'));
  c.push(text('SbDdText', 234, 216, X1 - 218 - 70, 50, '', st(LBL, '$FontColorWhite', 'left', 'Formal')));
  c.push(...cell('SbSearchBg', 'SbSearchBgI', X0, 276, X1 - X0, 50));   // a row cell (Chronicle_InputBox did not draw here)
  c.push(text('SbSearchText', X0 + 16, 276, X1 - X0 - 32, 50, 'Search...', st(LBL, '$FontColorGray', 'left', 'Formal')));
  c.push(text('SbSearchTextO', X0 + 16, 276, X1 - X0 - 32, 50, '', st(LBL, '$FontColorOrange', 'left', 'Formal')));   // typed text
  c.push(text('SbSearchTextB', X0 + 16, 276, X1 - X0 - 32, 50, '', st(LBL, HLB, 'left', 'Formal')));   // typed text, blue
  c.push(text('SbSearchTextP', X0 + 16, 276, X1 - X0 - 32, 50, '', st(LBL, HLP, 'left', 'Formal')));   // typed text, purple
  const own = (name, n, file) => { for (let i = 0; i < n; i++) c.push({ type: 'ImageWidget', name: name + i, fields: { rect: { x: 0, y: 0 }, filename: 'PANEL\\Skorbis\\' + file, visible: false } }); };
  own('SbK', 48, 'nf26_41');   // typed text in an own colour: letters that are pictures
  c.push(rectW('SbDivider', X0, 340, X1 - X0, 2, [80 / 255, 68 / 255, 40 / 255, 1]));
  for (let i = 0; i < SLOTS; i++) {
    const y = Y0 + i * PITCH;
    c.push(...cell('SbLc' + i, 'SbLci' + i, X0, y, LABW));
    c.push(...cell('SbVc' + i, 'SbVci' + i, VALX, y, VALW));
    c.push(text('SbL' + i, X0 + 16, y, LABW - 24, ROWH, '', st(ROW, '$FontColorWhite', 'left', 'Formal')));
    c.push(text('SbLg' + i, X0 + 16, y, LABW - 24, ROWH, '', st(ROW, '$FontColorGray', 'left', 'Formal')));
    // search match (plugin [advanced_stats] highlight): blue, orange or purple, bold = a second copy 2 units right, underlined
    c.push(text('SbLo' + i, X0 + 16, y, LABW - 24, ROWH, '', st(ROW, '$FontColorOrange', 'left', 'Formal')));
    c.push(text('SbLox' + i, X0 + 18, y, LABW - 24, ROWH, '', st(ROW, '$FontColorOrange', 'left', 'Formal')));
    c.push(text('SbLb' + i, X0 + 16, y, LABW - 24, ROWH, '', st(ROW, HLB, 'left', 'Formal')));
    c.push(text('SbLbx' + i, X0 + 18, y, LABW - 24, ROWH, '', st(ROW, HLB, 'left', 'Formal')));
    c.push(text('SbLp' + i, X0 + 16, y, LABW - 24, ROWH, '', st(ROW, HLP, 'left', 'Formal')));
    c.push(text('SbLpx' + i, X0 + 18, y, LABW - 24, ROWH, '', st(ROW, HLP, 'left', 'Formal')));
    c.push(rectW('SbLu' + i, X0 + 16, y + 37, 40, 2, [130 / 255, 197 / 255, 1, 1]));
    c.push(rectW('SbLuo' + i, X0 + 16, y + 37, 40, 2, [1, 168 / 255, 0, 1]));
    c.push(rectW('SbLup' + i, X0 + 16, y + 37, 40, 2, [190 / 255, 100 / 255, 1, 1]));
    c.push(text('SbLa' + i, X0 + 16, y, LABW - 24, ROWH, '', st(ROW, '$FontColorWhite', 'left', 'Formal')));   // after the match
    c.push(text('SbLag' + i, X0 + 16, y, LABW - 24, ROWH, '', st(ROW, '$FontColorGray', 'left', 'Formal')));
    VALCOL.forEach(([k, col]) => c.push(text('SbV' + k + i, VALX, y, VALW, ROWH, '', st(ROW, col, 'center'))));
    c.push(text('SbH' + i, X0, y, X1 - X0, ROWH, '', st('$SmallFontSize', GOLD, 'center')));
    c.push(rectW('SbHl' + i, X0 + 16, y + 23, 100, 2, LINE));
    c.push(rectW('SbHr' + i, X1 - 116, y + 23, 100, 2, LINE));
    // hover = where the value comes from (the plugin sets the text; hidden when there is none)
    c.push({ type: 'FocusableWidget', name: 'SbTip' + i, fields: { rect: { x: X0, y: y, width: X1 - X0, height: ROWH }, tooltipString: ' ',
      tooltipStyle: { showAfterDelay: true, fontStyle: { options: { newlineHandling: 'standard' } } }, visible: false } });
  }
  own('SbMK', 400, 'nf24_41');   // the matches in an own colour + their lines
  own('SbUK', 75, 'sl_ln_4');
  for (let code = 33; code < 127; code++) ['nf26_', 'nf24_'].forEach((name) => copyArt(name + code.toString(16)));
  copyOwnLines();
  c.push(text('SbMsg', X0, Y0, X1 - X0, ROWH * 2, '', Object.assign(st(LBL, '$FontColorGray', 'center', 'Formal'), { options: { lineWrap: true } })));
  c.push({ type: 'ImageWidget', name: 'SbKnob', fields: { rect: { x: 770, y: 175 },   // 765 + (36 - 26) / 2 = centred in the groove like the game's
    filename: 'PANEL\\AdvancedCharacterSheet\\AdvancedCharacterSheet_ScrollIndicator', visible: false } });
  // dropdown list on top: 20 rows (the plugin scrolls the 40 entries), highlight on the current pick
  // solid rows (the game's DropdownTile art is see-through over the book rows)
  for (let i = 0; i < 20; i++) c.push(rectW('SbDdTile' + i, 218, 270 + i * 52, X1 - 218, 52, [10 / 255, 9 / 255, 8 / 255, 1]));
  c.push(rectW('SbDdHi', 222, 272, X1 - 226, 48, [52 / 255, 44 / 255, 24 / 255, 1]));
  for (let i = 0; i < 20; i++) {
    c.push(text('SbDdPage' + i, 236, 270 + i * 52, X1 - 254, 52, '', st(LBL, GOLD, 'left', 'Formal')));
    c.push(text('SbDdSec' + i, 270, 270 + i * 52, X1 - 288, 52, '', st(LBL, '$FontColorWhite', 'left', 'Formal')));
  }
  // the list's scroll bar (Skorbis' review): track + knob at its right edge; the plugin moves the knob
  c.push(rectW('SbDdTrack', X1 - 12, 270, 8, 20 * 52, [40 / 255, 34 / 255, 20 / 255, 1]));
  c.push(rectW('SbDdKnob', X1 - 12, 270, 8, 80, [150 / 255, 125 / 255, 70 / 255, 1]));
  // before the close button (it stays on top)
  const close = findChild(L, 'CloseButton');
  L.children.splice(close ? L.children.indexOf(close) : L.children.length, 0, ...c);
  // mouse catcher UNDER the book: the game's list items take the mouse (consumeMouseClicks); with the list hidden the world
  // under the window showed its names on hover (Skorbis' review). A FocusableWidget over the whole window, right after the
  // click catcher, so the rows' tooltip areas stay on top of it. Shown by the plugin while the book is on.
  const catcher = findChild(L, 'ClickCatcher');
  L.children.splice(catcher ? L.children.indexOf(catcher) + 1 : 1, 0, { type: 'FocusableWidget', name: 'SbHover',
    fields: { rect: { x: 0, y: 0, width: 876, height: 1713 }, visible: false } });
  D2RMM.writeJson(ADV_PATH, L);
}

// inventory.txt rows -> new grid size; each added cell column / row moves gridRight / gridBottom by 29 (classic cell pitch).
function growGrid(path, label, match, gx, gy) {
  let data;
  try {
    data = D2RMM.readTsv(path);
  } catch (e) {
    console.warn(label + ': ' + path + ' not found, skipped.');
    return;
  }
  let changed = 0;
  data.rows.forEach((row) => {
    if (!match(row)) return;
    const x = parseInt(row.gridX, 10), y = parseInt(row.gridY, 10);
    if (isNaN(x) || isNaN(y) || (x >= gx && y >= gy)) return;
    if (x < gx) { row.gridRight = String(parseInt(row.gridRight, 10) + (gx - x) * 29); row.gridX = String(gx); }
    if (y < gy) { row.gridBottom = String(parseInt(row.gridBottom, 10) + (gy - y) * 29); row.gridY = String(gy); }
    changed += 1;
  });
  D2RMM.writeTsv(path, data);
  if (changed === 0) console.warn(label + ': no rows changed in ' + path + '.');
}
const INVENTORY_TABLES = ['global\\excel\\inventory.txt', 'global\\excel\\base\\inventory.txt'];   // RotW + Classic/LoD

// ---- Inventory 10x6 (10x4 -> 10x6, right window as tall as the others)
const INV_ORIG = 'global\\ui\\layouts\\playerinventoryoriginallayouthd.json';
const INV_EXP = 'global\\ui\\layouts\\playerinventoryexpansionlayouthd.json';
const CLASSES = ['Amazon', 'Sorceress', 'Necromancer', 'Paladin', 'Barbarian', 'Druid', 'Assassin', 'Warlock'];

function inventoryGrid() {
  const L = D2RMM.readJson(INV_ORIG);
  if (findChild(L, 'SkorbisSideBarTop')) {
    console.warn('Inventory 10x6: already changed, skipped.');
    return;
  }
  L.fields.rect = { x: -1394, y: -857, width: 1162, height: 1713 };
  setRect(findChild(L, 'click_catcher'), { x: 0, y: 0, width: 1162, height: 1713 });
  const bg = findChild(L, 'background');
  if (bg) bg.fields.filename = 'PANEL\\Skorbis\\Inventory_Classic_Background';
  const hinge = findChild(L, 'RightHinge');
  setRect(hinge, { x: 1076, y: 836 });
  L.children.splice(hinge ? L.children.indexOf(hinge) + 1 : 3, 0, { type: 'ImageWidget', name: 'SkorbisSideBarTop',
    fields: { rect: { x: 1158, y: 0 }, filename: 'PANEL\\Skorbis\\Inventory_SideBarTop' } });
  // paperdoll + grid follow the taller top frame (+10); gold keeps its vanilla screen spot
  L.children.forEach((c) => { if (c.name === 'grid' || /^slot_/.test(c.name || '')) shiftY(c, 10); });
  shiftY(findChild(L, 'gold_amount'), TALL_DY);
  shiftY(findChild(L, 'gold_button'), TALL_DY);
  const grid = findChild(L, 'grid');
  if (grid && grid.fields) grid.fields.cellCount = { x: 10, y: 6 };
  D2RMM.writeJson(INV_ORIG, L);

  // expansion layout (basedOn the original): its own background, weapon-swap tabs +10, the new widget listed in the same place
  const E = D2RMM.readJson(INV_EXP);
  const ebg = findChild(E, 'background');
  if (ebg) ebg.fields.filename = 'PANEL\\Skorbis\\Inventory_Background';
  ['background_right_arm_selected', 'background_left_arm_selected', 'background_right_arm', 'background_left_arm',
    'text_i_left', 'text_ii_left', 'text_i_right', 'text_ii_right', 'weaponswap_right_arm', 'weaponswap_left_arm',
  ].forEach((n) => shiftY(findChild(E, n), 10));
  if (!findChild(E, 'SkorbisSideBarTop')) {
    const eh = findChild(E, 'RightHinge');
    E.children.splice(eh ? E.children.indexOf(eh) + 1 : 3, 0, { type: 'ImageWidget', name: 'SkorbisSideBarTop' });
  }
  D2RMM.writeJson(INV_EXP, E);

  // class rows, low + high resolution ("Amazon" and "Amazon2")
  INVENTORY_TABLES.forEach((t) => growGrid(t, 'Inventory 10x6', (r) => CLASSES.indexOf(String(r.class || '').replace(/2$/, '')) >= 0, 10, 6));
  ['inventory_background', 'inventory_classic_background', 'inventory_sidebartop'].forEach(copyArt);
}

// The four frames behind the buttons of the plugins (Stash Buttons, Inventory Buttons, inventory_slots.cpp): the plugin puts one behind a used
// slot. The buttons themselves are the plugins' own child layouts; the inventory has room for four under its grid (98 x 98 at y 1526, x 126 / 256 / 812 / 942,
// the outer two 8 further out with frames; the gold box stays free). They stand in the window itself and not in a child layout, because those are drawn in the order the plugins load.
const slotFrames = (name, y) => [1, 2, 3, 4].map((n) => ({ type: 'ImageWidget', name: name + n,
  fields: { rect: { x: -5000, y: y, width: 137, height: 98 }, filename: 'PANEL\\Skorbis\\Stash_SlotFrame', visible: false } }));

// The ones in the inventory, always there (the slots are too): with or without "Inventory 10x6". Above the background and the side bar, below all
// the rest. In both layouts: the expansion one is "basedOn" the other, but shows only the widgets it lists itself.
function inventoryFrames() {
  copyArt('stash_slotframe');
  [INV_ORIG, INV_EXP].forEach((path) => {
    const L = D2RMM.readJson(path);
    if (findChild(L, 'SkInvFrame1')) return;
    const at = ['SkorbisSideBarTop', 'RightHinge', 'background'].map((n) => L.children.indexOf(findChild(L, n))).find((i) => i >= 0);
    L.children.splice(at === undefined ? 0 : at + 1, 0, ...slotFrames('SkInvFrame', 1526));
    D2RMM.writeJson(path, L);
  });
}

// ---- Horadric Cube 6x6 (3x4 -> 6x6, wider redrawn window). Needs Stash 16x12: its Socketables/Materials tabs show the same cube grid.
const CUBE_PATH = 'global\\ui\\layouts\\horadriccubelayouthd.json';

function cubeGrid() {
  const L = D2RMM.readJson(CUBE_PATH);
  if (findChild(L, 'SkorbisSideBarTopL')) {
    console.warn('Horadric Cube 6x6: already changed, skipped.');
    return;
  }
  tallLeftFrame(L, 1633, 'PANEL\\Skorbis\\Cube_Panel', 'click_catcher');
  setRect(findChild(L, 'title'), { x: 95, y: 64, width: 1443, height: 71 });
  const conv = findChild(L, 'convert');   // Transmute: on the thin line above the spade band
  if (conv && conv.fields.rect) { conv.fields.rect.x = 758; conv.fields.rect.y = 1161; }
  const close = findChild(L, 'close');
  if (close && close.fields.rect) { close.fields.rect.x = 1546; close.fields.rect.y = 9; }
  const grid = findChild(L, 'grid');
  if (grid && grid.fields) { grid.fields.rect = { x: 521, y: 540 }; grid.fields.cellCount = { x: 6, y: 6 }; }
  const fl = findChild(L, 'flourish');
  if (fl && fl.fields.rect) { fl.fields.rect.x = 415; fl.fields.rect.y = 294; }
  D2RMM.writeJson(CUBE_PATH, L);
  const CUBE_ROWS = ['Transmogrify Box Page 1', 'Transmogrify Box2'];
  INVENTORY_TABLES.forEach((t) => growGrid(t, 'Horadric Cube 6x6', (r) => CUBE_ROWS.indexOf(r.class) >= 0, 6, 6));
  copyArt('cube_panel');
  copyArt('stash_sidebartop');
}

// ---- Stash 16x12 (Personal/Shared 10x10 -> 16x12), tabs Personal / Shared / Socketables (runes + gems) / Materials, both
// with a 6x6 cube cage. Widget fields set to the Skorbis stash values (path = widget names below the panel); others are kept.
const STASH_PATH = 'global\\ui\\layouts\\bankexpansionlayouthd.json';
const STASH_FIELDS = {
  'click_catcher': { rect: { x: 0, y: 0, width: 1750, height: 1713 } },
  'background': { filename: 'PANEL\\Skorbis\\Stash_Personal' },
  'LeftHinge': { rect: { x: -236, y: 836 } },
  'title': { rect: { x: 95, y: 64, width: 1560, height: 71 } },
  'close': { rect: { x: 1663, y: 9 } },
  'BankTabs': { rect: { x: 95, y: 156 }, tabCount: 4, filename: 'PANEL\\Skorbis\\Stash_Tabs4', inactiveFrames: [0, 0, 0, 0],
    activeFrames: [1, 1, 1, 1], disabledFrames: [-1, 0, 0, 0], tabSize: { x: 390, y: 72 },
    notificationIconTemplate: { filename: 'PANEL\\Skorbis\\Stash_TabNotification' } },
  'PreviousSeasonToggleDisplay': { rect: { x: 1538, y: 65 } },
  'basicstash_container/gold_amount': { rect: { x: 626, y: 1562, width: 533, height: 48 } },
  'basicstash_container/gold_withdraw': { rect: { x: 576, y: 1562 } },
  'basicstash_container/grid': { rect: { x: 89, y: 229 }, cellCount: { x: 16, y: 12 } },
  'basicstash_container/SharedStashTabContainer/StashNavigation': { rect: { x: 524, y: 1417, width: 705, height: 93 } },
  'basicstash_container/SharedStashTabContainer/StashNavigation/CurrentSharedStashText': { rect: { x: 95, y: 13, width: 515, height: 64 } },
  'basicstash_container/SharedStashTabContainer/StashNavigation/StashRightArrow': { rect: { x: 612, y: 13, width: 64, height: 64 } },
  'advancedstash_horadriccube/horadriccube_grid': { rect: { x: 581, y: 795 }, cellCount: { x: 6, y: 6 } },
  'advancedstash_horadriccube/convert': { rect: { x: 814, y: 1445 } },
  'advancedstash_horadriccube/horadriccube_cover': { rect: { x: 582, y: 797 }, filename: 'PANEL\\Skorbis\\Stash_CubeCover' },
  'advancedstash_horadriccube/withdraw_button': { rect: { x: 692, y: 1587 }, textString: '@d2r:AdvancedStashWithdraw' },
};
// Socketables tab: gem + skull slots, 7 columns x 5 rows (x 906 + 104*col, y 232 + 98*row); columns diamond, emerald, ruby,
// topaz, amethyst, sapphire, skull; rows chipped .. perfect (vanilla codes, the amethyst's flawless is gzv).
const GEM_COLUMNS = [['gcw', 'gfw', 'gsw', 'glw', 'gpw'], ['gcg', 'gfg', 'gsg', 'glg', 'gpg'], ['gcr', 'gfr', 'gsr', 'glr', 'gpr'],
  ['gcy', 'gfy', 'gsy', 'gly', 'gpy'], ['gcv', 'gfv', 'gsv', 'gzv', 'gpv'], ['gcb', 'gfb', 'gsb', 'glb', 'gpb'],
  ['skc', 'skf', 'sku', 'skl', 'skz']];
// Materials tab: [code, x, y, tall]
const MATERIALS = [['pk1', 120, 242, 1], ['pk2', 224, 242, 1], ['pk3', 328, 242, 1], ['ua1', 1114, 242, 1], ['ua2', 1218, 242, 1],
  ['ua3', 1322, 242, 1], ['ua4', 1426, 242, 1], ['ua5', 1530, 242, 1], ['dhn', 120, 470], ['bey', 224, 470], ['mbr', 328, 470],
  ['xa1', 1114, 470], ['xa2', 1218, 470], ['xa3', 1322, 470], ['xa4', 1426, 470], ['xa5', 1530, 470], ['rvs', 120, 606],
  ['rvl', 224, 606], ['toa', 1114, 606], ['tes', 1218, 606], ['ceh', 1322, 606], ['bet', 1426, 606], ['fed', 1530, 606]];
// vanilla rune tab slots r01..r33 (the runes show on the Socketables tab, the old rune tab keeps its slots out of sight)
const RUNE_TAB = [[408, 278], [512, 282], [616, 280], [720, 280], [824, 280], [928, 280], [1032, 280], [1136, 280], [1240, 280],
  [408, 384], [512, 384], [616, 384], [720, 384], [824, 384], [928, 384], [1032, 384], [1136, 384], [1240, 384],
  [408, 488], [512, 488], [616, 488], [720, 488], [824, 488], [928, 488], [1032, 488], [1136, 488], [1240, 488],
  [408, 592], [512, 592], [1136, 592], [1240, 592], [408, 698], [1240, 694]];
const runeCode = (i) => 'r' + String(i + 1).padStart(2, '0');

function stashGrid() {
  const L = D2RMM.readJson(STASH_PATH);
  if (findChild(L, 'SkorbisSideBarTopL')) {
    console.warn('Stash 16x12: already changed, skipped.');
    return;
  }
  const tabs = findChild(L, 'BankTabs');
  const p = keyPrefix(tabs && tabs.fields && tabs.fields.textStrings ? String(tabs.fields.textStrings[0]) : '@');

  L.fields = L.fields || {};
  L.fields.rect = { x: 236, y: -857, width: 1750, height: 1713 };
  L.fields.backgroundFile = ['PANEL\\Skorbis\\Stash_Personal', 'PANEL\\Skorbis\\Stash_Shared',
    'PANEL\\Skorbis\\Stash_Socketables', 'PANEL\\Skorbis\\Stash_Materials'];

  const fields = Object.assign({}, STASH_FIELDS);
  GEM_COLUMNS.forEach((col, c) => col.forEach((code, r) => {
    fields['advancedstash_gems/' + code] = { rect: { width: 98, height: 98, x: 906 + 104 * c, y: 232 + 98 * r } };
  }));
  MATERIALS.forEach(([code, x, y, tall]) => {
    fields['advancedstash_materials/' + code] = { rect: { width: 98, height: tall ? 196 : 98, x: x, y: y } };
  });
  RUNE_TAB.forEach(([x, y], i) => { fields['advancedstash_runes/' + runeCode(i)] = { rect: { width: 98, height: 98, x: x, y: y } }; });
  let missing = 0;
  Object.keys(fields).forEach((path) => {
    const w = findPath(L, path);
    if (!w) { missing += 1; return; }
    w.fields = w.fields || {};
    Object.keys(fields[path]).forEach((f) => { w.fields[f] = JSON.parse(JSON.stringify(fields[path][f])); });
  });
  if (missing > 0) console.warn('Stash 16x12: ' + missing + ' widgets not found (another mod changed the stash?).');
  // the cage in the Socketables/Materials art is 6x6; without "Horadric Cube 6x6" the vanilla 3x4 cube sits in its top-left
  const cubeInStash = findPath(L, 'advancedstash_horadriccube/horadriccube_grid');
  if (cubeInStash && cubeInStash.fields && !config.cubeGrid) cubeInStash.fields.cellCount = { x: 3, y: 4 };

  if (tabs && tabs.fields) tabs.fields.textStrings = [p + 'personal', p + 'shared', p + 'tabSocketables', p + 'materials'];
  const hinge = findChild(L, 'LeftHinge');
  L.children.splice(hinge ? L.children.indexOf(hinge) + 1 : 3, 0, JSON.parse(JSON.stringify(SIDEBAR_TOP)), ...slotFrames('SkSlotFrame', 1488));

  // Socketables: rune slots in the gems container (left 7x5 block), column by column like the gems (El, Eld, Tir, Nef, Eth down
  // the first column ... Jah, Cham, Zod in the 7th). Slots belong to item codes, not tabs.
  const gems = findChild(L, 'advancedstash_gems');
  if (gems) {
    gems.children = gems.children || [];
    for (let i = 0; i < 33; i++) {
      const code = runeCode(i);
      if (gems.children.find((c) => c && c.name === 's_' + code)) continue;
      gems.children.push({ type: 'AdvancedStashSlotWidget', name: 's_' + code,
        fields: { rect: { width: 98, height: 98, x: 120 + 104 * Math.floor(i / 5), y: 232 + 98 * (i % 5) }, itemCode: code } });
    }
  }
  D2RMM.writeJson(STASH_PATH, L);

  INVENTORY_TABLES.forEach((t) => growGrid(t, 'Stash 16x12', (r) => r.class === 'Big Bank Page 1' || r.class === 'Big Bank Page2', 16, 12));
  addStrings({ tabSocketables: 'Socketables' });
  ['stash_personal', 'stash_shared', 'stash_socketables', 'stash_materials', 'stash_tabs4',
    'stash_tabnotification', 'stash_cubecover', 'stash_sidebartop'].forEach(copyArt);
}

// ---- Stash search + shared pages. Adds the widgets to
// the stash panel; the plugin (stash_search.cpp) fills, places and shows them - its constants must match the positions here.
// Coordinates = stash panel units (grid x 89 y 229, cell 98). Art: tools/gen_stash_art.py (ss_* sprites at draw size).
//   B (stash): Personal tab = search bar in the empty page-bar slot, results open upward; Shared tab = belt arrow on the page
//      bar -> pop-up: search box above the bar, results upward, page cells while nothing is typed.
//   Dimming: black pieces over the items that do not match, in 4 layers (strength).
// Design of the page grid: Unique OC (our own layout, none of his art); the found-item marker effects are his code
// (plugin: selection_fx.cpp, with credit).
const DIM_ALPHA = [40, 50, 103, 175];   // dimming layers (stash_search.cpp DimAlpha)
// result list (stash_search.cpp LRowsN, LHeadN, LUN, XPoolN): 16 rows, 16 headings, 32 underlines; pools per list colour
const SL = { ROWS: 16, HEADS: 16, U: 32, POOL: [48, 24, 40, 24, 24, 32, 48, 48, 24, 96, 96, 24, 40, 96] };   // orange 48 (16 rune rows = 32 pieces)
let stashSearchParts = null;   // the same widgets go into the stash of the controller (padStashSearch)
function stashSearch() {
  const L = D2RMM.readJson(STASH_PATH);
  if (findChild(L, 'SsBar')) {
    console.warn('Stash search: already present, skipped.');
    return;
  }
  const P = 'PANEL\\Skorbis\\';
  const rgb = (c, a) => ({ r: c[0], g: c[1], b: c[2], a: a === undefined ? 255 : a });
  const st = (size, color, h, face) => ({ pointSize: size, fontColor: color, fontFace: face || 'Formal', alignment: { h: h || 'left', v: 'center' },
    dropShadow: '$DefaultDropShadow', spacing: '$ReducedSpacing', options: { lineWrap: false } });
  const text = (name, x, y, w, h, t, style) => ({ type: 'TextBoxWidget', name: name,
    fields: Object.assign({ rect: { x: x, y: y, width: w, height: h }, style: style, visible: false }, t ? { text: t } : {}) });
  const img = (name, x, y, file) => ({ type: 'ImageWidget', name: name, fields: { rect: { x: x, y: y }, filename: P + file, visible: false } });
  const rect = (name, x, y, w, h, c, a) => ({ type: 'RectangleWidget', name: name,
    fields: { rect: { x: x, y: y, width: w, height: h }, color: [c[0] / 255, c[1] / 255, c[2] / 255, a === undefined ? 1 : a / 255], visible: false } });
  const tip = (name, x, y, w, h) => ({ type: 'FocusableWidget', name: name, fields: { rect: { x: x, y: y, width: w, height: h }, tooltipString: ' ',
    tooltipStyle: { fontStyle: { options: { newlineHandling: 'standard' } } }, visible: false } });
  const GOLD = '$FontColorGoldYellow', WHITE = '$FontColorWhite', GREY = '$FontColorGray', ORANGE = '$FontColorOrange';
  const PH = rgb([120, 120, 120]);
  // quality colours, plugin order: normal, inferior, magic, rare, set, unique (+ runewords), crafted
  // list colours (plugin order): normal, inferior, magic, rare, set, unique (+ runewords), crafted, detail grey, separator,
  // match blue (Ctrl range-roll blue 130,197,255), match orange, red (worldstone shards etc.), page gold, match purple
  const SL_COLOURS = [WHITE, rgb([170, 170, 170]), '$FontColorBlue', '$FontColorYellow', '$FontColorGreen', GOLD, ORANGE,
    rgb([175, 175, 175]), rgb([110, 100, 80]), rgb([130, 197, 255]), ORANGE, '$FontColorRed', GOLD, rgb([190, 100, 255])];
  // the search colours: name suffix, underline, marked row tint + lines, its arrow (plugin ColKey)
  const SEARCH = [['O', [255, 168, 0], [46, 28, 8], [112, 74, 26], 'sl_sel_arrow_o'], ['B', [130, 197, 255], [12, 26, 48], [40, 72, 112], 'sl_sel_arrow'],
    ['P', [190, 100, 255], [32, 14, 50], [84, 44, 118], 'sl_sel_arrow_p']];
  const c = [];
  // dimming while searching: the plugin lays these black pieces over everything but the matching items (stash_search.cpp DimPiece;
  // pieces without gaps - the game's item tooltip is see-through and bright gaps would show as lines). A widget's colour is fixed,
  // so "Dim strength" = which of the 4 layers are on.
  DIM_ALPHA.forEach((a, l) => { for (let i = 0; i < 160; i++) c.push(rect('SsDim' + l + '_' + i, 0, 0, 10, 10, [0, 0, 0], a)); });
  // B: belt arrow (Shared tab) + Personal tab search bar
  c.push(img('SsBelt', 641, 1407, 'ss_belt'));
  c.push(img('SsBar', 528, 1413, 'ss_bar'));
  // search boxes (Personal bar, pop-up, grid): Exocet 26 like the page bar; typed text in the search colour (O orange / B blue / P purple)
  const exb = (size, color, h) => ({ pointSize: size, fontColor: color, fontFace: 'Exocet', alignment: { h: h || 'left', v: 'center' },
    dropShadow: '$DefaultDropShadow', options: { lineWrap: false } });
  const HLB = rgb([130, 197, 255]), HLP = rgb([190, 100, 255]);
  // an own search colour (not orange, blue or purple): letters, lines and the marked row are pictures too, pools ending in K
  const letters = (name, n, file) => { for (let i = 0; i < n; i++) c.push(img(name + i, 0, 0, file || 'nl26_41')); };
  c.push(text('SsBarG', 585, 1433, 540, 58, 'Search Items...', exb(26, PH)));
  c.push(text('SsBarTO', 585, 1433, 540, 58, '', exb(26, ORANGE)));
  c.push(text('SsBarTB', 585, 1433, 540, 58, '', exb(26, HLB)));
  c.push(text('SsBarTP', 585, 1433, 540, 58, '', exb(26, HLP)));
  letters('SsBarK', 32);
  c.push(text('SsBarX', 1136, 1433, 40, 58, 'x', exb(26, rgb([200, 200, 200]), 'center')));
  // Shared tab pop-up: search box
  // 663 x 70 right above the page bar (sp_box = the grid box look); typed = the result list (Sl*) grows up from it; nothing typed =
  // "Pages with notes or items" as page cells (sp_cell 208 x 112, 4 x 4, number + note in the page colour, grey item count) on the
  // list background. Placed by the plugin (stash_search.cpp PBox*, PC*).
  c.push(img('SsPIn', 544, 1335, 'sp_box'));
  c.push(text('SsPInG', 562, 1335, 585, 70, 'Search Stash...', exb(26, PH)));
  c.push(text('SsPInTO', 562, 1335, 585, 70, '', exb(26, ORANGE)));
  c.push(text('SsPInTB', 562, 1335, 585, 70, '', exb(26, HLB)));
  c.push(text('SsPInTP', 562, 1335, 585, 70, '', exb(26, HLP)));
  letters('SsPInK', 32);
  c.push(text('SsPInX', 1157, 1335, 40, 70, 'x', exb(26, rgb([200, 200, 200]), 'center')));
  // Stash Navigation > Shared Page Grid: the gap
  // between Stash and Inventory. Search box 465 x 70 at 1745,190; cells 150 x 131, pitch 151 x 132, 3 x 11 from 1745,262 (last row
  // flush with the stash bottom 1713; all 6 units UP = box 184, cells from 256, bottom 1707 =
  // the stash frame's bottom line, measured in game); thin scroll bar at 2200 (all 8 units left, even gaps to both windows). All text Exocet pointSize 26
  // = the page bar "Page 36 / 99". A text box has one colour -> gold and grey as text, other colours in letters (number + note in
  // the page colour, default page-bar gold). Design: Unique OC's Stash Page Grid (look only, none of his code or art).
  const SG = { X: 1745, Y: 256, CW: 150, CH: 131, PX: 151, PY: 132, N: 33, ROWS: 12 };
  const ex = (size, color, h) => ({ pointSize: size, fontColor: color, fontFace: 'Exocet', alignment: { h: h || 'center', v: 'center' },
    dropShadow: '$DefaultDropShadow', options: { lineWrap: false } });
  c.push({ type: 'FocusableWidget', name: 'SgCatch', fields: { rect: { x: -6000, y: 180, width: 471, height: 1527 }, visible: false } });   // the plugin puts it under the grid; hidden it would still take clicks
  c.push(img('SgBox', 1745, 184, 'sg_box'));
  c.push(text('SgBoxG', 1763, 184, 420, 70, 'Search Pages...', ex(26, PH, 'left')));
  c.push(text('SgBoxTO', 1763, 184, 400, 70, '', ex(26, ORANGE, 'left')));
  c.push(text('SgBoxTB', 1763, 184, 400, 70, '', ex(26, HLB, 'left')));
  c.push(text('SgBoxTP', 1763, 184, 400, 70, '', ex(26, HLP, 'left')));
  letters('SgBoxK', 32);
  c.push(text('SgBoxX', 2164, 184, 40, 70, 'x', ex(26, rgb([200, 200, 200]), 'center')));
  for (let i = 0; i < SG.N; i++) c.push(img('SgCell' + i, 0, 0, 'sg_cell'));
  // a page with no items and no note fades out (black over the cell)
  for (let i = 0; i < SG.N; i++) c.push(rect('SgFade' + i, 0, 0, 142, 123, [0, 0, 0], 150));
  c.push(rect('SgCurF', 0, 0, 138, 119, [120, 92, 50], 110));
  c.push(rect('SgHov', 0, 0, 138, 119, [255, 235, 190], 26));
  for (let i = 0; i < SG.N; i++) c.push(img('SgM' + i, 0, 0, 'sg_match'));
  c.push(img('SgCurB', 0, 0, 'sg_cur'));
  c.push(rect('SgGr', 2200, 256, 10, 1451, [20, 18, 14]));
  c.push(rect('SgKn', 2202, 256, 6, 100, [199, 179, 119]));
  // numbers + notes in gold and grey are text; every other colour is written with letters that are pictures (plugin LetterText, tools/gen_note_letters.py)
  for (let i = 0; i < 48; i++) c.push(text('SgNG' + i, 0, 0, 150, 44, '', ex(26, GOLD, 'center')));
  for (let i = 0; i < 36; i++) c.push(text('SgNY' + i, 0, 0, 150, 44, '', ex(26, rgb([110, 110, 110]), 'center')));
  for (let i = 0; i < 16; i++) c.push(text('SgSG' + i, 0, 0, 150, 40, '', ex(21, GOLD, 'center')));
  letters('SgK', 440);
  for (let i = 0; i < SG.N; i++) c.push(text('SgCnt' + i, 0, 0, 150, 28, '', ex(18, rgb([150, 150, 150]), 'center')));   // grey item count
  // result list (one for the grid box, the Personal bar and the pop-up):
  // black 75 % background, game item-hover green (fill 9,28,6 + lines 20,38,16, measured in game), headings + dividers,
  // underlines under the matched part, a tooltip catcher per row (hover = item text). Text pools follow (SgL notes, SlX).
  // background = black 75 % pictures (sl_bg_<w>_<h>: 15 x 100 high + one each of 64..1, stacked to the exact height); a
  // rectangle would let the stash grid take the hover (no item text on the rows)
  [1116, 880].forEach((w) => {
    for (let i = 0; i < 15; i++) c.push(img('SlB' + w + '_100_' + i, 0, 0, 'sl_bg_' + w + '_100'));
    [64, 32, 16, 8, 4, 2, 1].forEach((h) => c.push(img('SlB' + w + '_' + h, 0, 0, 'sl_bg_' + w + '_' + h)));
  });
  // pop-up page cells: AFTER the list background (they lie on it; before it they would show dimmed)
  for (let i = 0; i < 16; i++) c.push(img('SpCell' + i, 0, 0, 'sp_cell'));
  c.push(rect('SsPHov', 0, 0, 188, 100, [255, 235, 190], 26));
  c.push(img('SpCur', 0, 0, 'sp_cur'));
  c.push(rect('SpGr', 0, 0, 6, 100, [40, 36, 28]));
  c.push(rect('SpKn', 0, 0, 6, 40, [199, 179, 119]));
  for (let i = 0; i < 16; i++) c.push(text('SpNG' + i, 0, 0, 208, 40, '', ex(26, GOLD, 'center')), text('SpSG' + i, 0, 0, 208, 36, '', ex(21, GOLD, 'center')));
  letters('SpK', 272);
  c.push(text('SsPHint', 0, 0, 190, 38, '', ex(21, PH, 'right')));   // "16 of 99" beside the heading
  for (let i = 0; i < 16; i++) c.push(text('SpCnt' + i, 0, 0, 208, 32, '', ex(18, rgb([150, 150, 150]), 'center')));
  c.push(rect('SlHov', 0, 0, 880, 51, [9, 28, 6]));
  ['T', 'B', 'L', 'R'].forEach((k) => c.push(rect('SlHov' + k, 0, 0, 2, 2, [20, 38, 16])));
  // the marked item's row in the search colour: tint + lines, small arrow in front (row indented by the plugin)
  SEARCH.forEach(([key, , tint, line, arrow]) => {
    c.push(rect('SlSel' + key, 0, 0, 880, 51, tint));
    ['T', 'B', 'L', 'R'].forEach((k) => c.push(rect('SlSel' + key + k, 0, 0, 2, 2, line)));
    c.push(img('SlSel' + key + 'A', 0, 0, arrow));
  });
  letters('SlSelK', 12, 'sl_row_512');
  c.push(rect('SlGr', 0, 0, 6, 100, [40, 36, 28]));
  c.push(rect('SlKn', 0, 0, 6, 40, [199, 179, 119]));
  for (let i = 0; i < SL.HEADS; i++) {
    c.push(text('SlH' + i, 0, 0, 600, 38, '', ex(21, GOLD, 'left')));
    c.push(rect('SlDiv' + i, 0, 0, 600, 2, [110, 92, 52], 150));
  }
  c.push(text('SlNone', 0, 0, 600, 51, '', ex(21, PH, 'left')));
  for (let i = 0; i < 20; i++) c.push(text('SgLG' + i, 0, 0, 300, 51, '', ex(26, GOLD, 'left')));
  letters('SgLK', 288);
  // list text pools (plugin XPoolN): quality colours, detail grey, separator, match blue / orange, red, gold, match purple
  SL_COLOURS.forEach((col, k) => {
    for (let i = 0; i < SL.POOL[k]; i++) c.push(text('SlX' + k + '_' + i, 0, 0, 300, 51, '', ex(26, col, 'left')));
  });
  SEARCH.forEach(([key, line]) => { for (let i = 0; i < SL.U; i++) c.push(rect('SlU' + key + '_' + i, 0, 0, 40, 2, line)); });
  letters('SlMK', 480);
  letters('SlUK', 96, 'sl_ln_4');
  for (let i = 0; i < SL.ROWS; i++) c.push(tip('SlTip' + i, 0, 0, 880, 51));
  // preview box: the hovered item's tooltip text (colour codes kept), black 75 %, beside the list (sized by the plugin)
  c.push(rect('SlPvBg', 0, 0, 600, 400, [0, 0, 0], 230));
  // its own text pools on top of its background (quality colours 0..6 + red), so it can lie over the list
  SL_COLOURS.slice(0, 7).concat(['$FontColorRed']).forEach((col, k) => {
    for (let i = 0; i < 48; i++) c.push(text('SlPv' + k + '_' + i, 0, 0, 300, 51, '', ex(26, col, 'left')));
  });
  // the matched part inside the preview: search colour text (bold = 2 copies) + underline
  SEARCH.forEach(([key, line]) => {
    for (let i = 0; i < 48; i++) c.push(text('SlPvH' + key + '_' + i, 0, 0, 300, 51, '', ex(26, rgb(line), 'left')));
    for (let i = 0; i < 24; i++) c.push(rect('SlPvU' + key + '_' + i, 0, 0, 40, 2, line));
  });
  letters('SlPvK', 288);
  letters('SlPvUK', 72, 'sl_ln_4');
  c.push(text('SlPv', 0, 0, 600, 400, '', { pointSize: 26, fontColor: WHITE, fontFace: 'Exocet', alignment: { h: 'center', v: 'center' },
    dropShadow: '$DefaultDropShadow', options: { lineWrap: false, newlineHandling: 'standard' } }));
  // page notes: the colour window (shared/plugin/colour_window.h, the same as in Options > Extensions) with the page cell and the note where that one
  // has before / now. It waits far left; the red pictures get their colour from the plugin.
  const NX = -6000, small = (name, x, y, t) => text(name, NX + x, y, 440, 42, t, ex(21, GOLD, 'left')), mid = (name, x, y, w, h, color, align) => text(name, NX + x, y, w, h, '', ex(26, color, align));
  c.push(img('CpBg', NX, 0, 'set_cp_bg'));
  c.push(text('CpTitle', NX + 20, 8, 1020, 66, '', ex(34, GOLD, 'center')));
  c.push(small('CpGame', 34, 84, "The game's colours"), small('CpMore', 34, 284, 'More colours'), small('CpOwn', 500, 84, 'Own colour'), mid('CpName', 34, 488, 440, 50, WHITE, 'left'));
  ['R', 'G', 'B'].forEach((t, k) => {
    const cy = 163 + k * 66;
    c.push(text('CpCh' + k, NX + 500, cy - 24, 40, 48, t, ex(26, GOLD, 'left')));
    c.push(img('CpBase' + k, NX + 566, cy - 11, 'set_cp_bar'), img('CpRamp' + k, NX + 566, cy - 11, 'set_cp_ramp'), img('CpKnob' + k, NX + 566, cy - 20, 'set_cp_knob'));
    c.push(mid('CpNum' + k, 940, cy - 21, 98, 42, WHITE, 'center'));
  });
  c.push(img('SsNCell', 0, 0, 'sg_cell'), img('SsNCur', 0, 0, 'sg_cur'), img('SsNBox', 0, 0, 'set_cp_field'));
  c.push(text('SsNLabel', 0, 0, 300, 42, 'Note', ex(21, GOLD, 'left')), text('SsNHint', 0, 0, 328, 70, 'Type a note...', ex(26, PH, 'left')));
  c.push(img('CpBtnHi', NX + 500, 490, 'set_cp_btn'));
  ['Clear', 'Cancel', 'Save'].forEach((t, i) => c.push(text('CpBtn' + i, NX + 500 + i * 180, 490, 166, 46, t, ex(26, WHITE, 'center'))));
  c.push(img('CpSel', NX, 0, 'set_cp_sel'), img('CpHov', NX, 0, 'set_cp_hov'));
  letters('SsNK', 44);
  L.children.push(...c);
  stashSearchParts = c;
  D2RMM.writeJson(STASH_PATH, L);
  [1116, 880].forEach((w) => [100, 64, 32, 16, 8, 4, 2, 1].forEach((h) => copyArt('sl_bg_' + w + '_' + h)));
  ['set_cp_bg', 'set_cp_sel', 'set_cp_hov', 'set_cp_bar', 'set_cp_ramp', 'set_cp_knob', 'set_cp_btn', 'set_cp_field', 'sl_sel_arrow', 'sl_sel_arrow_o', 'sl_sel_arrow_p', 'sl_sel_arrow_r', 'sl_ln_v', 'ss_bar', 'ss_belt', 'sg_box', 'sg_cell', 'sg_cur', 'sg_match',
    'sp_box', 'sp_cell', 'sp_cur'].forEach(copyArt);
  for (let code = 33; code < 127; code++) ['nl26_', 'nl21_'].forEach((name) => copyArt(name + code.toString(16)));
  copyOwnLines();
}

// ---------------------------------------------------------------------------------------
// HUD: Belt Notches + Orb Values; grids: Item Quantity. The plugin places and fills these widgets.
// ---------------------------------------------------------------------------------------
const HUD_PANEL_PATH = 'global\\ui\\layouts\\hudpanelhd.json';

// Widget anywhere below node by name (depth first).
function findDeep(node, name) {
  if (!node) return null;
  if (node.name === name) return node;
  for (const c of node.children || []) {
    const f = findDeep(c, name);
    if (f) return f;
  }
  return null;
}

// Belt Notches: 16 image widgets SkNotch00-15 right after the Belt; sprites notch_<dot|barh|barv>_<fill|ring> / _other / _empty
// (tools/gen_notch_sprites.py), the plugin picks one per slot.
// Feature: skill key bar, 6 per row. With "Display Active Skill Bindings" on, the game draws the bound skills in a row above
// the HUD (HUDPanelHD: skillsOnRow per row, more rows go UP; SkillBindTemplate = where the row starts, x 690, 0.9 scale =
// 117 units per button). Vanilla 13 per row runs into the Status HUD; 6 per row from the game's own start leaves a gap
// (Skorbis 2026-12-09; 7 per row from the life-orb mirror x 641 was tried first). The start stays the game's.
function skillKeyBar() {
  const L = D2RMM.readJson(HUD_PANEL_PATH);
  if (!L.fields) {
    console.warn('Skill key bar: hudpanelhd.json has no fields - left as it is.');
    return;
  }
  L.fields.skillsOnRow = 6;
  D2RMM.writeJson(HUD_PANEL_PATH, L);
}

function beltNotches() {
  for (const s of ['dot', 'barh', 'barv']) {
    copyArt('notch_' + s + '_other');
    copyArt('notch_' + s + '_empty');
    copyArt('notch_' + s + '_fill');   // red: the plugin gives them the colour of the setting
    copyArt('notch_' + s + '_ring');
  }
  const L = D2RMM.readJson(HUD_PANEL_PATH);
  L.children = (L.children || []).filter((w) => !(w.name || '').startsWith('SkNotch'));
  const at = L.children.findIndex((w) => w.name === 'Belt');
  const notches = [];
  for (let i = 0; i < 16; i++) {
    notches.push({
      type: 'ImageWidget',
      name: 'SkNotch' + String(i).padStart(2, '0'),
      fields: { rect: { x: -2000, y: 0 }, filename: 'PANEL\\Skorbis\\Notch_Dot_Empty' },
    });
  }
  if (at < 0) console.warn('Belt notches: no Belt in hudpanelhd.json - notches added at the end.');
  L.children.splice(at < 0 ? L.children.length : at + 1, 0, ...notches);
  D2RMM.writeJson(HUD_PANEL_PATH, L);
}

// Game Timer: one more line in the map text (HUDWarnings stacks its children): below the game's gold text, above the terror zone
// lines. Same look as InfoText. Hidden until the plugin fills it.
const HUD_WARNINGS_PATH = 'global\\ui\\layouts\\hudwarningshd.json';

function gameTimer() {
  const L = D2RMM.readJson(HUD_WARNINGS_PATH);
  L.children = (L.children || []).filter((w) => w.name !== 'SkGameTimerWrapper');
  const at = L.children.findIndex((w) => w.name === 'InfoTextWrapper');
  if (at < 0) { console.warn('Game timer: InfoTextWrapper not found in hudwarningshd.json - left out.'); return; }
  L.children.splice(at + 1, 0, {
    type: 'LayoutItemWidget', name: 'SkGameTimerWrapper',
    // the game leaves one empty line (39) below its gold text: the timer stands in it, the empty line comes after the timer
    fields: { minHeight: 38, marginRight: 12, marginTop: -51, marginBottom: 51 },
    children: [{
      type: 'TextBoxWidget', name: 'SkGameTimer',
      fields: {
        fitToText: true, visible: false,
        style: {
          pointSize: '$MediumFontSize', fontColor: '$FontColorGoldYellow',
          alignment: { v: 'top', h: 'right' }, options: { newlineHandling: 'standard' }, spacing: { kerning: 0.9 },
        },
      },
    }],
  });
  D2RMM.writeJson(HUD_WARNINGS_PATH, L);
}

// Automap + Game Info: room for the map in the map text (the panel stacks its children by their height; invisible ones take no
// room) and two text boxes: SkMapInfo above the map, SkMapBelow for the rest. They are invisible until the plugin fills them.
// The game's own text box goes into a plain widget: the plugin reads it and hides that widget (the game shows the box itself again
// in every frame).
function smallMap() {
  const L = D2RMM.readJson(HUD_WARNINGS_PATH);
  L.children = (L.children || []).filter((w) => !['SkMapSpaceTop', 'SkMapSpaceMid', 'SkMapInfoWrapper', 'SkMapBelowWrapper', 'SkMapSide'].includes(w.name));
  const at = L.children.findIndex((w) => w.name === 'InfoTextWrapper');
  if (at < 0) { console.warn('Automap: InfoTextWrapper not found in hudwarningshd.json - left out.'); return; }
  const space = (name) => ({ type: 'Widget', name, fields: { visible: false, rect: { x: 0, y: 0, width: 600, height: 600 } } });
  const text = (name, margins) => ({
    type: 'LayoutItemWidget', name: `${name}Wrapper`,
    fields: { visible: false, marginRight: 12, marginTop: -12, ...margins },
    children: [{
      type: 'TextBoxWidget', name,
      fields: {
        fitToText: true, visible: false,
        style: {
          pointSize: '$MediumFontSize', fontColor: '$FontColorGoldYellow',
          alignment: { v: 'top', h: 'right' }, options: { newlineHandling: 'standard' }, spacing: { kerning: 0.9 },
        },
      },
    }],
  });
  L.children.splice(at, 1, text('SkMapInfo'), space('SkMapSpaceMid'), text('SkMapBelow', { minHeight: 50, marginBottom: 12 }),
    { type: 'Widget', name: 'SkMapGameText', fields: { rect: { x: 0, y: 0, width: 600, height: 156 } }, children: [L.children[at]] });
  L.children.unshift(space('SkMapSpaceTop'));
  const at0 = L.fields && L.fields.rect;   // the text ends where the map and the Mini Views end, 13 pixels (at 1440 high) from the right edge
  if (at0 && typeof at0.x === 'number') at0.x = Math.max(at0.x, -7);
  mapSide(L);
  D2RMM.writeJson(HUD_WARNINGS_PATH, L);
}

// The terror zone lines and the warnings (hostile player, worn gear, low ammo): each one goes into a small holder that the plugin moves,
// below the map text or to the left of the small map. The game stacks only the panel's own children, so it leaves these alone.
// The places here are the ones without the plugin.
function mapSide(L) {
  const has = (w, name) => w.name === name || (w.children || []).some((c) => has(c, name));
  const holders = [];
  for (const [name, inside, y] of [['Zone', 'TerrorZoneInfoText', 0], ['Hostile', 'HostileWarning', 640], ['Gear', 'DurabilityWarning', 160], ['Ammo', 'QuantityWarning', 480]]) {
    const at = L.children.findIndex((w) => has(w, inside));
    if (at < 0) { console.warn(`Automap: ${inside} not found in hudwarningshd.json - it stays where it is.`); continue; }
    holders.push({ type: 'Widget', name: `SkMapSide${name}`, fields: { rect: { x: -200, y, width: 1, height: 1 } }, children: L.children.splice(at, 1) });
  }
  if (holders.length > 0) L.children.push({ type: 'Widget', name: 'SkMapSide', fields: { rect: { x: 0, y: 0, width: 1, height: 1 } }, children: holders });
}

// XP Bar: marks + plates (one sprite, tools/gen_xp_marks.py), the numbers 10-90 over the knobs of the game's bar art and a hover
// area with the plugin's tooltip. Everything starts hidden / outside the screen: without the plugin the bar is the game's own.
function xpBar() {
  copyArt('xp_marks');
  const L = D2RMM.readJson(HUD_PANEL_PATH);
  L.children = (L.children || []).filter((w) => !(w.name || '').startsWith('SkXp'));
  const at = L.children.findIndex((w) => w.name === 'ExpBar');
  if (at < 0) { console.warn('XP bar: ExpBar not found in hudpanelhd.json - left out.'); return; }
  const add = [{ type: 'ImageWidget', name: 'SkXpMarks', fields: { rect: { x: 694, y: 205 }, filename: 'PANEL\\Skorbis\\Xp_Marks', visible: false } }];
  for (let i = 1; i <= 9; i++) {
    add.push({
      type: 'TextBoxWidget', name: 'SkXpNum' + i,
      fields: {
        rect: { x: Math.round(694 + 148.5 + 153 * (i - 1)) - 40, y: 201, width: 80, height: 40 }, text: String(i * 10), visible: false,
        style: { pointSize: 24, fontColor: '$FontColorGoldYellow', alignment: { h: 'center', v: 'center' }, dropShadow: '$DefaultDropShadow' },
      },
    });
  }
  add.push({ type: 'FocusableWidget', name: 'SkXpTip', fields: { rect: { x: -6000, y: 214, width: 1530, height: 56 }, tooltipString: ' ', tooltipStyle: TIP_STYLE } });
  L.children.splice(at + 1, 0, ...add);
  D2RMM.writeJson(HUD_PANEL_PATH, L);
}

// Orb Values: two text boxes in the middle of each orb (after BallImage, so they draw over the liquid). The game's own
// "Life: x / y" line (ValueDisplay) stays in the layout; the plugin moves it out of sight.
function orbValues() {
  const L = D2RMM.readJson(HUD_PANEL_PATH);
  for (const name of ['HealthBall', 'ManaBall']) {
    const ball = findChild(L, name);
    if (!ball) { console.warn('Orb values: ' + name + ' not found in hudpanelhd.json'); continue; }
    ball.children = (ball.children || []).filter((w) => w.name !== 'SkorbisOrbValue' && w.name !== 'SkorbisOrbPercent');
    const box = (n, rect, size, color) => ({
      type: 'TextBoxWidget', name: n,
      fields: {
        rect: rect,
        style: {
          pointSize: size, fontColor: color,
          alignment: { h: 'center', v: 'center' },
          spacing: '$MinimumSpacing', dropShadow: '$DefaultDropShadow',
        },
      },
    });
    ball.children.push(box('SkorbisOrbPercent', { x: 0, y: 188, width: 348, height: 60 }, '$XLargeFontSize', '$FontColorGoldYellow'));
    ball.children.push(box('SkorbisOrbValue', { x: 0, y: 138, width: 348, height: 50 }, '$XMediumLargeFontSize', '$FontColorWhite'));
  }
  D2RMM.writeJson(HUD_PANEL_PATH, L);
}

// Item Quantity: a pool of text boxes in each item grid (SkQty<grid><nn>) + SkQtyE00-01 beside the inventory's hand slots,
// parked out of sight until the plugin uses them.
function qtyPool(grid, prefix, count) {
  grid.children = (grid.children || []).filter((w) => !(w.name || '').startsWith('SkQty'));
  for (let i = 0; i < count; i++) {
    grid.children.push({
      type: 'TextBoxWidget',
      name: prefix + String(i).padStart(2, '0'),
      fields: {
        rect: { x: -2000, y: 0, width: 90, height: 40 },
        style: {
          pointSize: '$MediumFontSize', fontColor: '$FontColorWhite',
          alignment: { h: 'right', v: 'bottom' },
          dropShadow: { shadowColor: { r: 0, g: 0, b: 0, a: 230 }, offset: { x: 3, y: 3 } },
        },
      },
    });
  }
}

function itemQuantity() {
  for (const [path, grids] of [
    [INV_ORIG, [['grid', 'SkQtyI', 24]]],
    [INV_EXP, [['grid', 'SkQtyI', 24]]],
    [STASH_PATH, [['grid', 'SkQtyS', 40], ['horadriccube_grid', 'SkQtyC', 16]]],
    [CUBE_PATH, [['grid', 'SkQtyX', 16]]],
  ]) {
    const L = D2RMM.readJson(path);
    let done = 0;
    for (const [gname, prefix, count] of grids) {
      const g = findDeep(L, gname);
      if (!g) { console.warn('Item quantity: no ' + gname + ' in ' + path); continue; }
      qtyPool(g, prefix, count);
      done++;
    }
    // equipped hand slots (plugin option [item_quantity] equipped): two boxes in the inventory panel itself
    if (path === INV_ORIG || path === INV_EXP) {
      qtyPool(L, 'SkQtyE', 2);
      done++;
    }
    if (done) D2RMM.writeJson(path, L);
  }
}

// Mini Views: see-through copies of the Charm Inventory of the QoL Bundle (far left, in the size picked there) + the Belt above it and of the Inventory + Horadric Cube
// (far right) at the screen edges. Per view v = C charm, B belt, I inventory, X cube: SkMv<v>Fill / Grid / Frame / Veil images, SkMv<v>T##
// item backgrounds (not the belt), SkMv<v>P## item pictures, SkMv<v>Lbl label; the plugin places them and picks the sprites
// (tools/gen_miniview_sprites.py; the "Tiles" belt: tools/gen_belt_signs.py). The pools go into HUDPanel (first children = under
// every HUD part) and into our own loader panel skorbis-ui-bundle/MiniViews: priority -50 = above the automap (-110), below the
// windows (0..10) and their side art (-1), root anchor + rect = HUDPanelHD's, so the plugin's HUD-unit rects fit both parents.
const MINI_VIEWS = [['C', 120, true, 'left'], ['B', 16, false, 'left'], ['I', 60, true, 'right'], ['X', 36, true, 'right']];
const MINI_SPRITE_VIEWS = ['charm_5x4', 'charm_10x4', 'charm_6x6', 'charm_10x6', 'charm_10x8', 'charm_10x12', 'inv', 'cube', 'belt1', 'belt2', 'belt3', 'belt4'];
const MINI_QUALITIES = ['unique', 'set', 'rare', 'magic', 'crafted', 'normal'];
const MINI_PANEL_PATH = 'global\\ui\\layouts\\skorbis-ui-bundle\\MiniViewshd.json';
function miniViews() {
  MINI_SPRITE_VIEWS.forEach((v) => {
    copyArt('minigrid_' + v);
    copyArt('minigrid_own_' + v);   // frame in an own colour: black frame here, a red one over it that gets the colour
    copyArt('miniframe_' + v);
    copyArt('miniveil_' + v);
    [4, 6, 7, 8, 9, 10].forEach((a) => copyArt('minifill_' + v + '_' + a));
  });
  for (let w = 1; w <= 2; w++) {
    for (let h = 1; h <= 4; h++) {
      copyArt('minitint_' + w + 'x' + h);
      MINI_QUALITIES.forEach((q) => copyArt('minitile_' + q + '_' + w + 'x' + h));
    }
  }
  if (!config.beltNotches) {   // the "Tiles" belt: a grey dot for what is no potion and no scroll
    copyArt('notch_dot_other');
  }
  ['hp1', 'hp2', 'hp3', 'hp4', 'hp5', 'mp1', 'mp2', 'mp3', 'mp4', 'mp5', 'rvs', 'rvl', 'yps', 'wms', 'vps', 'tsc', 'isc'].forEach((code) => copyArt('belt_sign_' + code));
  const img = (name) => ({ type: 'ImageWidget', name: name, fields: { rect: { x: -4000, y: 0 }, filename: 'PANEL\\Skorbis\\MiniFill_cube_10' } });
  const two = (i) => String(i).padStart(2, '0');
  const mini = [];
  MINI_VIEWS.forEach(([v, count, tint, side]) => {
    mini.push(img('SkMv' + v + 'Fill'), img('SkMv' + v + 'Grid'), img('SkMv' + v + 'Frame'));
    if (tint) for (let i = 0; i < count; i++) mini.push(img('SkMv' + v + 'T' + two(i)));
    for (let i = 0; i < count; i++) mini.push(img('SkMv' + v + 'P' + two(i)));
    mini.push(img('SkMv' + v + 'Veil'));   // ImageWidget ignores tint alpha -> a dark veil widget over the pictures
    const label = (name, h) => ({
      type: 'TextBoxWidget', name: name,
      fields: {
        rect: { x: -4000, y: 0, width: 700, height: 44 },
        style: {
          pointSize: '$MediumFontSize', fontColor: '$FontColorGoldYellow',
          alignment: { h: h, v: 'bottom' }, dropShadow: '$DefaultDropShadow',
        },
      },
    });
    mini.push(label('SkMv' + v + 'Lbl', side));
    if (v === 'B') mini.push(label('SkMvBLblR', 'right'));   // the Belt label when "Belt side" is Right
  });
  const L = D2RMM.readJson(HUD_PANEL_PATH);
  L.children = (L.children || []).filter((w) => !(w.name || '').startsWith('SkMv'));
  L.children.unshift(...mini);
  D2RMM.writeJson(HUD_PANEL_PATH, L);
  D2RMM.writeJson(MINI_PANEL_PATH, {
    type: 'Panel', name: 'skorbis-ui-bundle/MiniViews',
    fields: { priority: -50, anchor: { x: 0.5, y: 1 }, rect: { x: -1454, y: -412, width: 2952, height: 764 } },
    children: JSON.parse(JSON.stringify(mini)),
  });
}

// Feature: Status HUD - the plugin's own loader panel skorbis-ui-bundle/BuffHud (Buff HUD 1.1.0 by MindH1ve, MIT; same panel /
// grid / slot names). 8 x 4 slots, slot 00 next to the mana orb, filling leftwards then upwards. Per slot: Frame (gold box, off
// by default), Icon (the plugin sets the sprite), Sweep (animation timer: dark wedge over the icon, the plugin picks the step),
// Stacks (orange corner number), timer bar inside the box, countdown under it in
// three colours, Tooltip hover area. Layout units (2160p). Art: tools/gen_buffhud_icons.py (icons from the game's skill icon
// sheets, red / gold copies), tools/gen_shrine_icons.py (shrines, potions) + tools/make_buffhud_art.py (bars, frame). Same layout as tools/gen_buffhud_layout.py.
const SH_ART = 'd2rloader\\skorbis-ui-bundle\\buffhud\\';
const SH_PATH = 'global\\ui\\layouts\\skorbis-ui-bundle\\BuffHudhd.json';
const SH_SWEEP_STEPS = 60;
const SH_ICON_SETS =[['am', 60], ['so', 60], ['ne', 60], ['pa', 60], ['ba', 60], ['dr', 60], ['as', 60], ['wa', 60], ['gl', 40],
  ['st_gold', 28], ['st_goldcolour', 28], ['st_silver', 28], ['st_silvercolour', 28]];   // st_ = shrines, potions, Delirium, one set per look
function statusHud() {
  const copy = (name) => {
    const f = 'hd\\global\\ui\\' + SH_ART + name;
    D2RMM.copyFile(f + '.sprite', f + '.sprite', true);
    D2RMM.copyFile(f + '.lowend.sprite', f + '.lowend.sprite', true);
  };
  ['bar_back', 'slot_frame'].forEach(copy);
  for (let k = 1; k <= SH_SWEEP_STEPS; k++) {   // Animation timer = Sweep (tools/gen_buffhud_sweep.py)
    const n = String(k).padStart(2, '0');
    copy('sweep\\sweep_' + n);
    if (k < SH_SWEEP_STEPS) copy('sweep\\sweephand_' + n);
  }
  ['gold', 'red', 'grey'].forEach((c) => { copy('bar_' + c + '_mid'); copy('bar_' + c + '_cap'); });
  SH_ICON_SETS.forEach(([set, frames]) => {
    for (let f = 0; f < frames; f += 2) {
      const n = String(f).padStart(2, '0');
      copy('icons\\' + set + '_' + n);
      if (!set.startsWith('st_')) copy('icons\\red_' + set + '_' + n);
      if (set === 'dr' || set === 'pa') copy('icons\\gold_' + set + '_' + n);
    }
  });

  const PX = 102, PY = 118, FRAME = 96, SLOT_H = 118, COLS = 8, ROWS = 4;
  const GRID_W = (COLS - 1) * PX + FRAME, GRID_H = (ROWS - 1) * PY + SLOT_H;
  const RIGHT = 818, BOTTOM = -213;   // the countdowns end above the numbers of the XP bar
  const BAR = { x: 12, y: 77, width: 72, height: 7 };
  const text = (name, colour) => ({ type: 'TextBoxWidget', name: name, fields: {
    visible: false, text: '', fontType: '16pt',
    rect: { x: -16, y: FRAME - 2, width: FRAME + 32, height: SLOT_H - FRAME + 6 },
    style: { pointSize: '$MediumFontSize', fontColor: colour, alignment: { h: 'center', v: 'center' },
      dropShadow: '$DefaultDropShadow', options: { hideOverflow: true } } } });
  const bar = (name, colour) => ({ type: 'GrowableImageWidget', name: name, fields: {
    visible: false, rect: Object.assign({}, BAR),
    filename: SH_ART + 'Bar_' + colour + '_Mid', 'leftCap/filename': SH_ART + 'Bar_' + colour + '_Cap',
    'rightCap/filename': SH_ART + 'Bar_' + colour + '_Cap',
    leftCapOffset: { x: 0, y: 0 }, rightCapOffset: { x: 0, y: 0 }, placeCapsOutsideRect: false } });
  // skill level on the icon, one box per colour (the plugin shows the one picked in its settings)
  const LEVEL_COLOURS = [['White', '$FontColorWhite'], ['Blue', '$FontColorBlue'], ['IcyBlue', { r: 130, g: 197, b: 255, a: 255 }],
    ['Purple', { r: 165, g: 85, b: 255, a: 255 }], ['LightPurple', { r: 210, g: 160, b: 255, a: 255 }], ['Gold', { r: 255, g: 214, b: 90, a: 255 }]];
  const slot = (i) => {
    const row = Math.floor(i / COLS), col = i % COLS;
    return { type: 'Widget', name: 'BuffSlot' + String(i).padStart(2, '0'), fields: {
      visible: false, rect: { x: (COLS - 1 - col) * PX, y: (ROWS - 1 - row) * PY, width: FRAME, height: SLOT_H } },
      children: [
        { type: 'ImageWidget', name: 'Frame', fields: { rect: { x: 0, y: 0 }, filename: SH_ART + 'Slot_Frame' } },
        { type: 'ImageWidget', name: 'Icon', fields: { visible: false, rect: { x: 9, y: 9 }, filename: SH_ART + 'icons\\gl_00' } },
        { type: 'ImageWidget', name: 'Sweep', fields: { visible: false, rect: { x: 9, y: 9 }, filename: SH_ART + 'sweep\\sweep_01' } },
        { type: 'TextBoxWidget', name: 'Stacks', fields: { visible: false, text: '', fontType: '16pt',
          rect: { x: 36, y: 7, width: 56, height: 36 },
          style: { pointSize: '$MediumFontSize', fontColor: '$FontColorOrange', alignment: { h: 'right', v: 'top' },
            dropShadow: '$DefaultDropShadow', options: { hideOverflow: true } } } },
        ...LEVEL_COLOURS.map(([name, fontColor]) => ({ type: 'TextBoxWidget', name: 'Level' + name, fields: { visible: false, text: '', fontType: '16pt',
          rect: { x: 36, y: 54, width: 56, height: 36 },
          style: { pointSize: '$MediumFontSize', fontColor, alignment: { h: 'right', v: 'bottom' },
            dropShadow: '$DefaultDropShadow', options: { hideOverflow: true } } } })),
        { type: 'ImageWidget', name: 'BarBack', fields: { visible: false, rect: { x: BAR.x, y: BAR.y }, filename: SH_ART + 'Bar_Back' } },
        bar('BarGold', 'Gold'), bar('BarRed', 'Red'), bar('BarGrey', 'Grey'),
        text('CountWhite', '$FontColorWhite'), text('CountRed', '$FontColorRed'), text('CountBlue', '$FontColorBlue'),
        { type: 'FocusableWidget', name: 'Tooltip', fields: { visible: false, rect: { x: 0, y: 0, width: FRAME, height: FRAME },
          tooltipString: ' ', tooltipStyle: '$TooltipStyle' } },
      ] };
  };
  const slots = [];
  for (let i = 0; i < COLS * ROWS; i++) slots.push(slot(i));
  // priority -10: under the windows (0..10) and their side art (-1), so an open window covers the slots; above the automap (-110)
  D2RMM.writeJson(SH_PATH, { type: 'Panel', name: 'skorbis-ui-bundle/BuffHud',
    fields: { anchor: { x: 0.5, y: 1.0 }, priority: -10 },
    children: [{ type: 'Widget', name: 'BuffGrid',
      fields: { rect: { x: RIGHT - GRID_W, y: BOTTOM - GRID_H, width: GRID_W, height: GRID_H } }, children: slots }] });
}

// ---------------------------------------------------------------------------------------
// Feature: Monster HUD (layout for the bundle's monster display module)
// ---------------------------------------------------------------------------------------
// CelestialRayOne's Monster Display layout (MIT) - the bundle plugin's monster display
// module (based on his plugin) fills these widgets by name: Health (bar, sized by the plugin), Name, the five
// frames (shown by monster type: normal, champion, unique, super unique, boss = monstats primeevil; art: tools/gen_monster_frames.py), HPValue + HPPercent, and the rows LevelType,
// Affixes, Aura, Resistances (+ its two lines), Immunities - stacked by the plugin, empty rows take no space.
// Skorbis look: rows in the Formal font, frame art under PANEL\Skorbis\MonsterFrame_*.
// Without the plugin the game shows the name and the bar, and draws every frame and line all the time ("visible": false in the layout does not
// help); with its Monster HUD off the plugin takes them off the screen.
const MONSTER_HUD_PATH = 'global\\ui\\layouts\\hudmonsterhealthhd.json';
const MONSTER_FRAME_ART = 'monsterframe_';
const MONSTER_FRAME_FILES = ['normal_left', 'normal_mid', 'normal_right', 'unique_left', 'unique_mid', 'unique_right',
  'champion_left', 'champion_mid', 'champion_right', 'super_left', 'super_mid', 'super_right', 'bossgold_left', 'bossgold_mid', 'bossgold_right',
  'skull_champion', 'skull_unique', 'skull_super', 'skull_boss',
  'resist_bar_left', 'resist_bar_mid', 'resist_bar_right', 'resist_bar_center'];
const MONSTER_FRAME = 'PANEL\\Skorbis\\MonsterFrame_';

function hudBox(name, rect, font, size, h) {
  return {
    type: 'TextBoxWidget', name: name,
    fields: {
      rect: rect,
      style: {
        fontFace: font, pointSize: size,
        alignment: { h: h || 'center', v: 'center' },
        options: { pipeCharacterBehavior: 'handle' },
      },
    },
  };
}

function hudGrowable(name, kind, rect, child) {
  const w = {
    type: 'GrowableImageWidget', name: name,
    fields: {
      rect: rect,
      filename: MONSTER_FRAME + kind + '_mid', 'leftCap/filename': MONSTER_FRAME + kind + '_left', 'rightCap/filename': MONSTER_FRAME + kind + '_right',
      leftCapOffset: { x: 0, y: 0 }, rightCapOffset: { x: 0, y: 0 }, placeCapsOutsideRect: true,
    },
  };
  if (child) w.children = [child];
  return w;
}

function hudImage(name, rect, file) {
  return { type: 'ImageWidget', name: name, fields: { anchor: { x: 0.5, y: 0.5 }, rect: rect, filename: MONSTER_FRAME + file } };
}

// With a controller the game fills two places: the plate over the monster (TargetAttached, stays the game's) and the lines at the top of the screen
// (ScreenAnchored). The second one gets the same widgets as the mouse layout, at the same place: the plugin fills every box that holds them.
const MONSTER_HUD_PAD_PATH = 'global\\ui\\layouts\\controller\\pc\\hudmonsterhealthhd.json';
function monsterHudPad(children) {
  const L = D2RMM.readJson(MONSTER_HUD_PAD_PATH);
  const top = (L.children || []).find((c) => c.name === 'ScreenAnchored');
  if (!top) return console.warn('Monster HUD: the controller layout has no ScreenAnchored - with a controller the lines at the top stay as the game has them.');
  const base = D2RMM.readJson(MONSTER_HUD_PAD_PATH.replace('pc\\', ''));   // the one it is "basedOn": the place of the window
  const y = (((L.fields || {}).rect || (base.fields || {}).rect) || {}).y || 0;
  top.fields = { rect: { x: -500, y: 63 - y, width: 1000, height: 400 } };
  top.children = JSON.parse(JSON.stringify(children));
  D2RMM.writeJson(MONSTER_HUD_PAD_PATH, L);
}

function monsterHud() {
  const L = D2RMM.readJson(MONSTER_HUD_PATH);
  if (JSON.stringify(L).indexOf('MonsterFrame_') >= 0) {
    console.warn('Monster HUD: layout already has the Skorbis frames - skipped.');
    return;
  }
  const ROW_FONT = 'Formal';
  const ROW_SIZE = '$MediumFontSize';
  L.type = 'MonsterHealthPanel';
  L.name = 'HUDMonsterHealth';
  L.fields = { priority: -100, anchor: { x: 0.5 }, rect: { x: -500, y: 63, width: 1000, height: 400 } };
  L.children = [
    // x: the game takes it as the middle of the bar, so with the plugin's Monster HUD off it is below the name; the plugin sets its own
    { type: 'HealthBarWidget', name: 'Health',
      fields: { rect: { x: 500, y: 84, width: 800, height: 37 }, normalColor: { r: 0.31, g: 0, b: 0 },
        transparency: 0.75, backgroundTransparency: 0.75, criticalHealthPercent: 0, warningHealthPercent: 0,
        drawWhenEmpty: true } },
    { type: 'TextBoxWidget', name: 'Name',
      fields: { rect: { x: 0, y: 0, width: 1000, height: 56 },
        style: { pointSize: '$LargeFontSize', alignment: { h: 'center', v: 'center' },
          options: { pipeCharacterBehavior: 'handle' } } } },
    hudGrowable('NormalMonsterBackground', 'normal', { x: 100, y: 53, width: 800, height: 101 }),
    hudGrowable('UniqueMonsterBackground', 'unique', { x: 100, y: 53, width: 800, height: 101 },
      hudImage('BottomCap', { x: -18, y: 10 }, 'skull_unique')),
    hudGrowable('ChampionMonsterBackground', 'champion', { x: 100, y: 53, width: 800, height: 101 },
      hudImage('BottomCap', { x: -18, y: 10 }, 'skull_champion')),
    hudGrowable('SuperUniqueMonsterBackground', 'super', { x: 100, y: 53, width: 800, height: 101 },
      hudImage('BottomCap', { x: -18, y: 10 }, 'skull_super')),
    hudGrowable('BossMonsterBackground', 'bossgold', { x: 100, y: 53, width: 800, height: 110 },
      hudImage('BottomCap', { x: -50, y: -6 }, 'skull_boss')),
    hudBox('HPValue', { x: 0, y: 84, width: 700, height: 37 }, 'Exocet', 34, 'left'),
    hudBox('HPPercent', { x: 0, y: 84, width: 300, height: 37 }, 'Exocet', 26, 'left'),
    hudBox('LevelType', { x: 0, y: 158, width: 1000, height: 44 }, ROW_FONT, ROW_SIZE),
    hudBox('Affixes', { x: 0, y: 202, width: 1000, height: 38 }, ROW_FONT, ROW_SIZE),
    hudBox('Aura', { x: 0, y: 246, width: 1000, height: 38 }, ROW_FONT, ROW_SIZE),
    hudBox('Resistances', { x: 0, y: 290, width: 1000, height: 58 }, ROW_FONT, ROW_SIZE),
    hudGrowable('ResistancesTopLine', 'resist_bar', { x: 244, y: 285, width: 512, height: 20 },
      hudImage('Center', { x: -12, y: -10 }, 'resist_bar_center')),
    hudGrowable('ResistancesBottomLine', 'resist_bar', { x: 244, y: 333, width: 512, height: 20 },
      hudImage('Center', { x: -12, y: -10 }, 'resist_bar_center')),
    hudBox('Immunities', { x: 0, y: 338, width: 1000, height: 60 }, ROW_FONT, ROW_SIZE),  // 60 (his 38): room for the icons below the resistance line
  ];
  D2RMM.writeJson(MONSTER_HUD_PATH, L);
  monsterHudPad(L.children);
  MONSTER_FRAME_FILES.forEach((f) => copyArt(MONSTER_FRAME_ART + f));
}

// ---- Chronicle tab = the third of five stash tabs. The game has five (its third Gems, fourth Materials, fifth Runes), "Stash 16x12"
// uses four of them. Slots belong to item codes, not to tabs, so they move one on: Gems group empty = Chronicle, Materials group =
// our Socketables slots, Runes group = our Materials slots. The plugin (chronicle_tab.cpp) shows, places and fills the widgets of ChTab;
// sizes: chronicle_layout.h. ChTab lies BELOW the widgets of the stash search in the drawing order (its lists and note editor stay on top).
// The game colours the picture of most uniques and sets when it draws an item. The tab does it with the game's own numbers (SpriteColoringHelper in
// globaldatahd.json, read here): one hidden picture widget for each such item, "ChCo" + U or S + its id; the plugin shows it instead of ChPic.
// The next line is made by tools/gen_chronicle_items.py: colour -> InvTrans of the base, or the picture when the game has numbers for it -> ids.
const CHRONICLE_COLOURS = {"blac": {"2": "U9 U19 U25 U48 U142 U178 U207 U255 U258 U315 U321 U357 U380 U412", "8": "S17 S18 S59 S60 U199 U204 U222 U309 U376", "armor/armor/leather_armor": "S19", "armor/armor/light_plate": "S61", "armor/armor/quilted_armor": "U358", "armor/belt/light_belt": "U113", "armor/belt/sash_l": "U373", "armor/helmet/coif_of_glory": "U297", "armor/helmet/crown": "U77", "weapon/staff/skullcollector": "U187"}, "bwht": {"2": "U159 U167 U299 U387", "armor/pelt/wolf_head": "U310", "weapon/knife/warshrike": "U292"}, "cblu": {"2": "U22 U37 U129 U130 U171 U226 U333 U337 U365", "8": "U59 U102 U140 U186 U410", "armor/armor/light_plate": "U93", "armor/helmet/great_helm": "U343", "weapon/scepter/scepter": "U371"}, "cgrn": {"2": "U24 U49 U308 U320", "8": "U55", "armor/armor/field_plate": "U317", "armor/armor/scale_mail": "U84", "armor/armor/victors_silk": "U366", "armor/belt/sash_l": "U112", "armor/helmet/cap_hat": "U248", "armor/helmet/wormskull": "U208", "weapon/bow/pus_spiter": "U197"}, "cred": {"2": "U17 U132 U154 U157 U182 U289 U353", "8": "U189 U340 U408", "armor/armor/hard_leather_armor": "U81", "armor/boot/leather_boots": "U107"}, "dblu": {"2": "S21 S22 S112 U21 U42 U52 U150 U264 U338 U356 U386", "8": "S114 U11", "armor/armor/leather_armor": "U210", "armor/armor/splint_mail": "S113", "armor/armor/victors_silk": "S24 U311", "armor/boot/heavy_boots": "U108", "armor/helmet/crown": "S23"}, "dgld": {"2": "S30 S83 U143", "8": "S31 S82 U88 U206 U230 U265 U332", "armor/belt/heavy_belt": "U418", "armor/boot/leather_boots": "S32", "armor/helmet/crown": "S81 U344", "armor/helmet/wormskull": "S34 S85", "armor/pelt/falcon_mask": "U350", "weapon/staff/skullcollector": "U322"}, "dgrn": {"2": "S27 S115 S116 U34 U296", "8": "S25 U64 U111 U323", "armor/armor/chain_mail": "S26", "armor/armor/ring_mail": "U83"}, "dgry": {"2": "U4 U40 U164 U351 U360", "8": "S65 U110", "armor/armor/field_plate": "U89", "armor/armor/full_plate_mail": "U348", "armor/armor/ironpelt": "U212", "armor/armor/scale_mail": "S64", "armor/helmet/great_helm": "U76", "armor/helmet/wormskull": "S62", "weapon/h2h/natalyas_mark": "S63"}, "dpur": {"2": "S80 U6 U290 U306", "8": "S76 S78 U43", "armor/armor/gothic_plate": "S79 U90"}, "dred": {"2": "S46 U177 U254 U260 U304 U345 U414", "8": "S3 S5 U57 U61 U312 U331", "armor/armor/hard_leather_armor": "S133", "armor/armor/leather_armor": "U80", "armor/armor/splint_mail": "S45", "armor/belt/light_belt": "S134", "armor/glove/gaunlets_h": "U106", "armor/glove/heavy_gloves": "U364", "armor/helmet/coif_of_glory": "S44", "armor/shield/pelta_lunata": "S4", "weapon/scepter/scepter": "U15"}, "dyel": {"8": "S88 U58 U116 U266 U363", "armor/armor/breast_plate": "U86", "armor/armor/full_plate_mail": "S86", "armor/belt/heavy_belt": "S89"}, "lblu": {"2": "U13 U51 U78 U161 U257 U313", "8": "S96 S99 U184 U426", "armor/armor/quilted_armor": "S98", "armor/belt/heavy_belt": "U115", "armor/boot/leather_boots": "S97", "weapon/bow/whichwild_string": "U192"}, "lgld": {"2": "S13 S14 U16 U180", "8": "S16 S54", "armor/armor/breast_plate": "S15", "armor/armor/quilted_armor": "S55", "armor/armor/splint_mail": "U87", "armor/belt/light_belt": "S56", "armor/glove/light_gauntlets": "S57"}, "lgrn": {"8": "U54 U109 U293 U430", "armor/armor/studded_leather": "U82", "armor/shield/bverrit_keep": "U228"}, "lgry": {"2": "S50 S75 U2 U39 U227 U262", "5": "S107", "8": "S72 S74 U47 U176 U195 U218 U413 U432", "armor/armor/quilted_armor": "U79", "armor/armor/ring_mail": "S51", "armor/armor/studded_leather": "U250", "armor/armor/victors_silk": "S71", "armor/belt/heavy_belt": "S12 S105", "armor/glove/gaunlets_h": "S73", "armor/glove/heavy_gloves": "S106", "armor/glove/light_gauntlets": "S10 U105", "armor/helmet/avenger_guard": "S70", "armor/helmet/bone_helm": "U379", "armor/helmet/crown": "S11", "armor/helmet/great_helm": "S104 U249"}, "lpur": {"2": "S126 U5 U53", "8": "S123 U190", "armor/boot/heavy_boots": "S124", "armor/glove/heavy_gloves": "S125", "weapon/scepter/scepter": "U144"}, "lred": {"2": "S6 S49 U136 U256", "5": "S7", "8": "S8 S47 U46 U60 U104 U172 U428", "armor/armor/hard_leather_armor": "U211", "armor/armor/splint_mail": "U251", "armor/belt/sash_l": "S48", "armor/shield/bverrit_keep": "U349"}, "lyel": {"2": "S0 S2 S42 U261 U298", "8": "S41 U66 U114 U429", "armor/armor/chain_mail": "U85", "armor/belt/heavy_belt": "S43", "weapon/spear/soulfeast_tine": "U174"}, "oran": {"2": "S68", "8": "S69 U72", "armor/armor/breast_plate": "U216", "armor/armor/full_plate_mail": "S67", "armor/glove/heavy_gloves": "U103", "armor/pelt/antlers": "S66"}, "whit": {"2": "S90 U32 U134 U135 U324", "8": "S38 S39 S94 U45 U431", "armor/armor/field_plate": "S91 U219", "armor/armor/gothic_plate": "S37", "armor/belt/light_belt": "S93", "armor/glove/gaunlets_h": "S35", "armor/glove/light_gauntlets": "S92", "armor/helmet/great_helm": "S36", "armor/shield/bverrit_keep": "S40"}};
function chronicleColours() {
  const list = [];
  let helper = null;
  try { helper = findChild(D2RMM.readJson('global\\ui\\layouts\\globaldatahd.json'), 'SpriteColoringHelper'); } catch (e) { /* said below */ }
  const f = helper && helper.fields;
  if (!f || !Array.isArray(f.colorRange) || !Array.isArray(f.colorTransform)) {
    console.warn('Chronicle tab: the colours of the game were not found, the pictures stay without them.');
    return list;
  }
  const same = (path, picture) => String(path) === 'data/hd/global/ui/items/' + picture;
  const codeOf = (t) => String(t.comment || '').trim().split(' ').pop();
  Object.keys(CHRONICLE_COLOURS).forEach((code) => Object.keys(CHRONICLE_COLOURS[code]).forEach((part) => {
    const range = isNaN(part) ? (f.colorRangeOverride || []).find((o) => same(o[0], part)) : [null, f.colorRange[Number(part)]];
    const other = (f.colorTransformOverride || []).find((o) => same(o[0], part) && o[1] === code);
    const change = other ? other[2] : f.colorTransform.find((t) => codeOf(t) === code);
    if (!range || !range[1] || !change) { console.warn('Chronicle tab: no colour ' + code + ' for ' + part + ', these pictures stay without it.'); return; }
    CHRONICLE_COLOURS[code][part].split(' ').forEach((id) => list.push({ name: 'ChCo' + id,
      fields: { useAdvancedColoring: true, recolorRange: range[1], hsvTransform: change.hsvTransform, tint: change.tintTransform } }));   // the picture widget calls the helper's tintTransform "tint"
  }));
  return list;
}

function chronicleTab() {
  const L = D2RMM.readJson(STASH_PATH);
  const tabs = findChild(L, 'BankTabs');
  const group = ['gems', 'materials', 'runes'].map((n) => findChild(L, 'advancedstash_' + n));
  if (!tabs || group.some((g) => !g) || findChild(L, 'ChTab') || !Array.isArray(L.fields.backgroundFile) || (tabs.fields.textStrings || []).length < 4) {
    console.warn('Chronicle tab: the stash layout is not the expected one - left out.');
    return;
  }
  const p = keyPrefix(String(tabs.fields.textStrings[0])), names = tabs.fields.textStrings, back = L.fields.backgroundFile;
  Object.assign(tabs.fields, { tabCount: 5, filename: 'PANEL\\Skorbis\\Stash_Tabs5', tabSize: { x: 312, y: 72 },
    inactiveFrames: [0, 0, 0, 0, 0], activeFrames: [1, 1, 1, 1, 1], disabledFrames: [-1, 0, 0, 0, 0],
    textStrings: [names[0], names[1], p + 'tabChronicle', names[2], names[3]],
    notificationIconTemplate: Object.assign({}, tabs.fields.notificationIconTemplate, { filename: 'PANEL\\Skorbis\\Stash_TabNotification5' }) });
  L.fields.backgroundFile = [back[0], back[1], back[0], back[2], back[3]];
  addStrings({ tabChronicle: 'Chronicle' });

  const style = (size, color, h, wrap) => ({ pointSize: size, fontColor: color, fontFace: 'Exocet', alignment: { h: h || 'center', v: 'center' },
    dropShadow: '$DefaultDropShadow', options: { lineWrap: !!wrap, newlineHandling: 'standard' } });
  // the game's own rune slots stay with the runes we show, out of sight
  const runeSlots = group[2].children || [];
  runeSlots.forEach((w) => { if (w && w.fields && w.fields.rect) w.fields.rect = { x: -9000, y: 0, width: 98, height: 98 }; });
  group[2].children = group[1].children || [];
  group[1].children = (group[0].children || []).concat(runeSlots);
  // ONLY AdvancedStashSlotWidgets in these three groups: the game takes every child for a slot when a character loads (0x23B4D4) and crashes else
  group[0].children = [];
  // what the tab shows while the plugin's module is off (its default); the plugin shows it, on this tab only
  const off = { type: 'TextBoxWidget', name: 'ChOff', fields: { rect: { x: 95, y: 400, width: 1560, height: 120 }, visible: false,
    style: style(26, '$FontColorGoldYellow', 'center', true), text: 'Chronicle Tab is off. Turn it on in Options > Extensions.' } };

  const GOLD = '$FontColorGoldYellow', WHITE = '$FontColorWhite', GREEN = '$FontColorGreen', GREY = { r: 120, g: 120, b: 120, a: 255 };
  const c = [];
  const text = (name, st) => c.push({ type: 'TextBoxWidget', name: name, fields: { rect: { x: 0, y: 0, width: 100, height: 40 }, style: st, visible: false } });
  const img = (name, file) => c.push({ type: 'ImageWidget', name: name, fields: { rect: { x: 0, y: 0 }, filename: 'PANEL\\Skorbis\\' + file, visible: false } });
  const rect = (name, r, g, b, a) => c.push({ type: 'RectangleWidget', name: name,
    fields: { rect: { x: 0, y: 0, width: 10, height: 10 }, color: [r / 255, g / 255, b / 255, (a === undefined ? 255 : a) / 255], visible: false } });
  img('ChPlate', 'Ch_Plate');
  // buttons: K = Uniques / Sets / Runewords, F = filter, C = categories, T = types; o / g = edge (g = chosen), b / l = inside, t = text
  [['K', 3, 26], ['F', 3, 22], ['C', 4, 24], ['T', 13, 20]].forEach(([k, n, size]) => {
    for (let i = 0; i < n; i++) {
      rect('ChB' + k + 'o' + i, 92, 82, 64);
      rect('ChB' + k + 'g' + i, 214, 190, 120);
      rect('ChB' + k + 'b' + i, 16, 15, 14);
      rect('ChB' + k + 'l' + i, 66, 50, 26);
      text('ChB' + k + 't' + i, style(size, GOLD));
    }
  });
  for (let i = 0; i < 4; i++) {   // set boxes
    rect('ChXo' + i, 92, 82, 64);
    rect('ChXg' + i, 214, 190, 120);
    rect('ChXb' + i, 20, 18, 16);
    text('ChXn' + i, style(23, GREEN, 'left'));
    text('ChXm' + i, style(23, GREY, 'left'));
    text('ChXc' + i, style(20, GOLD, 'right'));
  }
  for (let i = 0; i < 12; i++) img('ChCell' + i, 'Ch_Cell');   // places; the plugin sets all pictures
  chronicleColours().forEach((p) => {   // out of sight until the plugin places one: the game shows them all together with the tab
    img(p.name, 'Ch_Cell');
    Object.assign(c[c.length - 1].fields, { rect: { x: -9000, y: 0 } }, p.fields);
  });
  for (let i = 0; i < 12; i++) {
    img('ChPic' + i, 'Ch_Cell');
    for (let r = 6 * i; r < 6 * i + 6; r++) {   // a runeword's runes in their rings
      img('ChSo' + r, 'Ch_Socket');
      img('ChRu' + r, 'Ch_Socket');
    }
    rect('ChFade' + i, 0, 0, 0, 115);   // a runeword you do not have (gen_chronicle_art.py FADE)
    rect('ChVeil' + i, 0, 0, 0, 190);   // filter "Missing": a set piece you have
    const DIM = { r: 150, g: 105, b: 20, a: 255 };
    text('ChU' + i, style(20, GOLD, 'center', true));   // 20, 16 (runes): NamePt, RunesPt of the plugin
    text('ChS' + i, style(20, GREEN, 'center', true));
    text('ChM' + i, style(20, GREY, 'center', true));
    text('ChW' + i, style(20, GOLD, 'center', true));   // runewords
    text('ChV' + i, style(20, GREY, 'center', true));
    text('ChSmU' + i, style(16, GOLD, 'center', true));   // the same smaller, for a name that would not fit
    text('ChSmS' + i, style(16, GREEN, 'center', true));
    text('ChSmM' + i, style(16, GREY, 'center', true));
    text('ChSmW' + i, style(16, GOLD, 'center', true));
    text('ChSmV' + i, style(16, GREY, 'center', true));
    text('ChR' + i, style(16, '$FontColorOrange'));   // its runes, one line
    text('ChQ' + i, style(16, DIM));
    text('ChSmR' + i, style(13, '$FontColorOrange'));
    text('ChSmQ' + i, style(13, DIM));
    text('ChCnt' + i, style(28, WHITE, 'right'));
  }
  rect('ChHovC', 255, 235, 190, 26);
  img('ChSel', 'Ch_Sel');
  rect('ChSrB', 16, 15, 14);
  rect('ChSrL', 46, 38, 24);
  text('ChSrH', style(25, GREY, 'left'));
  text('ChSrT', style(25, { r: 130, g: 197, b: 255, a: 255 }, 'left'));
  text('ChSrX', style(27, { r: 200, g: 200, b: 200, a: 255 }));
  text('ChSum', style(25, GOLD, 'right'));
  text('ChPage', style(27, GOLD));
  text('ChPrev', style(30, GOLD));
  text('ChNext', style(30, GOLD));
  img('ChFoot', 'Ch_Foot');   // the stash's own art over the cube's two buttons
  img('ChBox', 'Ch_Box');
  text('ChNameU', style(29, GOLD));
  text('ChNameS', style(29, GREEN));
  text('ChInfo', style(20, { r: 200, g: 200, b: 200, a: 255 }));
  text('ChHint', style(18, { r: 150, g: 150, b: 150, a: 255 }, 'center', true));
  text('ChNote', style(18, GOLD, 'center', true));   // what just happened
  rect('ChHov', 9, 28, 6);
  for (let i = 0; i < 4; i++) text('ChRow' + i, style(20, WHITE, 'left'));
  // the item text of a copy, drawn in pieces like the preview of the stash search (the same letters and colours)
  rect('ChTipB', 0, 0, 0, 230);
  [WHITE, { r: 170, g: 170, b: 170, a: 255 }, '$FontColorBlue', '$FontColorYellow', GREEN, GOLD, '$FontColorOrange', '$FontColorRed'].forEach((color, k) => {
    for (let i = 0; i < 48; i++) text('ChTp' + k + '_' + i, style(26, color, 'left'));
  });
  for (let i = 0; i < 5; i++) if (i !== 2) rect('ChShut' + i, 0, 0, 0, 170);   // the other tabs grey: Stash Anywhere of the QoL Bundle opened this one alone
  const own = { type: 'Widget', name: 'ChTab', fields: { rect: { x: 0, y: 0 }, visible: false }, children: c };
  const search = L.children.findIndex((w) => w && w.name === 'SsDim0_0');
  L.children.splice(search < 0 ? L.children.length : search, 0, off, own);
  D2RMM.writeJson(STASH_PATH, L);
  ['stash_tabs5', 'stash_tabnotification5', 'ch_plate', 'ch_cell', 'ch_cellstone', 'ch_sel', 'ch_socket', 'ch_foot', 'ch_box'].forEach(copyArt);
  for (let i = 0; i < 4; i++) ['ch_slot', 'ch_slotdark'].forEach((n) => copyArt(n + i));
  D2RMM.copyFile(ART + 'chronicle', ART + 'chronicle', true);   // the stone shapes, a folder of their own
}

// ==== with a controller: the bigger windows in the game's controller layouts ====
// The controller layouts are based on the ones for mouse and keyboard, but have places and pictures of their own. Without this block the
// inventory and the cube draw their new rows over the game's old picture, and the stash (its own 10 x 10 there) hides everything that lies
// in the columns 11 to 16 and the rows 11 and 12. Made for 2560x1440; every number of it stands in PAD. The files for mouse and keyboard
// never change by it. The game's two windows stand side by side on one plate 2880 wide, the inventory on the right. Place, width, letters and frame
// stay the game's, the slots and cells are ours. Only the stash is wider than the game's left window: 16 columns do not fit in there.
// Not here: the page grid beside the stash and the other parts that only listen to the mouse.
// Art: tools/gen_controller_windows.py.
const PAD = {
  dir: 'global\\ui\\layouts\\controller\\',
  left: { x: -1366, y: -582, width: 1305, height: 1421 },   // = $ConsoleLeftPanelRect
  // the slots stand as in our window for the mouse, the gaps are the game's; below the cells the belt and the gold
  inventory: { grid: { x: 272, y: 720 }, belt: { x: 270, y: 1316 }, gold: { x: 921, y: 1346 }, amount: { x: 975, y: 1346 },
    slots: { head: { x: 661, y: 70 }, torso: { x: 661, y: 290 }, belt: { x: 661, y: 608 }, right_hand: { x: 523, y: 608 }, left_hand: { x: 897, y: 608 }, neck: { x: 897, y: 235 },
      right_arm: { x: 287, y: 90 }, left_arm: { x: 1039, y: 90 }, gloves: { x: 287, y: 510 }, feet: { x: 1039, y: 510 } },
    swap: { background_right_arm_selected: { x: 278, y: 38 }, background_right_arm: { x: 278, y: 38 }, background_left_arm_selected: { x: 1030, y: 38 }, background_left_arm: { x: 1030, y: 38 },
      text_i_left: { x: 290, y: 35 }, text_ii_left: { x: 395, y: 35 }, text_i_right: { x: 1043, y: 35 }, text_ii_right: { x: 1149, y: 35 },
      WeaponSwapRightLegend: { x: 497, y: 40, width: 150 }, WeaponSwapLeftLegend: { x: 874, y: 40, width: 150 } } },
  cube: { up: 158, back: 164 },               // so much further up and left than in our window for the mouse
  // rect = 75 above the game's window, the picture draws the frame there. Below the cells the page bar and the gold, or the two buttons
  stash: { rect: { x: -1366, y: -657, width: 1660, height: 1545 }, up: 78, back: 86, pages: 1335, convert: { x: 528, y: 1345 }, withdraw: { x: 685, y: 1357 },
    gold: { x: 490, y: 1422, width: 583, height: 48 }, max: { x: 742, y: 1422, width: 322, height: 48 }, season: { x: 1500, y: 90 },
    prompts: { left: { x: -44, y: 4 }, right: { x: 1562, y: 4 } },
    search: { x: 442, y: 1335, width: 694, height: 74 } },   // the button: the search field (Personal) and the page bar (Shared) lie there
  // letters for the search: places as in our window for the mouse (stash_pad.inc, Pad*). Two places: above the field, above the pop-up's box
  keys: { width: 880, height: 300, x: 15, y: 14, cell: 80, high: 52, stepX: 85, stepY: 57, rows: ['1234567890', 'qwertyuiop', "asdfghjkl'", 'zxcvbnm-+%'] },
  // the Character window: the bar with the name is 136 lower (pad_character), so ten lines of the game's own boxes fit under it. first line, step,
  // the new places in the bar, and what stands on which line: line, place of its box against the line, box, what moves with the box
  character: { top: 235, step: 108,
    bar: { CharacterName: -85, XpProgress: 104, FullClassInfo: 119, CombinedXP: 119 },
    rows: [
      [0, -12, 'StrengthBG', 'StrengthTitle', 'StrengthStat', 'LevelUpInfo/StrengthPointButton'], [3, -12, 'DexBG', 'DexTitle', 'DexStat', 'LevelUpInfo/DexPointButton'],
      [7, -12, 'VitalityBG', 'VitalityTitle', 'VitalityStat', 'LevelUpInfo/VitalityPointButton'], [9, -12, 'EnergyBG', 'EnergyTitle', 'EnergyStat', 'LevelUpInfo/EnergyPointButton'],
      [0, -1, 'DamageBG_L', 'Divider01', 'LeftSkillStats/Damage'], [1, -1, 'RatingBG_L', 'Divider02', 'LeftSkillStats/Rating'],
      [3, -1, 'DamageBG_R', 'Divider03', 'RightSkillStats/Damage'], [4, -1, 'RatingBG_R', 'Divider04', 'RightSkillStats/Rating'],
      [5, -1, 'Row05', 'Divider05', 'ArmorClassTitle', 'ArmorClass'], [7, -1, 'Row06', 'Divider06', 'Divider07', 'StaminaTitle', 'MaxStamina', 'CurrentStamina'],
      [8, -1, 'Row07', 'Divider08', 'Divider09', 'HPTitle', 'MaxHP', 'CurrentHP'], [9, -1, 'Row08', 'Divider10', 'Divider11', 'ManaTitle', 'MaxMana', 'CurrentMana'],
      [5, 0, 'FireResistanceBG', 'FireResistanceTitle', 'FireText'], [6, 0, 'ColdResistanceBG', 'ColdResistanceTitle', 'ColdText'],
      [7, 0, 'LightningResistanceBG', 'LightningResistanceTitle', 'LightningText'], [8, 0, 'PoisonResistanceBG', 'PoisonResistanceTitle', 'PoisonText'],
    ] },
  // the marks on the experience bar (tools/gen_xp_marks.py): the bar starts at 537, 206, a knob at every 10 %
  hud: { xp: { x: 537, y: 180, first: 170, step: 191.5 } },
};
function padRead(file, wanted) {
  const L = D2RMM.readJson(PAD.dir + file);
  const gone = wanted.filter((path) => !findPath(L, path));
  if (gone.length === 0) return L;
  console.warn('With a controller: another mod changed ' + file + ' (' + gone.join(', ') + '), left as it is.');
  return null;
}
// numbers only: a rect can be a list or a $name
const padMove = (widget, dx, dy) => {
  const r = widget && widget.fields && widget.fields.rect;
  if (r && typeof r.x === 'number') r.x += dx;
  if (r && typeof r.y === 'number') r.y += dy;
};

// a widget of the controller layout takes place, letters and number of cells of the one with the same name in our layout for mouse and keyboard
function padLike(widget, from, up, back) {
  const f = from && from.fields;
  if (!f || !widget.fields) return;
  if (f.rect && typeof f.rect === 'object' && typeof f.rect.y === 'number') widget.fields.rect = Object.assign(JSON.parse(JSON.stringify(f.rect)), { x: f.rect.x - back, y: f.rect.y - up });
  ['style', 'cellCount'].forEach((n) => { if (f[n] !== undefined) widget.fields[n] = JSON.parse(JSON.stringify(f[n])); });
}

function padInventory() {
  const P = PAD.inventory, slots = Object.keys(P.slots), swap = Object.keys(P.swap);
  const L = padRead('playerinventoryoriginallayouthd.json', ['background', 'grid', 'gold_amount', 'gold_button', 'Belt', ...slots.map((n) => 'slot_' + n)]);
  const E = padRead('playerinventoryexpansionlayouthd.json', ['background', 'grid', ...swap]);
  if (!L || !E || L.fields.rect !== '$ConsoleRightPanelRect') return false;
  const place = (w, rect) => { w.fields.rect = Object.assign({}, w.fields.rect, rect); };
  slots.forEach((n) => place(findChild(L, 'slot_' + n), P.slots[n]));
  swap.forEach((n) => place(findChild(E, n), P.swap[n]));
  place(findChild(L, 'grid'), P.grid);
  findChild(L, 'grid').fields.cellCount = JSON.parse(JSON.stringify(findChild(D2RMM.readJson(INV_ORIG), 'grid').fields.cellCount));
  place(findChild(L, 'Belt'), P.belt);
  place(findChild(L, 'gold_button'), P.gold);
  place(findChild(L, 'gold_amount'), P.amount);
  const bg = findChild(L, 'background');
  bg.fields.rect = { x: 0, y: 0 };
  delete bg.fields.anchor;
  bg.fields.filename = 'PANEL\\Skorbis\\Pad_Inventory_Classic';
  findChild(E, 'background').fields.filename = 'PANEL\\Skorbis\\Pad_Inventory';
  D2RMM.writeJson(PAD.dir + 'playerinventoryoriginallayouthd.json', L);
  D2RMM.writeJson(PAD.dir + 'playerinventoryexpansionlayouthd.json', E);
  ['pad_inventory', 'pad_inventory_classic'].forEach(copyArt);
  return true;
}

function padCube() {
  const L = padRead('horadriccubelayouthd.json', ['background', 'grid', 'convert']);
  if (!L || L.fields.rect !== '$ConsoleLeftPanelRect') return;
  const M = D2RMM.readJson(CUBE_PATH);
  ['grid', 'convert', 'flourish'].forEach((n) => { const w = findChild(L, n); if (w) padLike(w, findChild(M, n), PAD.cube.up, PAD.cube.back); });
  Object.assign(findChild(L, 'background').fields, { rect: { x: 0, y: 0 }, filename: 'PANEL\\Skorbis\\Pad_Cube' });
  D2RMM.writeJson(PAD.dir + 'horadriccubelayouthd.json', L);
  copyArt('pad_cube');
}

// Our stash with our four tabs, slot by slot as with the mouse (the runes lie with the gems in "Socketables").
function padStash() {
  const P = PAD.stash, B = 'basicstash_container', C = 'advancedstash_horadriccube', N = B + '/SharedStashTabContainer/StashNavigation';
  const L = padRead('bankexpansionlayouthd.json', ['background', 'BankTabs', B + '/grid', B + '/gold_amount', B + '/gold_withdraw', B + '/gold_max', N, 'advancedstash_gems',
    'advancedstash_materials', 'advancedstash_runes', C + '/horadriccube_grid', C + '/convert', C + '/horadriccube_cover', C + '/withdraw_button', 'PreviousSeasonToggleDisplay']);
  if (!L) return;
  const M = D2RMM.readJson(STASH_PATH), copy = (w) => JSON.parse(JSON.stringify(w)), { up, back } = P;
  const chronicle = findChild(M, 'ChTab');   // the Chronicle tab is the third of five
  L.fields = Object.assign({}, L.fields, { rect: P.rect, backgroundFile: (chronicle ? ['Personal', 'Shared', 'Personal', 'Socketables', 'Materials'] : ['Personal', 'Shared', 'Socketables', 'Materials']).map((n) => 'PANEL\\Skorbis\\Pad_Stash_' + n) });
  Object.assign(findPath(L, 'background').fields, { rect: { x: 0, y: 0 }, filename: 'PANEL\\Skorbis\\Pad_Stash_Personal' });
  const tabs = findPath(L, 'BankTabs'), ours = findPath(M, 'BankTabs');
  Object.assign(tabs.fields, copy(ours.fields), { tabLeftIndicatorPosition: P.prompts.left, tabRightIndicatorPosition: P.prompts.right });
  padMove(tabs, -back, -up);
  // the slots: ours, with the places of ours
  ['advancedstash_gems', 'advancedstash_materials', 'advancedstash_runes'].forEach((n) => {
    const to = findPath(L, n), from = findPath(M, n);
    to.children = copy((from.children || []).filter((c) => c.type === 'AdvancedStashSlotWidget'));
    to.children.forEach((c) => padMove(c, -back, -up));
    if (from.fields && from.fields.rect) to.fields = Object.assign({}, to.fields, { rect: copy(from.fields.rect) });
  });
  if (chronicle) padChronicle(L, copy(findChild(M, 'ChOff')), copy(chronicle));
  [B + '/grid', N, N + '/CurrentSharedStashText', C + '/horadriccube_grid', C + '/horadriccube_cover'].forEach((n) => {
    const to = findPath(L, n), from = findPath(M, n);
    if (to && from && n !== N + '/CurrentSharedStashText') padLike(to, from, up, back);
    else if (to && from) padLike(to, from, 8, 0);
  });
  findPath(L, N).fields.rect.y = P.pages;
  findPath(L, C + '/horadriccube_cover').fields.filename = findPath(M, C + '/horadriccube_cover').fields.filename;
  [['StashLeftArrow', 28], ['StashRightArrow', 612]].forEach(([n, x]) => { const w = findPath(L, N + '/' + n); if (w) w.fields.rect = { x, y: 5, width: 64, height: 64 }; });
  const box = findPath(L, C);
  box.fields = Object.assign({}, box.fields, { rect: copy((findPath(M, C).fields || {}).rect || { x: 0, y: 0 }) });
  findPath(L, C + '/convert').fields.rect = P.convert;
  findPath(L, C + '/withdraw_button').fields.rect = P.withdraw;
  padLike(findPath(L, B + '/gold_amount'), findPath(M, B + '/gold_amount'), 0, back);
  findPath(L, B + '/gold_amount').fields.rect.y = P.gold.y;
  findPath(L, B + '/gold_withdraw').fields.rect = P.gold;
  // it shares the box with the amount: in Large Font Mode it would lie over that one, then it keeps the normal size
  const most = (pointSize) => ({ pointSize, fontColor: '$FontColorGray', alignment: { h: 'right', v: 'center' }, spacing: '$MinimumSpacing' });
  Object.assign(findPath(L, B + '/gold_max').fields, { rect: P.max, style: most('$SmallFontSize'), altStyle: most(22), useAltStyleIfDoesntFit: true });
  if (stashSearchParts) padStashSearch(L, findPath(L, B));
  const season = findPath(L, 'PreviousSeasonToggleDisplay/ShowPreviousLadderSeasonToggle');
  if (season) season.fields.rect = P.season;
  D2RMM.writeJson(PAD.dir + 'bankexpansionlayouthd.json', L);
  ['personal', 'shared', 'socketables', 'materials'].forEach((name) => copyArt('pad_stash_' + name));
}

// The Chronicle tab with a controller: the same widgets in a box that stands where our stash for the mouse would begin, so the plugin's places stay
// right. The buttons of the stash are not there, so the plate goes down to the frame and the box at the bottom is wide (chronicle_layout.h, Pad*).
// New: ChPadGo = a button over the whole plate that shows nothing; while it has the game's focus, the buttons of the controller are the plugin's
// (chronicle_pad.inc). ChPadOn = the light around the button row's focus, ChPadBar + ChPadHint = our line over the game's button line, ChPadKeys = letters.
function padChronicle(L, off, tab) {
  const { up, back } = PAD.stash, K = PAD.keys;
  padMove(off, -back, -up);
  tab.fields.rect = { x: -back, y: -up };
  const c = tab.children, at = (name) => c.findIndex((w) => w.name === name), get = (name) => c[at(name)];
  const box = (name, x, y, width, height, r, g, b, a) => ({ type: 'RectangleWidget', name, fields: { rect: { x, y, width, height }, color: [r / 255, g / 255, b / 255, a === undefined ? 1 : a], visible: false } });
  const text = (name, x, y, width, height, t, pointSize, fontColor, h) => ({ type: 'TextBoxWidget', name, fields: { rect: { x, y, width, height }, text: t, visible: false,
    style: { pointSize, fontColor, fontFace: 'Exocet', alignment: { h: h || 'center', v: 'center' }, dropShadow: '$DefaultDropShadow', options: { lineWrap: false } } } });
  get('ChPlate').fields.filename = 'PANEL\\Skorbis\\Pad_Ch_Plate';
  get('ChBox').fields.filename = 'PANEL\\Skorbis\\Pad_Ch_Box';
  ['ChNameU', 'ChNameS', 'ChInfo', 'ChHint', 'ChNote'].forEach((n) => { get(n).fields.style.alignment.h = 'left'; });
  ['ChHint', 'ChNote'].forEach((n) => { get(n).fields.style.pointSize = 20; });
  get('ChHov').fields.color = [66 / 255, 50 / 255, 26 / 255, 1];
  // right and left lead out to the inventory, the plugin takes the D-pad as long as there is something of ours that way
  c.splice(at('ChPlate') + 1, 0, { type: 'ButtonWidget', name: 'ChPadGo', fields: { rect: { x: 95, y: 235, width: 1554, height: 1320 }, filename: 'PANEL\\Skorbis\\Pad_Empty',
    focusIndicatorVisible: false, navigation: { right: { panelBoundary: true } }, visible: false } }, box('ChPadOn', 0, 0, 10, 10, 255, 236, 180));
  c.splice(at('ChBox') + 1, 0, box('ChPadLine', 0, 0, 2, 10, 92, 82, 64));
  const keys = [box('ChPadKeysLine', 0, 0, K.width, K.height, 126, 100, 48), box('ChPadKeysBack', 2, 2, K.width - 4, K.height - 4, 10, 10, 11)];
  const each = (make) => K.rows.forEach((row, r) => row.split('').forEach((key, i) => keys.push(make(key, r * 10 + i, K.x + i * K.stepX, K.y + r * K.stepY))));
  each((key, i, x, y) => box('ChPadKeyBox' + i, x, y, K.cell, K.high, 34, 32, 29));
  keys.push(box('ChPadKeyOn', K.x, K.y, K.cell, K.high, 120, 92, 50));
  each((key, i, x, y) => text('ChPadKey' + i, x, y, K.cell, K.high, key.toUpperCase(), 26, '$FontColorWhite'));
  const end = K.y + K.rows.length * K.stepY;
  keys.push(text('ChPadKeysHelp', 0, end, K.width, K.height - end - 6, 'Up from the numbers: to the items that were found', 21, '$FontColorGoldYellow'));
  keys.forEach((w) => { w.fields.visible = true; });
  c.push({ type: 'Widget', name: 'ChPadKeys', fields: { rect: { x: 435, y: 1042, width: K.width, height: K.height }, visible: false }, children: keys },
    { type: 'ImageWidget', name: 'ChPadBar', fields: { rect: { x: 12, y: 1639 }, filename: 'PANEL\\Skorbis\\Pad_Ch_Bar', visible: false } },
    text('ChPadHint', 12, 1639, 2880, 103, '', '$MediumFontSize', '$FontColorLightGray'));
  L.children.push(off, tab);
  ['pad_ch_plate', 'pad_ch_box', 'pad_ch_bar', 'pad_empty'].forEach(copyArt);
}

// The Character window of the controller (it fills the plate): a lower bar with the name, all three columns on the same ten lines, our hover areas on
// the game's values, and the six values that the game does not show, in the game's boxes: the speeds above its four resistances, Physical
// Resistance below them. The plugin finds everything by name, as in the window for mouse and keyboard. The stick moves the pointer over the values, that shows the tooltips.
function padCharacter() {
  const P = PAD.character;
  const L = padRead('characterstatspanelhd.json', ['Background', ...Object.keys(P.bar), ...P.rows.reduce((all, row) => all.concat(row.slice(2)), [])]);
  if (!L) return;
  const copyOf = (name) => JSON.parse(JSON.stringify(findChild(L, name)));
  findChild(L, 'Background').fields.filename = 'PANEL\\Skorbis\\Pad_Character';
  Object.keys(P.bar).forEach((name) => { findChild(L, name).fields.rect.y = P.bar[name]; });
  P.rows.forEach(([line, dy, box, ...rest]) => {
    const by = P.top + P.step * line + dy - findPath(L, box).fields.rect.y;
    [box, ...rest].forEach((path) => shiftY(findPath(L, path), by));
  });
  const rows = [];
  [['PhysResist', 'skPhysicalResist', 'skTipPhysicalResist', 9], ['MoveSpeed', 'skMovementSpeed', 'skTipMovementSpeed', 0], ['AttackSpeed', 'skAttackSpeed', 'skTipAttackSpeed', 1],
    ['CastRate', 'skCastSpeed', 'skTipCastRate', 2], ['HitRecovery', 'skHitRecovery', 'skTipHitRecovery', 3], ['BlockRate', 'skBlockRecovery', 'skTipBlockRate', 4],
  ].forEach(([base, key, tip, line], i) => {
    const box = copyOf('PoisonResistanceBG'), title = copyOf('PoisonResistanceTitle'), value = copyOf('PoisonText');
    [box, title, value].forEach((w) => shiftY(w, P.step * (line - 8)));
    box.name = 'SkorbisPadRow' + i;
    Object.assign(title, { name: 'Skorbis' + base + 'Title', children: [{ type: 'FocusableWidget', name: 'Tooltip', fields: { fitToParent: true, tooltipString: '@' + tip, tooltipStyle: TIP_STYLE } }] });
    title.fields.text = '@' + key;
    Object.assign(value, { name: 'Skorbis' + base + 'Text',
      children: [{ type: 'FocusableWidget', name: 'Skorbis' + base + 'Tip', fields: { fitToParent: true, tooltipString: CHAR_STRINGS[key] + ': needs the Skorbis UI Bundle plugin.', tooltipStyle: TIP_STYLE } }] });
    value.fields.text = '--';
    rows.push(box, title, value);
  });
  L.children.splice(L.children.indexOf(findChild(L, 'PoisonText')) + 1, 0, ...rows);
  statTips(L);
  poolTips(L);
  attackTips(L);
  padStatBook(L);
  D2RMM.writeJson(PAD.dir + 'characterstatspanelhd.json', L);
  copyArt('pad_character');
  padAdvancedStats();
}

// The stat book in the Character window of the controller. Everything of it is hidden here: the plugin shows it and gives every widget its place
// (character_pad.h has all of them, for both looks), so without the plugin the window stays as it is. Two looks: "pages" (the attributes stay, the rest
// turns the pages) and "column" (the game's columns narrower, the book beside them). For the narrow look the game's boxes lie here a second time.
// SbPadGo = a button over the marked row that shows nothing; it carries the row's tooltip. SbPadBar + SbPadHint = our line over the game's button line.
// Two styles for each text: the plugin can not measure one, so what is too wide takes the second size.
function padStatBook(L) {
  const base = D2RMM.readJson(CHAR_PATH), GOLD = '$FontColorGoldYellow', GREY = { r: 125, g: 125, b: 125, a: 255 };
  // the names and our own numbers: smaller letters where the narrow look has no room. The game's numbers without a height (flatten) stay as they are
  const smaller = (path, size) => {
    const w = findPath(L, path), f = (w && w.fields) || {}, from = ((findPath(base, path) || {}).fields || {}).style || {};
    if (!f.rect || f.rect.height === 0 || f.useAltStyleIfDoesntFit || !f.style || typeof f.style !== 'object' || typeof from !== 'object') return;
    f.altStyle = Object.assign({}, JSON.parse(JSON.stringify(from)), JSON.parse(JSON.stringify(f.style)), { pointSize: size });
    f.useAltStyleIfDoesntFit = true;
  };
  [['Strength', 'Strength'], ['Dex', 'Dexterity'], ['Vitality', 'Vitality'], ['Energy', 'Energy']].forEach(([title, value]) => {
    smaller(title + 'Title', 34);
    ['', 'Blue', 'Red', 'Gold'].forEach((colour) => smaller('Skorbis' + value + 'Value' + colour, 32));
  });
  ['ArmorClassTitle', 'StaminaTitle', 'HPTitle', 'ManaTitle'].forEach((n) => smaller(n, 28));
  ['Fire', 'Cold', 'Lightning', 'Poison'].forEach((e) => smaller(e + 'ResistanceTitle', 28));
  ['PhysResist', 'MoveSpeed', 'AttackSpeed', 'CastRate', 'HitRecovery', 'BlockRate'].forEach((n) => { smaller('Skorbis' + n + 'Title', 28); smaller('Skorbis' + n + 'Text', 34); });

  const none = () => ({ x: 0, y: 0, width: 10, height: 10 });
  const picture = (name, file) => ({ type: 'ImageWidget', name, fields: { rect: { x: 0, y: 0 }, filename: 'PANEL\\' + file, visible: false } });
  const box = (name, r, g, b) => ({ type: 'RectangleWidget', name, fields: { rect: none(), color: [r / 255, g / 255, b / 255, 1], visible: false } });
  const text = (name, fontColor, size, small, more) => {
    const style = (pointSize) => Object.assign({ pointSize, fontColor, fontFace: 'Exocet', alignment: { h: 'center', v: 'center' }, dropShadow: '$DefaultDropShadow', options: { lineWrap: false } }, more);
    return { type: 'TextBoxWidget', name, fields: Object.assign({ rect: none(), text: '', style: style(size), visible: false }, small ? { altStyle: style(small), useAltStyleIfDoesntFit: true } : {}) };
  };
  const times = (n, make) => Array.from({ length: n }, (_, i) => make(i)).reduce((all, w) => all.concat(w), []);
  const under = [picture('SbPadLine', 'Skorbis\\Pad_St_Line'), picture('SbPadEnd', 'Skorbis\\Pad_St_End'),
    ...times(4, (i) => picture('SbPadAttr' + i, 'Skorbis\\Pad_St_Attr')), ...times(5, (i) => picture('SbPadOne' + i, 'Skorbis\\Pad_St_One')),
    ...times(3, (i) => picture('SbPadTwo' + i, 'Skorbis\\Pad_St_Two')), ...times(10, (i) => picture('SbPadRes' + i, 'Skorbis\\Pad_St_Res'))];
  const LABEL = { fontFace: 'Formal', alignment: { h: 'left', v: 'center' } };
  const VALUES = [['W', '$FontColorWhite'], ['R', '$FontColorRed'], ['B', '$FontColorBlue'], ['Y', '$FontColorYellow'], ['G', '$FontColorGreen'], ['M', '$FontColorLightPurple'],
    ['O', GOLD], ['Gr', GREY]];   // plugin Col order
  const over = [
    // the names of the pages, or the filter
    text('SbPadLT', '$FontColorWhite', '$MediumFontSize', 32), text('SbPadRT', '$FontColorWhite', '$MediumFontSize', 32),
    picture('SbPadPick', 'Skorbis\\Pad_St_Pick'), text('SbPadPickText', GOLD, '$XMediumFontSize', 32),
    ...times(7, (i) => [text('SbPadPage' + i, GREY, '$MediumFontSize', 32), text('SbPadPageOn' + i, '$FontColorWhite', '$MediumFontSize', 32)]), box('SbPadPageLine', 90, 190, 255),
    picture('SbPadScroll', 'Skorbis\\Pad_St_Scroll'), picture('SbPadKnob', 'AdvancedCharacterSheet\\AdvancedCharacterSheet_ScrollIndicator'),
    ...times(20, (i) => [picture('SbPadRow' + i, 'Skorbis\\Pad_St_Row'), picture('SbPadLow' + i, 'Skorbis\\Pad_St_Low'),
      text('SbPadL' + i, '$FontColorWhite', '$XMediumFontSize', 32, LABEL), text('SbPadLg' + i, GREY, '$XMediumFontSize', 32, LABEL),
      ...VALUES.map(([k, colour]) => text('SbPadV' + k + i, colour, '$XMediumFontSize', 30)),
      text('SbPadH' + i, GOLD, '$MediumFontSize', 32), box('SbPadHl' + i, 110, 96, 60), box('SbPadHr' + i, 110, 96, 60)]),
    text('SbPadMsg', GREY, '$XMediumFontSize', 0, { fontFace: 'Formal', options: { lineWrap: true } }),
    { type: 'ButtonWidget', name: 'SbPadGo', fields: { rect: none(), filename: 'PANEL\\Skorbis\\Pad_Empty', focusIndicatorVisible: false, tooltipString: ' ', tooltipStyle: TIP_STYLE, visible: false } },
    ...times(4, (i) => box('SbPadMark' + i, 214, 170, 80)),
    picture('SbPadBar', 'Skorbis\\Pad_Ch_Bar'), text('SbPadHint', '$FontColorLightGray', '$MediumFontSize'),
  ];
  L.children.splice(L.children.indexOf(findChild(L, 'StrengthBG')), 0, ...under);
  L.children.push(...over);
  ['row', 'low', 'attr', 'one', 'two', 'res', 'pick', 'line', 'end', 'scroll'].forEach((n) => copyArt('pad_st_' + n));
  ['pad_ch_bar', 'pad_empty'].forEach(copyArt);
}

// Advanced Stats of the controller: the same picture and bar as the Character window (its places are 12, -346 away from there), so the list gets the
// 136 rows.
function padAdvancedStats() {
  const P = PAD.character, less = 136;
  const parts = ['Divider', 'ClickCatcher', 'ScrollBackground', 'ScrollBar', 'Title', 'ListContainer'];
  const L = padRead('advancedstatspanelhd.json', ['Background', ...Object.keys(P.bar), ...parts]);
  if (!L) return;
  const back = findChild(L, 'Background').fields;
  back.filename = 'PANEL\\Skorbis\\Pad_Character';
  Object.keys(P.bar).forEach((name) => { findChild(L, name).fields.rect.y = back.rect.y + P.bar[name]; });
  parts.forEach((name) => {
    const r = findChild(L, name).fields.rect;
    r.y = (r.y || 0) - less;
    if (typeof r.height === 'number' && name !== 'Title') r.height += less;
  });
  findChild(L, 'ScrollBackground').fields.filename = 'PANEL\\Skorbis\\Pad_Stats_Scroll';
  D2RMM.writeJson(PAD.dir + 'advancedstatspanelhd.json', L);
  copyArt('pad_stats_scroll');
}

// The stash search with a controller (plugin: stash_pad.inc). All parts of the search, in a box that stands where our stash for the mouse would
// begin, so the plugin's places stay right. The page grid between stash and inventory stays away, there is no room for it. New: a button on the search
// field (Personal) and on the page bar (Shared), the D-pad comes from the cells above, and letters to pick.
function padStashSearch(L, basic) {
  const P = PAD.stash, K = PAD.keys, NAME = 'SkorbisStashPad';
  const parts = JSON.parse(JSON.stringify(stashSearchParts));
  Object.assign(parts.find((w) => w.name === 'SsBar').fields, { filename: 'PANEL\\Skorbis\\Pad_Stash_Search' });
  const box = (name, x, y, width, height, c, a) => ({ type: 'RectangleWidget', name, fields: { rect: { x, y, width, height }, color: [c[0] / 255, c[1] / 255, c[2] / 255, a] } });
  const text = (name, x, y, width, height, t, size, fontColor) => ({ type: 'TextBoxWidget', name, fields: { rect: { x, y, width, height }, text: t,
    style: { pointSize: size, fontColor, fontFace: 'Exocet', alignment: { h: 'center', v: 'center' }, dropShadow: '$DefaultDropShadow', options: { lineWrap: false } } } });
  const each = (make) => K.rows.reduce((all, row, r) => all.concat(row.split('').map((key, c) => make(key, r * 10 + c, K.x + c * K.stepX, K.y + r * K.stepY))), []);
  const letters = { type: 'Widget', name: NAME + 'Keys', fields: { rect: { x: 0, y: 0, width: K.width, height: K.height }, visible: false }, children: [
    box(NAME + 'KeysLine', 0, 0, K.width, K.height, [126, 100, 48], 1), box(NAME + 'KeysBack', 2, 2, K.width - 4, K.height - 4, [10, 10, 11], 1),
    ...each((key, i, x, y) => box(NAME + 'KeyBox' + i, x, y, K.cell, K.high, [34, 32, 29], 1)),
    box(NAME + 'KeyOn', K.x, K.y, K.cell, K.high, [120, 92, 50], 1),
    ...each((key, i, x, y) => text(NAME + 'Key' + i, x, y, K.cell, K.high, key.toUpperCase(), 26, '$FontColorWhite')),
    text(NAME + 'KeysHelp', 0, K.y + K.rows.length * K.stepY, K.width, K.height - K.y - K.rows.length * K.stepY - 6, '', 21, '$FontColorGoldYellow'),
  ] };
  const next = { type: 'Widget', name: NAME + 'Next', fields: { rect: { x: 435, y: 1340, width: K.width, height: 60 }, visible: false }, children: [
    box(NAME + 'NextLine', 0, 0, K.width, 60, [126, 100, 48], 1), box(NAME + 'NextBack', 2, 2, K.width - 4, 56, [10, 10, 11], 1),
    text(NAME + 'NextText', 0, 0, K.width, 60, '', 26, '$FontColorGoldYellow')] };
  // while the letters are open: what the buttons do, over the game's own line at the bottom, which still names the search field under them
  const line = { type: 'Widget', name: NAME + 'Line', fields: { rect: { x: 12, y: 1639, width: 2880, height: 103 }, visible: false }, children: [
    { type: 'ImageWidget', name: NAME + 'LineBar', fields: { rect: { x: 0, y: 0 }, filename: 'PANEL\\Skorbis\\Pad_Ch_Bar' } },
    text(NAME + 'LineText', 0, 0, 2880, 103, '\uE013 Pick     \uE015 Delete     \uE016 Space     \uE014 Clear / Close', 26, '$FontColorLightGray')] };
  L.children.push({ type: 'Widget', name: NAME, fields: { rect: { x: -P.back, y: -P.up } }, children: [...parts, letters, next, line] });
  const gold = findChild(basic, 'gold_withdraw'), grid = findChild(basic, 'grid'), button = NAME + 'Open';
  gold.fields.navigation = Object.assign({}, gold.fields.navigation, { up: { name: button } });
  gold.fields.focusIndicatorPadding = Object.assign({}, gold.fields.focusIndicatorPadding, { top: 6, bottom: 14 });   // the game's 50 and 40 = over the search field
  grid.fields.navigation = Object.assign({}, grid.fields.navigation, { down: { name: button } });
  basic.children.push({ type: 'ButtonWidget', name: button, fields: { rect: P.search, filename: 'PANEL\\Skorbis\\Pad_Empty',
    navigation: { right: { panelBoundary: true }, up: { name: 'grid' }, down: { name: 'gold_withdraw' } }, buttonLegendAction: 'select', buttonLegendString: '@skStashSearch' } });
  ['pad_stash_search', 'pad_empty', 'pad_ch_bar'].forEach(copyArt);
}

// The same parts as in our window for the mouse, at the places of the controller's window.
function padMercenary() {
  SkorbisMercWindow.PAD_FILES.forEach((file) => {
    const path = 'global\\ui\\layouts\\' + file, L = D2RMM.readJson(path);
    if (!findChild(L, 'SkorbisMercPhysResistText') || findChild(L, 'SkorbisMercFireTip')) return;
    mercTips(L, '@');
    // the low title boxes of mercTips would switch to the small letters
    ['Fire', 'Cold', 'Lightning', 'Poison'].forEach((e) => { delete findChild(L, e + 'ResistanceTitle').fields.useAltStyleIfDoesntFit; });
    mercSkillTips(L);
    D2RMM.writeJson(path, L);
  });
}

function controllerWindows() {
  if (config.characterWindow) padCharacter();
  if (config.mercenaryWindow) padMercenary();
  const beside = config.inventoryGrid === true && padInventory();
  if (!config.stashGrid) return;
  if (config.cubeGrid) padCube();
  // 16 columns reach into the game's inventory, only ours leaves the room for them
  if (beside) padStash();
  else console.warn('With a controller: the stash keeps the look and size of the game, it needs "Inventory 10x6". Items in its new cells show only with the mouse.');
}
// The small parts of the HUD and the item grids: the same widgets as in the layouts for mouse and keyboard (whatever the options put there),
// the plugin finds them by name. The orbs are as big as there. The experience bar is longer, so its marks have a picture and places of their
// own; the belt stands elsewhere, the plugin knows where (belt_notches.cpp). Runs after everything that changes the HUD and the grids.
function controllerHud() {
  const copyOf = (widget) => JSON.parse(JSON.stringify(widget));
  const ours = (widget, prefix) => ((widget && widget.children) || []).filter((c) => c && String(c.name || '').startsWith(prefix)).map(copyOf);
  const from = D2RMM.readJson(HUD_PANEL_PATH), H = PAD.hud;
  const L = padRead('hudpanelhd.json', ['HealthBall', 'ManaBall', 'ExpBar', 'Belt']);
  if (L) {
    let added = 0;
    const put = (list, at, widgets) => { list.splice(at, 0, ...widgets); added += widgets.length; };
    ['HealthBall', 'ManaBall'].forEach((name) => {
      const ball = findChild(L, name);
      ball.children = ball.children || [];
      put(ball.children, ball.children.length, ours(findChild(from, name), 'SkorbisOrb'));
    });
    put(L.children, L.children.indexOf(findChild(L, 'Belt')) + 1, ours(from, 'SkNotch'));
    const xp = ours(from, 'SkXp');
    xp.forEach((w) => {
      const number = /^SkXpNum(\d)$/.exec(w.name);
      if (w.name === 'SkXpMarks') Object.assign(w.fields, { rect: { x: H.xp.x, y: H.xp.y }, filename: 'PANEL\\Skorbis\\Xp_Marks_Pad' });
      else if (number) Object.assign(w.fields.rect, { x: Math.round(H.xp.x + H.xp.first + H.xp.step * (number[1] - 1)) - 40, y: H.xp.y - 4 });
    });
    if (xp.length) copyArt('xp_marks_pad');
    put(L.children, L.children.indexOf(findChild(L, 'ExpBar')) + 1, xp);
    // Mini Views: the same parts in the HUD, and the own panel at the place of this HUD (the plugin uses it only when both stand at the same place)
    const views = ours(from, 'SkMv'), at = L.fields && L.fields.rect;
    if (views.length && at && typeof at.x === 'number' && typeof at.y === 'number') {
      put(L.children, 0, views);
      D2RMM.writeJson(PAD.dir + 'skorbis-ui-bundle\\MiniViewshd.json', {
        type: 'Panel', name: 'skorbis-ui-bundle/MiniViews',
        fields: { priority: -50, anchor: { x: 0.5, y: 1 }, rect: { x: at.x, y: at.y, width: 2952, height: 764 } },
        children: views.map(copyOf),
      });
    }
    if (added) D2RMM.writeJson(PAD.dir + 'hudpanelhd.json', L);
  }
  // Item Quantity: [layout, grid in the controller layout, layout with the widgets, grid there]
  if (!config.itemQuantity) return;
  [['playerinventoryoriginallayouthd.json', INV_ORIG, [['grid', 'grid']]], ['playerinventoryexpansionlayouthd.json', INV_EXP, [['grid', 'grid']]],
    ['bankexpansionlayouthd.json', STASH_PATH, [['basicstash_container/grid', 'grid'], ['advancedstash_horadriccube/horadriccube_grid', 'horadriccube_grid']]],
    ['horadriccubelayouthd.json', CUBE_PATH, [['grid', 'grid']]]].forEach(([file, path, grids]) => {
    const layout = padRead(file, grids.map(([to]) => to));
    if (!layout) return;
    const source = D2RMM.readJson(path);
    grids.forEach(([to, name]) => {
      const grid = findPath(layout, to);
      grid.children = (grid.children || []).concat(ours(findDeep(source, name), 'SkQty'));
    });
    layout.children.push(...ours(source, 'SkQtyE'));   // beside the two hands
    D2RMM.writeJson(PAD.dir + file, layout);
  });
}
// ==== end: with a controller ====

if (config.characterWindow) characterWindow();
if (config.mercenaryWindow) mercenaryWindow();
// always: the plugin shows the Physical Resistance row also when the Skorbis Merc Bundle built the window
addStrings({ skPhysicalResist: CHAR_STRINGS.skPhysicalResist, skTipPhysicalResist: CHAR_STRINGS.skTipPhysicalResist });
// the stat book comes with the tall window; its on/off is the plugin's Advanced Stats module (Options > Extensions) -
// all its widgets start hidden, so with the module off the window shows the game's own list
if (config.advancedStatsWindow) {
  advancedStatsWindow();
  statBook();
}
if (config.inventoryGrid) inventoryGrid();
inventoryFrames();
if (config.stashGrid) stashGrid();
if (config.cubeGrid) {
  if (config.stashGrid) cubeGrid();
  else console.warn('Horadric Cube 6x6 needs "Stash 16x12" (the stash tabs show the cube grid) - cube left at 3x4.');
}
if (config.stashSearch) {
  if (config.stashGrid) stashSearch();
  else console.warn('Stash search needs "Stash 16x12" (its positions are made for the 16x12 stash) - left out.');
}
if (config.chronicleTab) {   // after the stash search: goes below its widgets
  if (config.stashGrid) chronicleTab();
  else console.warn('Chronicle tab needs "Stash 16x12" - left out.');
}
controllerWindows();
if (config.beltNotches) beltNotches();
if (config.orbValues) orbValues();
if (config.itemQuantity) itemQuantity();
if (config.gameTimer) gameTimer();
if (config.smallMap) smallMap();
// the clock of the map text (game option Show Clock): the game has one format per language, mostly 12 hours
if (config.clockFormat === '24h') addStrings({ HUDWarningsShowClockFormat: '%H:%M' });
else if (config.clockFormat === '12h') addStrings({ HUDWarningsShowClockFormat: '%I:%M %p' });
if (config.miniViews) miniViews();
if (config.statusHud) statusHud();
if (config.skillKeyBar) skillKeyBar();
if (config.xpBar) xpBar();
controllerHud();
// Monster HUD: 'skorbis' = our layout for the plugin's Monster HUD; 'native' = write NO hudmonsterhealthhd.json (D2RLoader's
// native monster HUD draws the full HUD only when the mod has no such file; the plugin module then stays off).
if (config.monsterHudMode === 'native') {
  console.log('Monster HUD: Native chosen - no hudmonsterhealthhd.json written. Turn on "Show monster details" in the D2RLoader settings (cog under Play > Gameplay > User Interface).');
} else {
  monsterHud();
}
if (stashSearchParts) addStrings({ skStashSearch: 'Search Stash' });   // the button of padStashSearch; last, so no other text gets another number
flushStrings();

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

// ---------------------------------------------------------------------------------------
// Large Font Mode (the game's option): last step, on the finished layouts. How it works and all sizes: the shared block above.
// ---------------------------------------------------------------------------------------
function largeFont() {
  const LF = SkorbisLargeFont;
  // our tall windows are scaled at the screen edges and get larger text. A window that is not ours (option off) grows by itself in the game's
  // large look, so only our own texts in it keep their size there.
  const FOLDER = 'PANEL\\Skorbis', { scale } = LF.WINDOW;
  LF.art(ART, [1162, 1633, 1750]);
  const tall = (file, name, side, options) => LF.edit(file, (L) => {
    if (LF.place(L, name, side, FOLDER)) LF.text(L, options);
    else LF.text(L, { only: /^S[ks]/, percent: 100 });
  });
  tall('characterstatspanelhd.json', 'Character', 'left', { at: [[/^Skorbis(Strength|Dexterity|Vitality|Energy)Value/, 104]] });   // 4 digits in 80 units
  tall('hirelinginventorypanelhd.json', 'Merc', 'left');
  tall('bankexpansionlayouthd.json', 'Stash', 'left', { at: [[/^SsNHint$|^Ch(Sm)?[RQ]\d+$|^ChBKt|^ChRow/, 100]] });   // Ch...: one line without room for more
  tall('horadriccubelayouthd.json', 'Cube', 'left');
  tall('playerinventoryoriginallayouthd.json', 'Inventory', 'right');
  LF.edit('playerinventoryexpansionlayouthd.json', (L) => LF.text(L, config.inventoryGrid ? {} : { only: /^Sk/, percent: 100 }));
  // Advanced Stats stands beside the Character / Mercenary window: 1162 wide, or the game's own 1162 x 1.16
  if (config.advancedStatsWindow) LF.edit('advancedstatspanelhd.json', (L) => {
    const both = config.characterWindow && config.mercenaryWindow;
    LF.rect(L, both ? 'RectAdvStats' : 'RectAdvStatsWide', { x: both ? Math.round(1162 * scale) : 1348, scale });
    LF.text(L, { at: [[/^SbFilter$/, 104]] });
    LF.each(L, (w) => { if (/^SbDdTile\d+$/.test(w.name)) LF.rect(w, w.name, { height: 54 }); });   // the list's rows overlap: no gaps where the scale ends between two pixels
  });
  // HUD: the game makes $MediumFontSize larger by itself (26 -> 32), so rows need more room and tight boxes a smaller step
  if (config.orbValues) LF.edit('hudpanelhd.json', (L) => LF.each(L, (w) => {
    if (w.name === 'SkorbisOrbValue') w.fields.style.pointSize = LF.key('OrbValue', '$XMediumLargeFontSize', 37);
    if (w.name === 'SkorbisOrbPercent') w.fields.style.pointSize = LF.key('OrbPercent', '$XLargeFontSize', 44);
  }));
  LF.edit('skorbis-ui-bundle\\BuffHudhd.json', (L) => {
    LF.text(L, { percent: LF.FREE });
    LF.each(L, (w) => { if (w.name === 'Stacks') LF.rect(w, 'BuffStacks', { x: 22, width: 70 }); });
  });
  LF.edit('hudwarningshd.json', (L) => {   // one line of the map text is 39 high, large 48
    LF.fields(findChild(L, 'SkGameTimerWrapper'), 'Timer', { minHeight: 47, marginTop: -60, marginBottom: 60 });
    LF.rect(findChild(L, 'SkMapGameText'), 'MapGameText', { height: 192 });
  });
  if (config.monsterHudMode !== 'native') LF.edit('hudmonsterhealthhd.json', (L) => {
    [['LevelType', 50], ['Affixes', 46], ['Aura', 46], ['Resistances', 66]].forEach(([name, height]) => LF.rect(findChild(L, name), 'Monster' + name, { height }));
    LF.rect(findChild(L, 'ResistancesBottomLine'), 'MonsterResLine', { y: 341 });   // the numbers reach lower
  });
  LF.finish();
}
largeFont();
