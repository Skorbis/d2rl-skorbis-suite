// Skorbis UI Bundle - data part (D2RMM mod).
// Every feature EDITS the game files it needs (read -> change -> write), so it also works on top of other D2RMM mods.
// Each feature has its own on/off option in mod.json.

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
    L.children.splice(L.children.indexOf(w) + 1, 0, hoverArea('SkorbisMercSkill' + i + 'Tip', { x: -6000, y: r.y, width: 78, height: 78 }, 'Skill'));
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
    if (t) { t.fields.rect = { x: COL.left.title, y: ROWS[row], width: 319, height: 58 }; box.push(t); }
    if (v) { v.fields.rect = { x: COL.left.value, y: ROWS[row], width: 153, height: 58 }; box.push(v); }
  });
  // names stay as Stat Tooltips expects them
  [['PhysResist', 'skPhysicalResist', 'skTipPhysicalResist', 'left', 4],
    ['MoveSpeed', 'skMovementSpeed', 'skTipMovementSpeed', 'right', 0],
    ['AttackSpeed', 'skAttackSpeed', 'skTipAttackSpeed', 'right', 1],
    ['CastRate', 'skCastSpeed', 'skTipCastRate', 'right', 2],
    ['HitRecovery', 'skHitRecovery', 'skTipHitRecovery', 'right', 3],
    ['BlockRate', 'skBlockRecovery', 'skTipBlockRate', 'right', 4],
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
    // Physical Resistance: title + value, outside the screen (x) until the UI Bundle plugin moves them under Fire's x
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
    return true;
  }

  return { PATH, SKILLS, build };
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
  L.children.splice(hinge ? L.children.indexOf(hinge) + 1 : 3, 0, JSON.parse(JSON.stringify(SIDEBAR_TOP)));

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
const SS_PALETTE = [[215, 215, 215], [199, 179, 119], [0, 255, 0], [255, 255, 100], [110, 110, 255], [255, 168, 0], [220, 90, 70], [110, 110, 110],
  [255, 140, 140], [255, 190, 120], [255, 235, 160], [180, 240, 140], [140, 230, 200], [150, 215, 255], [180, 170, 255], [230, 160, 255],
  [230, 60, 60], [240, 130, 30], [230, 200, 40], [90, 200, 60], [40, 190, 160], [60, 150, 240], [120, 100, 240], [200, 80, 220],
  [150, 30, 30], [160, 80, 20], [150, 130, 30], [40, 120, 40], [20, 110, 100], [30, 80, 160], [70, 50, 150], [120, 40, 130],
  [255, 255, 255], [170, 170, 170], [120, 120, 120], [80, 80, 80], [160, 130, 90], [120, 95, 60], [196, 156, 100], [240, 220, 180]];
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
  c.push(text('SsBarG', 585, 1433, 540, 58, 'Search Items...', exb(26, PH)));
  c.push(text('SsBarTO', 585, 1433, 540, 58, '', exb(26, ORANGE)));
  c.push(text('SsBarTB', 585, 1433, 540, 58, '', exb(26, HLB)));
  c.push(text('SsBarTP', 585, 1433, 540, 58, '', exb(26, HLP)));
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
  c.push(text('SsPInX', 1157, 1335, 40, 70, 'x', exb(26, rgb([200, 200, 200]), 'center')));
  // Stash Navigation > Shared Page Grid: the gap
  // between Stash and Inventory. Search box 465 x 70 at 1745,190; cells 150 x 131, pitch 151 x 132, 3 x 11 from 1745,262 (last row
  // flush with the stash bottom 1713; all 6 units UP = box 184, cells from 256, bottom 1707 =
  // the stash frame's bottom line, measured in game); thin scroll bar at 2200 (all 8 units left, even gaps to both windows). All text Exocet pointSize 26
  // = the page bar "Page 36 / 99". Text has no colour codes -> a pool of text widgets per note colour (number + note in the page
  // colour, default page-bar gold). Design: Unique OC's Stash Page Grid (look only, none of his code or art).
  const SG = { X: 1745, Y: 256, CW: 150, CH: 131, PX: 151, PY: 132, N: 33, ROWS: 12 };
  const ex = (size, color, h) => ({ pointSize: size, fontColor: color, fontFace: 'Exocet', alignment: { h: h || 'center', v: 'center' },
    dropShadow: '$DefaultDropShadow', options: { lineWrap: false } });
  c.push({ type: 'FocusableWidget', name: 'SgCatch', fields: { rect: { x: 1742, y: 180, width: 471, height: 1527 }, visible: false } });
  c.push(img('SgBox', 1745, 184, 'sg_box'));
  c.push(text('SgBoxG', 1763, 184, 420, 70, 'Search Pages...', ex(26, PH, 'left')));
  c.push(text('SgBoxTO', 1763, 184, 400, 70, '', ex(26, ORANGE, 'left')));
  c.push(text('SgBoxTB', 1763, 184, 400, 70, '', ex(26, HLB, 'left')));
  c.push(text('SgBoxTP', 1763, 184, 400, 70, '', ex(26, HLP, 'left')));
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
  // colour pools: N = numbers + notes (26, centred), S = long notes (21, centred), L = result notes (26, left)
  SS_PALETTE.forEach((col, k) => {
    const gold = k === 1;
    for (let i = 0; i < (gold ? 48 : k === 7 ? 36 : 10); i++) c.push(text('SgN' + k + '_' + i, 0, 0, 150, 44, '', ex(26, rgb(col), 'center')));
    for (let i = 0; i < (gold ? 16 : 6); i++) c.push(text('SgS' + k + '_' + i, 0, 0, 150, 40, '', ex(21, rgb(col), 'center')));
  });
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
  SS_PALETTE.forEach((col, k) => {
    for (let i = 0; i < (k === 1 ? 16 : 4); i++) {
      c.push(text('SpN' + k + '_' + i, 0, 0, 208, 40, '', ex(26, rgb(col), 'center')));
      c.push(text('SpS' + k + '_' + i, 0, 0, 208, 36, '', ex(21, rgb(col), 'center')));
    }
  });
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
  c.push(rect('SlGr', 0, 0, 6, 100, [40, 36, 28]));
  c.push(rect('SlKn', 0, 0, 6, 40, [199, 179, 119]));
  for (let i = 0; i < SL.HEADS; i++) {
    c.push(text('SlH' + i, 0, 0, 600, 38, '', ex(21, GOLD, 'left')));
    c.push(rect('SlDiv' + i, 0, 0, 600, 2, [110, 92, 52], 150));
  }
  c.push(text('SlNone', 0, 0, 600, 51, '', ex(21, PH, 'left')));
  SS_PALETTE.forEach((col, k) => {
    for (let i = 0; i < (k === 1 ? 20 : 6); i++) c.push(text('SgL' + k + '_' + i, 0, 0, 300, 51, '', ex(26, rgb(col), 'left')));
  });
  // list text pools (plugin XPoolN): quality colours, detail grey, separator, match blue / orange, red, gold, match purple
  SL_COLOURS.forEach((col, k) => {
    for (let i = 0; i < SL.POOL[k]; i++) c.push(text('SlX' + k + '_' + i, 0, 0, 300, 51, '', ex(26, col, 'left')));
  });
  SEARCH.forEach(([key, line]) => { for (let i = 0; i < SL.U; i++) c.push(rect('SlU' + key + '_' + i, 0, 0, 40, 2, line)); });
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
  c.push(text('SlPv', 0, 0, 600, 400, '', { pointSize: 26, fontColor: WHITE, fontFace: 'Exocet', alignment: { h: 'center', v: 'center' },
    dropShadow: '$DefaultDropShadow', options: { lineWrap: false, newlineHandling: 'standard' } }));
  // note editor (panel art has the field + the 40 swatches)
  // note editor, design B (Skorbis' pick): page-cell look - a live page cell (number +
  // note in the picked colour) top left, title + input box beside it, the 40 swatches (in the panel art), Save / Clear cell tiles
  c.push(img('SsNote', 0, 0, 'sn_panel'));
  c.push(img('SsNCell', 0, 0, 'sg_cell'));
  c.push(img('SsNCur', 0, 0, 'sg_cur'));
  c.push(img('SsNBox', 0, 0, 'sn_box'));
  c.push(text('SsNTitle', 0, 0, 272, 40, '', ex(21, GOLD, 'left')));
  c.push(text('SsNHint', 0, 0, 244, 70, 'Type a note...', ex(26, PH, 'left')));
  c.push(img('SsNSel', 0, 0, 'sn_sel'));
  c.push(img('SsNSave', 0, 0, 'sn_btn_lit'));
  c.push(img('SsNClear', 0, 0, 'sn_btn'));
  c.push(text('SsNSaveL', 0, 0, 212, 66, 'Save', ex(26, GOLD, 'center')));
  c.push(text('SsNClearL', 0, 0, 212, 66, 'Clear', ex(26, rgb([200, 200, 200]), 'center')));
  SS_PALETTE.forEach((col, k) => {
    c.push(text('SsNT' + k, 0, 0, 244, 70, '', ex(26, rgb(col), 'left')));     // typed text in the input box
    c.push(text('SsNPN' + k, 0, 0, 150, 44, '', ex(26, rgb(col), 'center')));  // live cell: page number
    c.push(text('SsNPT' + k, 0, 0, 150, 44, '', ex(26, rgb(col), 'center')));  // live cell: note
  });
  L.children.push(...c);
  D2RMM.writeJson(STASH_PATH, L);
  [1116, 880].forEach((w) => [100, 64, 32, 16, 8, 4, 2, 1].forEach((h) => copyArt('sl_bg_' + w + '_' + h)));
  ['sn_panel', 'sn_box', 'sn_btn', 'sn_btn_lit', 'sn_sel', 'sl_sel_arrow', 'sl_sel_arrow_o', 'sl_sel_arrow_p', 'ss_bar', 'ss_belt', 'sg_box', 'sg_cell', 'sg_cur', 'sg_match',
    'sp_box', 'sp_cell', 'sp_cur'].forEach(copyArt);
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

// Belt Notches: 16 image widgets SkNotch00-15 right after the Belt; sprites notch_<dot|barh|barv>_<c|h><nn> / _other / _empty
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
    for (let i = 0; i < 40; i++) {
      const n = String(i).padStart(2, '0');
      copyArt('notch_' + s + '_c' + n);
      copyArt('notch_' + s + '_h' + n);
    }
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

// Mini Views: see-through copies of the Charm Inventory (far left, its size = the module's size setting) + the Belt above it and of the Inventory + Horadric Cube
// (far right) at the screen edges. Per view v = C charm, B belt, I inventory, X cube: SkMv<v>Fill / Grid / Veil images, SkMv<v>T##
// item backgrounds (not the belt), SkMv<v>P## item pictures, SkMv<v>Lbl label; the plugin places them and picks the sprites
// (tools/gen_miniview_sprites.py; the "Tiles" belt uses the Belt Notches dots). The pools go into HUDPanel (first children = under
// every HUD part) and into our own loader panel skorbis-ui-bundle/MiniViews: priority -50 = above the automap (-110), below the
// windows (0..10) and their side art (-1), root anchor + rect = HUDPanelHD's, so the plugin's HUD-unit rects fit both parents.
const MINI_VIEWS = [['C', 120, true, 'left'], ['B', 16, false, 'left'], ['I', 60, true, 'right'], ['X', 36, true, 'right']];
const MINI_SPRITE_VIEWS = ['charm_5x4', 'charm_10x4', 'charm_6x6', 'charm_10x6', 'charm_10x8', 'charm_10x12', 'inv', 'cube', 'belt1', 'belt2', 'belt3', 'belt4'];
const MINI_QUALITIES = ['unique', 'set', 'rare', 'magic', 'crafted', 'normal'];
const MINI_PANEL_PATH = 'global\\ui\\layouts\\skorbis-ui-bundle\\MiniViewshd.json';
function miniViews() {
  MINI_SPRITE_VIEWS.forEach((v) => {
    copyArt('minigrid_' + v);
    copyArt('miniveil_' + v);
    [4, 6, 7, 8, 9, 10].forEach((a) => copyArt('minifill_' + v + '_' + a));
  });
  for (let w = 1; w <= 2; w++) {
    for (let h = 1; h <= 4; h++) {
      copyArt('minitint_' + w + 'x' + h);
      MINI_QUALITIES.forEach((q) => copyArt('minitile_' + q + '_' + w + 'x' + h));
    }
  }
  if (!config.beltNotches) {   // the "Tiles" belt shows the Belt Notches dots
    copyArt('notch_dot_other');
    for (let i = 0; i < 40; i++) {
      const n = String(i).padStart(2, '0');
      copyArt('notch_dot_c' + n);
      copyArt('notch_dot_h' + n);
    }
  }
  const img = (name) => ({ type: 'ImageWidget', name: name, fields: { rect: { x: -4000, y: 0 }, filename: 'PANEL\\Skorbis\\MiniFill_cube_10' } });
  const two = (i) => String(i).padStart(2, '0');
  const mini = [];
  MINI_VIEWS.forEach(([v, count, tint, side]) => {
    mini.push(img('SkMv' + v + 'Fill'), img('SkMv' + v + 'Grid'));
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

// ---------------------------------------------------------------------------------------
// Inventory Button Slots: 4 general button slots under the inventory grid (98 x 98 at y 1526, x 126 / 256 / 812 / 942; the gold
// box stays free). Every button = its own child layout of the stock player inventory (the plugin registers it with
// PanelService::registerChildLayout): root ImageWidget skorbis-ui-bundle/<id> (transparent skbtn_base, hidden), the 4-frame
// ButtonWidget at {0,0}. The plugin moves the root into the slot picked in Options > Extensions and shows it. Always written
// (tiny, hidden until a slot holds it). Sprites: tools/gen_slot_buttons.py (base), tools/gen_charm_art.py (charm button).
// NO onClickMessage: the plugin binds the click (WidgetService::setWidgetEventMessage); a layout message with our own target
// makes the game assert "Missing message value list registration". Hover frame + tooltip work without it.
// ---------------------------------------------------------------------------------------
const SLOT_BUTTONS = [
  ['SkCharmBtn', 'CharmInv_Button', 'Charm Inventory'],
];
function inventorySlots() {
  copyArt('skbtn_base');
  SLOT_BUTTONS.forEach(([id, sprite, tooltip]) => {
    copyArt(sprite.toLowerCase());
    D2RMM.writeJson('global\\ui\\layouts\\skorbis-ui-bundle\\' + id + 'hd.json', {
      type: 'ImageWidget', name: 'skorbis-ui-bundle/' + id,
      fields: { rect: { x: 812, y: 1526, width: 98, height: 98 }, filename: 'PANEL\\Skorbis\\SkBtn_Base', visible: false },
      children: [{
        type: 'ButtonWidget', name: id + 'Btn',
        fields: { rect: { x: 0, y: 0 }, filename: 'PANEL\\Skorbis\\' + sprite, normalFrame: 0, pressedFrame: 1, disabledFrame: 2,
          hoveredFrame: 3, tooltipString: tooltip, sound: 'cursor_menu_select_hd' },
      }],
    });
  });
}

// ---------------------------------------------------------------------------------------
// Charm Inventory: the window of the plugin's own Charm Inventory module (charm_inventory.cpp). One layout per size,
// always written: skorbis-ui-bundle/charmpanel_<size>hd.json, root skorbis-ui-bundle/CharmPanel_<size>, grid
// skorbis-ui-bundle/CharmGrid. The plugin registers only the panel of the size picked in Options > Extensions > Charm
// Inventory (restart). One look for all sizes (1162 x 1713, knot pattern, art from tools/gen_charm_art.py - built from Dimentio's
// art with his permission). Title = game string skCharmInventory. Button: Inventory Buttons slot (SkCharmBtn, see above).
// ---------------------------------------------------------------------------------------
const CHARM_SIZES = {
  half: { cells: { x: 5, y: 4 }, grid: { x: 336, y: 1103 } },
  default: { cells: { x: 10, y: 4 }, grid: { x: 91, y: 1103 } },
  double: { cells: { x: 10, y: 8 }, grid: { x: 91, y: 711 } },
  triple: { cells: { x: 10, y: 12 }, grid: { x: 91, y: 319 } },
  six: { cells: { x: 6, y: 6 }, grid: { x: 287, y: 907 } },
  '10x6': { cells: { x: 10, y: 6 }, grid: { x: 91, y: 907 } },
};

function charmPanel(size) {
  const s = CHARM_SIZES[size];
  const W = 1162, H = 1713;
  const root = 'skorbis-ui-bundle/CharmPanel_' + size;
  const n = (name) => 'skorbis-ui-bundle/Charm' + name;
  return {
    type: 'Panel', name: root,
    fields: { priority: 10, rect: { x: 236, y: -857, width: W, height: H }, anchor: '$LeftPanelAnchor' },
    children: [
      { type: 'ClickCatcherWidget', name: n('LeftClickCatcher'), fields: { rect: { x: -236, y: 0, width: 740, height: 2160 } } },
      { type: 'ImageWidget', name: n('LeftBorderImage'), fields: { rect: { x: -236, y: 0 }, filename: '$LeftSideSprite' } },
      { type: 'ClickCatcherWidget', name: n('PanelClickCatcher'), fields: { rect: { x: 0, y: 0, width: W, height: H } } },
      { type: 'ImageWidget', name: n('Background'),
        fields: { rect: { x: 0, y: 0, width: W, height: H }, filename: 'PANEL\\Skorbis\\CharmInv_Bg_' + size } },
      { type: 'ImageWidget', name: n('LeftHinge'), fields: { rect: { x: -236, y: 836 }, filename: '$LeftHingeSprite' } },
      { type: 'ImageWidget', name: n('SideBarTopL'),
        fields: { rect: { x: -236, y: 0 }, filename: 'PANEL\\Skorbis\\Stash_SideBarTop' } },
      { type: 'TextBoxWidget', name: n('Title'),
        fields: { rect: '$InGamePanelTitleRect', style: '$StyleTitleBlock', text: '@skCharmInventory' } },
      { type: 'ButtonWidget', name: n('CloseButton'),
        fields: { rect: { x: 1075, y: 9 }, filename: 'PANEL\\closebtn_4x', hoveredFrame: 3, tooltipString: '@d2r:strClose',
          sound: 'cursor_close_window_hd', onClickMessage: 'PanelManager:ClosePanel:' + root } },
      { type: 'InventoryGridWidget', name: n('Grid'),
        fields: { rect: { x: s.grid.x, y: s.grid.y }, cellCount: s.cells, cellSize: '$ItemCellSize', gemSocketFilename: 'PANEL\\gemsocket' } },
    ],
  };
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
  ['st_gold', 26], ['st_goldcolour', 26], ['st_silver', 26], ['st_silvercolour', 26]];   // st_ = shrines + potions, one set per look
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
  const RIGHT = 818, BOTTOM = -205;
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
// module (based on his plugin) fills these widgets by name: Health (bar, sized by the plugin), Name, the three
// frames (shown by monster type; boss = monstats primeevil), HPValue + HPPercent, and the rows LevelType,
// Affixes, Aura, Resistances (+ its two lines), Immunities - stacked by the plugin, empty rows take no space.
// Skorbis look: rows in the Formal font, frame art under PANEL\Skorbis\MonsterFrame_*.
// Without the plugin the game shows only the name, the bar and the stock frame; the resistance lines and the
// boss frame would then always be drawn, so this option needs the plugin.
const MONSTER_HUD_PATH = 'global\\ui\\layouts\\hudmonsterhealthhd.json';
const MONSTER_FRAME_ART = 'monsterframe_';
const MONSTER_FRAME_FILES = ['normal_left', 'normal_mid', 'normal_right', 'unique_left', 'unique_mid', 'unique_right',
  'boss_left', 'boss_mid', 'boss_right', 'unique_skull',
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
    { type: 'HealthBarWidget', name: 'Health',
      fields: { rect: { x: 100, y: 84, width: 800, height: 37 }, normalColor: { r: 0.31, g: 0, b: 0 },
        transparency: 0.75, backgroundTransparency: 0.75, criticalHealthPercent: 0, warningHealthPercent: 0,
        drawWhenEmpty: true } },
    { type: 'TextBoxWidget', name: 'Name',
      fields: { rect: { x: 0, y: 0, width: 1000, height: 56 },
        style: { pointSize: '$LargeFontSize', alignment: { h: 'center', v: 'center' },
          options: { pipeCharacterBehavior: 'handle' } } } },
    hudGrowable('NormalMonsterBackground', 'normal', { x: 100, y: 53, width: 800, height: 101 }),
    hudGrowable('UniqueMonsterBackground', 'unique', { x: 100, y: 53, width: 800, height: 101 },
      hudImage('BottomCap', { x: -14, y: 14 }, 'unique_skull')),
    hudGrowable('BossMonsterBackground', 'boss', { x: 100, y: 53, width: 800, height: 110 },
      hudImage('BottomCap', { x: -14, y: 19 }, 'unique_skull')),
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
  MONSTER_FRAME_FILES.forEach((f) => copyArt(MONSTER_FRAME_ART + f));
}

function charmInventory() {
  Object.keys(CHARM_SIZES).forEach((size) => {
    copyArt('charminv_bg_' + size);
    D2RMM.writeJson('global\\ui\\layouts\\skorbis-ui-bundle\\charmpanel_' + size + 'hd.json', charmPanel(size));
  });
  addStrings({ skCharmInventory: 'Charm Inventory' });
}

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
if (config.stashGrid) stashGrid();
if (config.cubeGrid) {
  if (config.stashGrid) cubeGrid();
  else console.warn('Horadric Cube 6x6 needs "Stash 16x12" (the stash tabs show the cube grid) - cube left at 3x4.');
}
if (config.stashSearch) {
  if (config.stashGrid) stashSearch();
  else console.warn('Stash search needs "Stash 16x12" (its positions are made for the 16x12 stash) - left out.');
}
if (config.beltNotches) beltNotches();
if (config.orbValues) orbValues();
if (config.itemQuantity) itemQuantity();
if (config.miniViews) miniViews();
if (config.statusHud) statusHud();
if (config.skillKeyBar) skillKeyBar();
// Monster HUD: 'skorbis' = our layout for the plugin's Monster HUD; 'native' = write NO hudmonsterhealthhd.json (D2RLoader's
// native monster HUD draws the full HUD only when the mod has no such file; the plugin module then stays off).
if (config.monsterHudMode === 'native') {
  console.log('Monster HUD: Native chosen - no hudmonsterhealthhd.json written. Turn on "Show monster details" in the D2RLoader settings (cog under Play > Gameplay > User Interface).');
} else {
  monsterHud();
}
inventorySlots();
charmInventory();   // always: the plugin module decides (Options > Extensions > Charm Inventory)
flushStrings();
