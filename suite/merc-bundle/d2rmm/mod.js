// Skorbis Merc Bundle - data part (D2RMM mod): extra gear slots for the mercenary, and the Act 4 mercenary (further down).
// Gloves, belt, boots (on) + amulet, right ring, left ring (off), one option each. And the page bar for several mercenaries.
//   - inventory.txt (both banks): the places of ALL six slots in the Hireling rows (the game has -1 = no such slot),
//   - itemtypes.txt (both banks): the item types of ALL six count as merc gear (see "what a mercenary may wear"),
//   - the merc window: only the slots that are ON, each with its box art over the plain stone of the paperdoll, so every mix looks right.
// The tables never depend on the options: when a character loads, the game deletes merc gear without a place in them. So gear in a
// slot that was switched off still loads, and the plugin puts it into the inventory. Width 0 tells the plugin "this slot is off".
// The art is the player's classic inventory art, same boxes at the same spots.
// The slots go into the tall Mercenary window (shared block below, the same text as in the Skorbis UI Bundle): this mod builds it when
// it is not there yet, so it works alone. With the UI Bundle (above or below it in D2RMM's list) the window is the same, and the UI adds
// its tooltips.

const NAME = 'Skorbis Merc Bundle';
// The plugin: in the release its DLL is in this mod's folder (d2rloader\plugins), so one folder is the whole bundle. D2RMM installs it
// with the mod. No such folder here (a build from source, the DLL is on D2RMM's Plugins tab) = nothing is copied.
D2RMM.copyFile('d2rloader\\plugins', '..\\..\\d2rloader\\plugins', true);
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
SkorbisMercWindow.build();   // alone or above the UI Bundle: builds the window; below it: it is there already
const MERC_PATH = SkorbisMercWindow.PATH;
const ART = 'hd\\global\\ui\\panel\\skorbismerc\\';

// rect = the player's own slot + 10 (like the UI Bundle's head / torso / weapons). inv = Left, Right, Top, Bottom, Width, Height of
// the Hireling row; the Hireling2 row is the same, 80 further right and 60 lower.
const SLOTS = [
  { id: 'mercGloves', location: 'gloves', bg: 'Inventory_Paperdoll_Glove', type: 'Gloves', col: 'gloves',
    rect: { x: 107, y: 682, width: 196, height: 196 }, inv: [20, 75, 121, 178, 55, 57], box: { x: 78, y: 655 } },
  { id: 'mercBelt', location: 'belt', bg: 'Inventory_Paperdoll_Belt', type: 'Belt', col: 'belt',
    rect: { x: 483, y: 779, width: 196, height: 98 }, inv: [136, 191, 154, 178, 55, 24], box: { x: 470, y: 755 } },
  { id: 'mercBoots', location: 'feet', bg: 'Inventory_Paperdoll_Boots', type: 'Boots', col: 'feet',
    rect: { x: 859, y: 682, width: 196, height: 196 }, inv: [251, 306, 122, 178, 55, 56], box: { x: 838, y: 655 } },
  { id: 'mercAmulet', location: 'neck', bg: 'Inventory_Paperdoll_Amulet', type: 'Amulet', col: 'neck',
    rect: { x: 718, y: 363, width: 98, height: 98 }, inv: [209, 232, 35, 59, 23, 24], box: { x: 690, y: 340 } },
  { id: 'mercRightRing', location: 'right_hand', bg: 'Inventory_Paperdoll_Ring', type: 'Ring', col: 'rHand',
    rect: { x: 344, y: 780, width: 98, height: 98 }, inv: [95, 118, 154, 178, 23, 24], box: { x: 326, y: 755 } },
  { id: 'mercLeftRing', location: 'left_hand', bg: 'Inventory_Paperdoll_Ring', type: 'Ring', col: 'lHand',
    rect: { x: 718, y: 780, width: 98, height: 98 }, inv: [209, 232, 154, 178, 23, 24], box: { x: 690, y: 755 } },
];
const COLUMNS = ['Left', 'Right', 'Top', 'Bottom', 'Width', 'Height'];
const HIRELING2 = [80, 80, 60, 60, 0, 0];

const layout = D2RMM.readJson(MERC_PATH);
const has = (name) => layout.children.some((c) => c && c.name === name);
const windowOk = has('SkorbisSideBarTopL');   // the tall merc window (shared block)
const shown = (s) => windowOk && config[s.id] === true;
const enabled = SLOTS.filter(shown);

function copyArt(name) {
  D2RMM.copyFile(ART + name + '.sprite', ART + name + '.sprite', true);
  D2RMM.copyFile(ART + name + '.lowend.sprite', ART + name + '.lowend.sprite', true);
}

// ---- inventory.txt: where the slots are ----
function editInventory(path) {
  const data = D2RMM.readTsv(path);
  // D2RMM can keep the line end on the last header and the last value
  const key = (name) => data.headers.find((h) => String(h).trim() === name);
  let rows = 0;
  data.rows.forEach((row) => {
    if (row.class !== 'Hireling' && row.class !== 'Hireling2') return;
    SLOTS.forEach((s) => COLUMNS.forEach((suffix, i) => {
      const k = key(s.col + suffix);
      const end = /\r$/.test(String(row[k] || '')) ? '\r' : '';
      const value = !shown(s) && i >= 4 ? 0 : s.inv[i] + (row.class === 'Hireling2' ? HIRELING2[i] : 0);
      row[k] = String(value) + end;
    }));
    rows += 1;
  });
  if (rows !== 2) console.warn(NAME + ': ' + path + ': ' + rows + ' Hireling rows found, expected 2.');
  D2RMM.writeTsv(path, data);
}

// ---- itemtypes.txt: what a mercenary may wear ----
// The game asks "is it of the type in the Helm row" by that row's number. So that row becomes a marker type (hlm1, no item is of it
// directly), Helm moves to a new row at the END (no other row changes its number), and Helm + the types of the new slots count as
// hlm1 through Equiv2.
function editItemTypes(path) {
  const data = D2RMM.readTsv(path);
  if (!data.rows.some((r) => r.Code === 'hlm1')) {
    const helm = data.rows.find((r) => r.Code === 'helm');
    if (!helm) {
      console.error(NAME + ': ' + path + ' has no Helm row, skipped.');
      return;
    }
    data.rows.push(Object.assign({}, helm, { Equiv2: 'hlm1' }));
    Object.assign(helm, {
      ItemType: 'Merc Equip Marker', Code: 'hlm1', Equiv1: '', Equiv2: '', Body: '0', BodyLoc1: '', BodyLoc2: '',
      MaxSockets1: '0', MaxSockets2: '0', MaxSockets3: '0', StorePage: '', UICategory: '', RunewordCategory1: '', RunewordCategory2: '',
    });
  }
  SLOTS.map((s) => s.type).filter((t, i, all) => all.indexOf(t) === i).forEach((type) => {
    const row = data.rows.find((r) => r.ItemType === type);
    if (!row) {
      console.warn(NAME + ': ' + path + ' has no "' + type + '" row.');
    } else if (row.Equiv2 && row.Equiv2 !== 'hlm1') {
      console.warn(NAME + ': ' + path + ': another mod uses Equiv2 of "' + type + '" (' + row.Equiv2 + '), the merc can not wear it.');
    } else {
      row.Equiv2 = 'hlm1';
    }
  });
  addMercHands(data, path);
  D2RMM.writeTsv(path, data);
}

// ---- the merc window: paperdoll + boxes over the background, the slots after the weapon slots ----
function editMercWindow() {
  const kids = layout.children;
  const at = (name) => kids.findIndex((c) => c && c.name === name);
  const image = (name, x, y, sprite) => ({ type: 'ImageWidget', name, fields: { rect: { x, y }, filename: 'PANEL\\SkorbisMerc\\' + sprite } });
  const art = [image('SkorbisMercPaperdoll', 78, 150, 'merc_paperdoll')];
  copyArt('merc_paperdoll');
  enabled.forEach((s) => {
    const sprite = 'merc_box_' + ({ right_hand: 'rring', left_hand: 'lring' }[s.location] || s.location);
    art.push(image('SkorbisMercBox_' + s.location, s.box.x, s.box.y, sprite));
    copyArt(sprite);
  });
  kids.splice(Math.max(at('Background'), at('SkorbisSideBarTopL')) + 1, 0, ...art);
  const slots = enabled.map((s) => ({
    type: 'InventorySlotWidget', name: 'slot_' + s.location,
    fields: { rect: s.rect, cellSize: '$ItemCellSize', location: s.location, backgroundFilename: 'PANEL\\Inventory\\' + s.bg, isHireable: true },
  }));
  kids.splice(at('slot_left_arm') + 1 || kids.length, 0, ...slots);
  D2RMM.writeJson(MERC_PATH, layout);
}

// ---- the Act 4 mercenary: a Necromancer, hired from Tyrael ----
// Idea and names by yinyin333333 (MultiMercenary Act IV, see CREDITS.md); three of his four types, with skills of our own choice: every
// type fights with Teeth and Bone Spear, wears Bone Armor and has one curse. Everything is made from the game's own rows and files at
// install: body and price = the Iron Wolf's (Act 3, fire), look = the game's Necromancer.
// Always written, whatever the settings say: without these rows a character who has him can not enter the game. The plugin decides
// whether Tyrael hires (settings file, on at first).
// A save knows him by the Id (and his place in the name list), so NEVER change the Ids or the order of the names.
const ACT4 = 'skorbis_act4hire';            // monstats Id + look
const ACT4_FIRST_ID = 240;                  // hireling Ids 240-248, far above the game's own (the game takes 0-255). 249-251 were a type that is gone: never use them again
const LIKE = 'act3hire';
const ACT4_NAMES = ['Amon', 'Kalan', 'Nereth', 'Orlan', 'Sethis', 'Varek', 'Zareth', 'Morthan', 'Isran', 'Theron'];
const nameKey = (i) => 'SkorbisAct4Merc' + String(i + 1).padStart(2, '0');

// [skill, chance, level at mercenary level 49, at 79, growth per 32 levels]; text = the skill name the game shows as his type,
// first = his curse when he is hired in Normal
const ACT4_TYPES = [
  { name: 'Decrepify', text: 'skillname87', teeth: ['Teeth', 20, 22, 34, 12], curse: ['Decrepify', 20, 5, 7, 2], first: ['Decrepify', 15, 3, 5, 2] },
  { name: 'Amplify Damage', text: 'skillname66', teeth: ['Teeth', 25, 24, 36, 12], curse: ['Amplify Damage', 12, 3, 5, 2] },
  { name: 'Dim Vision', text: 'skillname71', teeth: ['Teeth', 20, 22, 34, 12], curse: ['Dim Vision', 15, 7, 12, 5] },
];
const ACT4_SPEAR = ['Bone Spear', 65, 16, 25, 10], ACT4_ARMOR = ['Bone Armor', 30, 11, 18, 7];
const act4Skills = (type, difficulty) => [type.teeth, ACT4_SPEAR, (difficulty === 1 && type.first) || type.curse, ACT4_ARMOR];
const NEW_SKILLS = config.mercSkills === true;   // not the Act 4 one, he is the same either way
const skillLevel = ([, , at49, at79, growth], level) =>
  Math.max(1, level <= 49 ? at49 - Math.floor((49 - level) * growth / 32) : Math.round(at49 + (level - 49) * (at79 - at49) / 30));

// a new row like another one. D2RMM can keep the line end on the last header and the last value
function rowLike(data, row, values) {
  const out = Object.assign({}, row);
  Object.keys(values).forEach((name) => {
    const k = data.headers.find((h) => String(h).trim() === name);
    if (k === undefined) console.warn(NAME + ': the table has no column "' + name + '".');
    else out[k] = String(values[name]) + (/\r$/.test(String(row[k] || '')) ? '\r' : '');
  });
  return out;
}

// ---- what each mercenary may hold ----
// The game takes ONE item type per hand, so the lists are marker types of our own (new rows at the END, like the Helm row above) and the
// types count as them. A type has room for two parents and one is the game's own, so whatever more than one mercenary may hold gets a
// marker that belongs to both lists.
//   Act 1 bows + crossbows: the game's own type "Missile Weapon" is exactly that, no marker needed
//   Act 2 as in the game
//   Act 3 swords, tipped maces, Sorceress orbs; normal and Paladin shields
//   Act 4 wands, daggers with throwing knives (a kind of dagger), tipped maces; normal shields, shrunken heads (type "Necromancer Item")
//   Act 5 swords, axes with throwing axes, tipped maces, hammers; the one with Bash polearms too. The one with Frenzy has the game's own
//         rule "no two-handed weapons", and his list must count as a weapon or he would not fight with both hands.
//         The one who throws: the same list and everything to throw, with the reworked mercenaries and without. So the game never deletes
//         what he holds when the option changes. What he is meant to take (only things to throw, or as the one with Frenzy) is the plugin's
//         part (class_items.cpp)
const MARKERS = [
  { code: 'a5bw', name: 'Skorbis Act 5 Bash Weapon', parents: [] },
  { code: 'a5tw', name: 'Skorbis Act 5 Frenzy or Throwing Weapon', parents: ['weap'] },
  { code: 'a5fw', name: 'Skorbis Act 5 Frenzy Weapon', parents: ['a5bw', 'a5tw'] },
  { code: 'a3wp', name: 'Skorbis Act 3 Merc Weapon', parents: [] },
  { code: 'a3sh', name: 'Skorbis Act 3 Merc Offhand', parents: [] },
  { code: 'a4wp', name: 'Skorbis Act 4 Merc Weapon', parents: [] },
  { code: 'a4sh', name: 'Skorbis Act 4 Merc Offhand', parents: [] },
  { code: 'mcsw', name: 'Skorbis Merc Sword', parents: ['a3wp', 'a5fw'] },
  { code: 'mc34', name: 'Skorbis Act 3 + 4 Merc Weapon', parents: ['a3wp', 'a4wp'] },
  { code: 'mcma', name: 'Skorbis Merc Mace', parents: ['mc34', 'a5fw'] },
  { code: 'mcsh', name: 'Skorbis Merc Shield', parents: ['a3sh', 'a4sh'] },
];
const COUNTS_AS = {
  swor: 'mcsw', mace: 'mcma', shie: 'mcsh', sorc: 'a3wp', pala: 'a3sh', wand: 'a4wp', knif: 'a4wp', necr: 'a4sh',
  axe: 'a5fw', hamm: 'a5fw', pole: 'a5bw', thro: 'a5tw',
};
function addMercHands(data, path) {
  const marker = data.rows.find((r) => r.Code === 'hlm1');
  MARKERS.forEach((m) => {
    if (!data.rows.some((r) => r.Code === m.code)) data.rows.push(Object.assign({}, marker, { ItemType: m.name, Code: m.code, Equiv1: m.parents[0] || '', Equiv2: m.parents[1] || '' }));
  });
  Object.keys(COUNTS_AS).forEach((type) => {
    const row = data.rows.find((r) => r.Code === type);
    if (!row || (row.Equiv1 && row.Equiv2)) console.warn(NAME + ': ' + path + ': the type "' + type + '" is ' + (row ? 'used by another mod' : 'missing') + ', mercenaries can not hold it.');
    else row[row.Equiv1 ? 'Equiv2' : 'Equiv1'] = COUNTS_AS[type];
  });
}

// the game's mercenaries: [monstats Id, the game's right hand, left hand, ours]. Called after the Act 4 one was made, who starts as a copy
const HANDS = [['roguehire', 'bow', 'none', 'miss', 'none'], ['act3hire', 'swor', 'shie', 'a3wp', 'a3sh'],
  ['act5hire1', 'swor', 'swor', 'a5fw', 'a5fw'], ['act5hire2', 'swor', 'none', 'a5bw', 'none']];
function openHands(bank) {
  const stats = D2RMM.readTsv(bank + 'monstats.txt');
  HANDS.forEach(([id, right, left, newRight, newLeft]) => {
    const at = stats.rows.findIndex((r) => r.Id === id);
    const row = stats.rows[at];
    if (!row || row.rightArmItemType !== right || row.leftArmItemType !== left) console.warn(NAME + ': another mod changed what "' + id + '" may hold, left as it is.');
    else stats.rows[at] = rowLike(stats, row, { rightArmItemType: newRight, leftArmItemType: newLeft });
  });
  D2RMM.writeTsv(bank + 'monstats.txt', stats);

  // Orbs are only for a Sorceress, so the Act 3 one counts as one (as the Rogue counts as an Amazon): bonuses to Sorceress skills work for him too.
  // The Act 2 one counts as a Paladin, for bonuses to Paladin skills: his auras are some.
  // The game takes one class per mercenary; the Paladin shields of Act 3 are the plugin's part (class_items.cpp)
  const hire = D2RMM.readTsv(bank + 'hireling.txt');
  const COUNTS_FOR = { 2: 'pal', 3: 'sor' };
  hire.rows.forEach((row, i) => { if (COUNTS_FOR[row.Act]) hire.rows[i] = rowLike(hire, row, { equivalentcharclass: COUNTS_FOR[row.Act] }); });
  D2RMM.writeTsv(bank + 'hireling.txt', hire);
}

// ---- new skills for the game's own mercenaries (option "Reworked mercenaries") ----
// Only the expansion's rows (Version 100). By type: the skill that leaves (or '' = one more) and the new one: mode, chance, then
// [from mercenary level, skill level there, growth per 32 levels]. The last entry at or below the row's level counts.
// Mode 4 = attack, 7 = cast. A passive skill has chance 0: the game never casts it, but it counts. A mercenary who is already hired gets them too.
const REWORK = [
  { act: '1', out: '', in: 'Pierce', mode: 4, chance: 0, levels: [[36, 5, 0]] },
  { act: '2', out: '', in: 'Fend', mode: 4, chance: 40, levels: [[9, 1, 7], [43, 8, 7], [75, 15, 7]] },
  { act: '3', has: 'Fire Ball', out: 'Fire Bolt', in: 'Meteor', mode: 7, chance: 30, levels: [[15, 1, 10], [49, 12, 10], [79, 22, 10]] },
  { act: '3', has: 'Fire Ball', out: '', in: 'Fire Mastery', mode: 7, chance: 0, levels: [[49, 1, 5], [79, 6, 5]] },
  { act: '3', has: 'Glacial Spike', out: 'Ice Blast', in: 'Frozen Orb', mode: 7, chance: 60, levels: [[15, 1, 10], [49, 12, 10], [79, 22, 10]] },
  { act: '3', has: 'Glacial Spike', out: '', in: 'Cold Mastery', mode: 7, chance: 0, levels: [[49, 1, 3], [79, 4, 3]] },
  { act: '3', has: 'Lightning', out: 'Charged Bolt', in: 'Nova', mode: 7, chance: 60, levels: [[15, 4, 10], [49, 15, 10], [79, 25, 10]] },
  { act: '3', has: 'Lightning', out: '', in: 'Lightning Mastery', mode: 7, chance: 0, levels: [[49, 1, 2], [79, 3, 2]] },
  // the Act 5 one with Bash and Stun becomes a support mercenary. Battle Cry is his already. Whirlwind has chance 0: the plugin starts it
  { act: '5', has: 'Stun', out: 'Bash', in: 'Battle Orders', mode: 4, chance: 5, levels: [[28, 1, 4], [58, 5, 4], [80, 8, 4]] },
  { act: '5', has: 'Battle Cry', out: 'Stun', in: 'War Cry', mode: 4, chance: 20, levels: [[28, 3, 6], [58, 9, 6], [80, 14, 6]] },
  // Berserk takes his defense away for some seconds, so seldom
  { act: '5', has: 'Frenzy', out: '', in: 'Berserk', mode: 4, chance: 5, levels: [[28, 3, 6], [58, 10, 6], [80, 16, 6]] },
  { act: '5', has: 'War Cry', out: '', in: 'Whirlwind', mode: 14, chance: 0, levels: [[28, 8, 10], [58, 18, 10], [80, 25, 10]] },
];
// Cells in skills.txt. Bone Armor (Act 4, always): aitype 1 = the game's own kind "armor", as Frozen Armor has it: a mercenary casts it
// only when it is gone. Fend (with the option): ItemEffect, without it the plugin can not let the Act 2 one strike the next target.
// Battle Orders (with the option): aitype 1 too, or he would shout all the time. They change nothing for a player.
const SKILL_CELLS = { 'Bone Armor': { aitype: 1 }, ...(NEW_SKILLS ? { Fend: { ItemEffect: 2 }, 'Battle Orders': { aitype: 1 }, Shout: { aitype: 1 } } : {}) };
function newSkillCells(bank) {
  const skills = D2RMM.readTsv(bank + 'skills.txt');
  Object.keys(SKILL_CELLS).forEach((name) => {
    const i = skills.rows.findIndex((r) => r.skill === name);
    if (i < 0) console.warn(NAME + ': no skill "' + name + '" in ' + bank + 'skills.txt.');
    else skills.rows[i] = rowLike(skills, skills.rows[i], SKILL_CELLS[name]);
  });
  D2RMM.writeTsv(bank + 'skills.txt', skills);
}
function newSkills(bank) {
  const hire = D2RMM.readTsv(bank + 'hireling.txt');
  const skillsOf = (row) => [1, 2, 3, 4, 5, 6].map((n) => String(row['Skill' + n] || '').trim());
  const missing = [];
  REWORK.forEach((job) => {
    let rows = 0;
    hire.rows.forEach((row, i) => {
      if (String(row.Version) !== '100' || row.Act !== job.act) return;
      const level = job.levels.filter(([from]) => from <= Number(row.Level)).pop();
      const skills = skillsOf(row);
      if (job.has && !skills.includes(job.has)) return;
      const at = skills.indexOf(job.out) + 1;
      if (!level || at === 0 || skills.includes(job.in)) return;
      const cells = { Skill: job.in, Mode: job.mode, Chance: job.chance, ChancePerLvl: 0, Level: level[1], LvlPerLvl: level[2] };
      const values = {};
      Object.keys(cells).forEach((c) => { values[c + at] = cells[c]; });
      hire.rows[i] = rowLike(hire, row, values);
      rows += 1;
    });
    if (rows === 0) missing.push(job.in);
  });
  if (missing.length) console.warn(NAME + ': another mod changed the mercenaries in ' + bank + 'hireling.txt, these new skills found no place: ' + missing.join(', ') + '.');
  D2RMM.writeTsv(bank + 'hireling.txt', hire);
}

// ---- two new types: the Rogue with Magic Arrow and Strafe (Act 1), the Barbarian who throws (Act 5) ----
// Made from the game's own rows, for the classic game and the expansion. Always written, like the Act 4 one: a save knows them by the Id, so
// NEVER change the Ids, and without the rows a character who has one can not enter the game.
// Without the option "Reworked mercenaries" they are what they were made from, the game's Rogue with Fire Arrow and Barbarian with Frenzy: the
// hire lists look as in the game, and whoever has one keeps him. The Barbarian keeps his own class then too: only his hands take everything he
// may hold after the switch. (Rows that nobody sells do not work: the game needs seller and difficulty to
// make them when a character loads.)
// skills: [skill, mode, chance, levels as in REWORK]
const ROGUE_FIRST_ID = 230, THROWER_FIRST_ID = 233;   // 230-232 and 233-235: Normal, Nightmare, Hell
const THROWER = 'skorbis_act5throw', THROWER_LIKE = 'act5hire1';   // monstats Id + look
const ROGUE_SKILLS = [
  ['Magic Arrow', 4, 50, [[3, 1, 10], [25, 8, 10], [36, 12, 10], [49, 16, 10], [67, 22, 10]]],
  ['Slow Missiles', 4, 10, [[3, 1, 4], [25, 3, 4], [36, 5, 4], [49, 6, 4], [67, 9, 4]]],
  ['Strafe', 4, 75, [[36, 5, 8], [49, 8, 8], [67, 13, 8]]],
  ['Pierce', 4, 0, [[36, 5, 0]]],
];
const THROWER_SKILLS = [
  ['Double Throw', 4, 75, [[28, 4, 8], [58, 12, 8], [80, 18, 8]]],
  ['Shout', 4, 5, [[28, 1, 4], [58, 5, 4], [80, 8, 4]]],
  ['Throwing Mastery', 4, 0, [[28, 1, 5], [58, 6, 5], [80, 10, 5]]],
  ['Increased Speed', 4, 0, [[28, 1, 5], [58, 6, 5], [80, 10, 5]]],
];
// without axes of his own he throws those of Madawc; 1 point so that the plugin gets to see the hit and puts his own damage in
const THROWER_HIT = {};
['', '(N)', '(H)'].forEach((d) => { THROWER_HIT['A1MinD' + d] = 1; THROWER_HIT['A1MaxD' + d] = 1; });
function skillCells(skills, mercLevel) {
  const values = {};
  const known = skills.map(([name, mode, chance, levels]) => [name, mode, chance, levels.filter(([from]) => from <= mercLevel).pop()]).filter((s) => s[3]);
  for (let i = 1; i <= 6; i += 1) {
    const s = known[i - 1];
    const cells = s ? [s[0], s[1], s[2], 0, s[3][1], s[3][2]] : ['', '', '', '', '', ''];
    ['Skill', 'Mode', 'Chance', 'ChancePerLvl', 'Level', 'LvlPerLvl'].forEach((c, n) => { values[c + i] = cells[n]; });
  }
  return values;
}
// the rows in one table bank; returns the thrower's class = his place in monstats.txt
function addNewTypes(bank) {
  const stats = D2RMM.readTsv(bank + 'monstats.txt');
  const monsterClass = stats.rows.filter((r) => r.Id !== 'Expansion').length;
  stats.rows.push(rowLike(stats, stats.rows.find((r) => r.Id === THROWER_LIKE), { Id: THROWER, '*hcIdx': monsterClass, BaseId: THROWER, NextInClass: '', MonStatsEx: THROWER,
    rightArmItemType: 'a5tw', leftArmItemType: 'a5tw',
    ...(NEW_SKILLS ? { aip1: 1, 'aip1(N)': 1, 'aip1(H)': 1, MissA1: 'ancient throwing axe', ...THROWER_HIT } : {}) }));
  D2RMM.writeTsv(bank + 'monstats.txt', stats);
  const looks = D2RMM.readTsv(bank + 'monstats2.txt');
  looks.rows.push(rowLike(looks, looks.rows.find((r) => r.Id === THROWER_LIKE), { Id: THROWER, '*hcIdx': monsterClass }));
  D2RMM.writeTsv(bank + 'monstats2.txt', looks);

  const hire = D2RMM.readTsv(bank + 'hireling.txt');
  const add = (rows, name, firstId, skills, own, values) => rows.forEach((row) => {
    const difficulty = Number(row.Difficulty);
    const rework = { '*SubType': name + '-' + ['Normal', 'Nightmare', 'Hell'][difficulty - 1], ...values, ...skillCells(skills, Number(row.Level)) };
    hire.rows.push(rowLike(hire, row, Object.assign({ Id: firstId + difficulty - 1 }, own, NEW_SKILLS ? rework : {})));
  });
  const like = (act, type) => hire.rows.filter((r) => r.Act === act && type.test(r['*SubType']));
  add(like('1', /^Fire -/), 'Physical', ROGUE_FIRST_ID, ROGUE_SKILLS, {}, { HireDesc: 'skillname6' });
  add(like('5', /^1hs-/), 'Throwing', THROWER_FIRST_ID, THROWER_SKILLS, { Class: monsterClass }, { DefaultChance: 0 });
  D2RMM.writeTsv(bank + 'hireling.txt', hire);
  return monsterClass;
}
// what a mercenary is seen with is always the same, whatever he wears
function holds(unit, hands, file, up) {
  const before = hands.map((name) => {
    const hand = unit.entities.find((e) => e.name === name).components.find((c) => c.type === 'UnitAttachmentComponent');
    const old = hand.filename;
    hand.filename = file;
    if (up) hand.attachmentTransform.translation.y = up;
    return old;
  });
  const used = JSON.stringify(unit.entities);
  unit.dependencies.json = unit.dependencies.json.filter((d) => !before.includes(d.path) || used.includes(JSON.stringify(d.path))).concat([{ path: file }]);
}
// the thrower looks like the Act 5 one with Frenzy. With the option he has the Barbarian's own move for Double Throw (the ghost "colbarbthrow" of
// the game uses it too) and the axes of Madawc
function addThrowerLook() {
  const DIR = 'hd\\character\\';
  const path = 'data/hd/character/enemy/' + THROWER + '/' + THROWER + '_state_machine.json', clip = 'data/hd/character/player/barbarian/animation/1st_doublethrow.animation';
  const unit = D2RMM.readJson(DIR + 'enemy\\' + THROWER_LIKE + '.json');
  const moves = D2RMM.readJson(DIR + 'enemy\\' + THROWER_LIKE + '\\' + THROWER_LIKE + '_state_machine.json');
  moves.name = THROWER + '_state_machine';
  unit.name = THROWER;
  if (NEW_SKILLS) {
    moves.animations.push(Object.assign({}, moves.animations[0], { name: 'doublethrow', filename: clip }));
    moves.dependencies.animations.push({ path: clip });
    moves.states.find((s) => s.modeId === 4).animationBindings['1hs'] = ['doublethrow'];
    holds(unit, ['entity_rhand_lsd', 'entity_lhand_lsd'], 'data/hd/items/weapon/axe/_monsters/ancientbarb2_hand_axe.json');
  }
  const root = unit.entities.find((e) => e.name === 'entity_root').components.find((c) => c.type === 'UnitRootComponent');
  unit.dependencies.json = unit.dependencies.json.filter((d) => d.path !== root.state_machine_filename).concat([{ path }]);
  root.state_machine_filename = path;
  D2RMM.writeJson(DIR + 'enemy\\' + THROWER + '\\' + THROWER + '_state_machine.json', moves);
  D2RMM.writeJson(DIR + 'enemy\\' + THROWER + '.json', unit);
  const models = D2RMM.readJson(DIR + 'monsters.json');
  models[THROWER] = THROWER;
  D2RMM.writeJson(DIR + 'monsters.json', models);
}

// Whirlwind for the Act 5 one: the game takes the move of a monster's special skill from monstats.txt. The Ancients have one for Whirlwind.
const WHIRLER = 'act5hire2', WHIRL_LIKE = 'ancientbarb1', WHIRL_SKILL = 151;
function addWhirlwind(bank) {
  const stats = D2RMM.readTsv(bank + 'monstats.txt');
  const i = stats.rows.findIndex((r) => r.Id === WHIRLER);
  if (i < 0 || String(stats.rows[i].Skill1 || '').trim()) return console.warn(NAME + ': another mod changed "' + WHIRLER + '" in ' + bank + 'monstats.txt, the Act 5 mercenary has no Whirlwind.');
  stats.rows[i] = rowLike(stats, stats.rows[i], { Skill1: 'Whirlwind', Sk1mode: 'seq_ancientwhirlwind', Sk1lvl: 1 });
  D2RMM.writeTsv(bank + 'monstats.txt', stats);
}
// one more state in a list of moves, from everywhere and to everywhere
function addState(moves, state, name) {
  const ids = moves.states.map((s) => s.stateId), id = Math.max(...ids) + 1;
  const go = (text, to) => ({ type: 'AnimationTransitionItem', name: text, crossfadeSeconds: 0.1, to });
  moves.states.push(Object.assign({}, state, { name: 'State_' + name, _name: name, stateId: id }));
  moves.transitions.forEach((group) => group.settings.push(go(group.name + '_to_' + name, id)));
  moves.transitions.push({ type: 'AnimationTransitionGroup', name: name + '_transitions', from: id, settings: ids.map((to) => go(name + '_transition_to_' + to, to)) });
}
// Strafe: the game looks for a move of its own for this skill (kept under the mode "sequence", 14 for monsters), one for the first arrow and one
// for each that follows. The Amazon has both, the Rogue has none: she stood still while her arrows flew. So she gets her normal attack for both
function addStrafeLook() {
  const FILE = 'hd\\character\\enemy\\roguehire\\roguehire_state_machine.json', STRAFE = 26, SEQUENCE = 14;
  const moves = D2RMM.readJson(FILE);
  const attack = moves.states.find((s) => s.modeId === 4 && s.skillIndex === -1);
  if (!attack || moves.states.some((s) => s.skillIndex === STRAFE)) return;
  [0, 1].forEach((stepIndex) => addState(moves, Object.assign({}, attack, { modeId: SEQUENCE, skillIndex: STRAFE, stepIndex }), 'Strafe' + stepIndex));
  D2RMM.writeJson(FILE, moves);
}
// and what the player sees: his list of moves gets the Ancient's (both barbarians of Act 5 use this list)
function addWhirlwindLook() {
  const moves = (name) => 'hd\\character\\enemy\\' + name + '\\' + name + '_state_machine.json';
  const own = D2RMM.readJson(moves('act5hire1')), other = D2RMM.readJson(moves(WHIRL_LIKE));
  const spin = other.states.find((s) => s.skillIndex === WHIRL_SKILL);
  const clip = other.animations.find((a) => a.name === 'whirlwind');
  if (!spin || !clip || own.states.some((s) => s.skillIndex === WHIRL_SKILL)) return;
  const bindings = {};
  Object.keys(spin.animationBindings).forEach((k) => { bindings[k] = ['hth', '1hs', '2hs'].includes(k) ? [clip.name] : []; });
  own.animations.push(Object.assign({}, clip));
  own.dependencies.animations.push({ path: clip.filename });
  addState(own, Object.assign({}, spin, { animationBindings: bindings }), 'Whirlwind');
  D2RMM.writeJson(moves('act5hire1'), own);
  // with the war cries he has the axe of Korlic (both barbarians share this file, the bastard sword is his alone)
  const UNIT = 'hd\\character\\enemy\\act5hire1.json';
  const unit = D2RMM.readJson(UNIT);
  holds(unit, ['entity_rhand_bsd'], 'data/hd/items/weapon/axe/_monsters/korlic_battle_axe.json', -0.5);   // as deep in his hand as in Korlic's
  D2RMM.writeJson(UNIT, unit);
}

// the rows in one table bank; returns his class = his place in monstats.txt (the game does not count the "Expansion" line)
function addAct4Rows(bank) {
  const stats = D2RMM.readTsv(bank + 'monstats.txt');
  const monsterClass = stats.rows.filter((r) => r.Id !== 'Expansion').length;
  stats.rows.push(rowLike(stats, stats.rows.find((r) => r.Id === LIKE), {
    Id: ACT4, '*hcIdx': monsterClass, BaseId: ACT4, MonStatsEx: ACT4, NameStr: 'Necromancer', rightArmItemType: 'a4wp', leftArmItemType: 'a4sh',
    aidist: 16, 'aidist(N)': 16, 'aidist(H)': 16,
  }));
  D2RMM.writeTsv(bank + 'monstats.txt', stats);

  const looks = D2RMM.readTsv(bank + 'monstats2.txt');
  const armor = 'lit,med,hvy';
  looks.rows.push(rowLike(looks, looks.rows.find((r) => r.Id === LIKE), {
    Id: ACT4, '*hcIdx': monsterClass, TRv: armor, LGv: armor, Rav: armor, Lav: armor, S1v: armor, S2v: armor,
    LG: 1, RA: 1, LA: 1, S1: 1, S2: 1, TotalPieces: 9,
  }));
  D2RMM.writeTsv(bank + 'monstats2.txt', looks);

  const hire = D2RMM.readTsv(bank + 'hireling.txt');
  const body = hire.rows.filter((r) => r.Act === '3' && /^Fire-/.test(r['*SubType']));
  ACT4_TYPES.forEach((type, t) => body.forEach((row) => {
    const difficulty = Number(row.Difficulty);
    const values = {
      Hireling: 'Necromancer', '*SubType': type.name + '-' + ['Normal', 'Nightmare', 'Hell'][difficulty - 1], Id: ACT4_FIRST_ID + t * 3 + difficulty - 1,
      Class: monsterClass, Act: 4, Seller: 367, NameFirst: nameKey(0), NameLast: nameKey(ACT4_NAMES.length - 1), HireDesc: type.text,
      DefaultChance: 0, equivalentcharclass: 'nec',
    };
    const skills = act4Skills(type, difficulty);
    for (let i = 1; i <= 6; i += 1) {
      const s = skills[i - 1];
      const cells = s ? [s[0], 7, s[1], 0, skillLevel(s, Number(row.Level)), s[4]] : ['', '', '', '', '', ''];
      ['Skill', 'Mode', 'Chance', 'ChancePerLvl', 'Level', 'LvlPerLvl'].forEach((c, n) => { values[c + i] = cells[n]; });
    }
    hire.rows.push(rowLike(hire, row, values));
  }));
  D2RMM.writeTsv(bank + 'hireling.txt', hire);

  // Portrait: the game has one basic picture (the Rogue) and room for four classes, all used - twice for the two barbarians, who share
  // one picture. So that one becomes the basic picture, and the four places are Act 2, Act 3, the Rogue and he.
  const pets = D2RMM.readTsv(bank + 'pettype.txt');
  const at = pets.rows.findIndex((r) => r['pet type'] === 'hireable');
  const pet = pets.rows[at];
  // micon4 is the last column of the base table: there its header and its value keep the line end
  const cell = (name) => String((pet && pet[pets.headers.find((h) => String(h).trim() === name)]) || '').trim();
  if (pet && cell('micon3') === cell('micon4') && cell('baseicon') === 'rogueicon') {
    pets.rows[at] = rowLike(pets, pet, { baseicon: cell('micon3'), mclass3: 271, micon3: cell('baseicon'), mclass4: monsterClass, micon4: 'necromancericon' });
    D2RMM.writeTsv(bank + 'pettype.txt', pets);
  } else {
    console.warn(NAME + ': another mod changed the mercenary portraits, the Act 4 mercenary shows the basic one.');
  }
  return monsterClass;
}

const baseName = (file) => file.split('/').pop().replace(/\.animation$/, '');
// his look: the game's Necromancer, moving by the rules of the Iron Wolf (a monster knows fewer moves than a player)
function addAct4Look() {
  const DIR = 'hd\\character\\';
  const path = (rest) => 'data/hd/character/' + rest;
  const unit = D2RMM.readJson(DIR + 'enemy\\' + LIKE + '.json');
  const player = D2RMM.readJson(DIR + 'player\\necromancer.json');
  const moves = D2RMM.readJson(DIR + 'enemy\\' + LIKE + '\\' + LIKE + '_state_machine.json');
  const movesPath = path('enemy/' + ACT4 + '/' + ACT4 + '_state_machine.json');

  // a dying player has empty hands: only those two moves show something, with a weapon he would die standing
  const files = { sprint: '1hs_run', skillloop: '1hs_skill1', fidget01: '1hs_fidget_01', death: 'hth_death', dead: 'hth_dead' };
  moves.animations.forEach((a) => { a.filename = path('player/necromancer/animation/' + (files[a.name] || '1hs_' + a.name) + '.animation'); });
  moves.dependencies.animations = moves.animations.map((a) => a.filename).filter((f, i, all) => all.indexOf(f) === i).map((f) => ({ path: f }));
  moves.name = ACT4 + '_state_machine';

  // what he holds is always the same, whatever he wears: a flail and a shrunken head
  const FLAIL = 'data/hd/items/weapon/mace/flail.json', SKULL = 'data/hd/items/armor/voodoo_head/demon_head.json';
  unit.name = ACT4;
  const root = unit.entities.find((e) => e.name === 'entity_root').components;
  root.find((c) => c.type === 'UnitRootComponent').state_machine_filename = movesPath;
  root.find((c) => c.type === 'SkeletonDefinitionComponent').filename = path('player/necromancer/skeleton/necromancer.skeleton');
  const hand = unit.entities.find((e) => e.name === 'entity_rhand').components.find((c) => c.type === 'UnitAttachmentComponent');
  const sword = hand.filename;
  hand.filename = FLAIL;
  // The chain of a flail moves by a list of its own, or it points straight up. The game has one for the player's Necromancer, whose moves have
  // other numbers than a monster's: so it is his list of moves again, each with the move of the chain that belongs to it
  const chainPath = path('enemy/' + ACT4 + '/' + ACT4 + '_flail_state_machine.json');
  const chains = {};
  D2RMM.readJson('hd\\items\\weapon\\mace\\flail\\flail_necromancer_state_machine.json').animations.forEach((a) => { chains[baseName(a.filename).toLowerCase()] = a.filename; });
  const chain = JSON.parse(JSON.stringify(moves));
  chain.name = ACT4 + '_flail_state_machine';
  // looking around is something he does on top of a move: nothing for the chain
  chain.states.forEach((state) => Object.keys(state.animationBindings).forEach((k) => { state.animationBindings[k] = state.animationBindings[k].filter((n) => !/^additive/.test(n)); }));
  chain.animations = chain.animations.filter((a) => !/^additive/.test(a.name));
  chain.animations.forEach((a) => { a.filename = chains[baseName(a.filename) + '_flail'] || chains['1hs_neutral_flail']; });
  chain.dependencies.animations = chain.animations.map((a) => a.filename).filter((f, i, all) => all.indexOf(f) === i).map((f) => ({ path: f }));
  D2RMM.writeJson(DIR + 'enemy\\' + ACT4 + '\\' + ACT4 + '_flail_state_machine.json', chain);
  hand.attachmentStateMachineFilename = chainPath;
  const offhand = unit.entities.find((e) => e.name === 'entity_shield').components.find((c) => c.type === 'UnitAttachmentComponent');
  const shield = offhand.filename;
  offhand.filename = SKULL;
  unit.entities = unit.entities.filter((e) => e.name !== 'entity_torso').concat(player.entities.filter((e) => e.name !== 'entity_root'));
  const needs = unit.dependencies;
  ['models', 'skeletons', 'textures'].forEach((k) => { needs[k] = player.dependencies[k]; });
  needs.json = needs.json.filter((d) => d.path !== sword && d.path !== shield && !/_state_machine\.json$/.test(d.path)).concat([{ path: movesPath }, { path: chainPath }, { path: FLAIL }, { path: SKULL }]);

  D2RMM.writeJson(DIR + 'enemy\\' + ACT4 + '\\' + ACT4 + '_state_machine.json', moves);
  D2RMM.writeJson(DIR + 'enemy\\' + ACT4 + '.json', unit);
  const models = D2RMM.readJson(DIR + 'monsters.json');
  models[ACT4] = ACT4;
  D2RMM.writeJson(DIR + 'monsters.json', models);
}

// The Skorbis Safeguards Bundle (above this mod) adds plain stand-in rows with our Ids, so a character keeps his mercenary when this
// bundle is removed. Here our real rows take their place: every row whose *SubType starts with the mark goes first.
const STAND_IN = 'Safeguards stand-in';
function removeStandIns(bank) {
  const hire = D2RMM.readTsv(bank + 'hireling.txt');
  const before = hire.rows.length;
  hire.rows = hire.rows.filter((r) => !String(r['*SubType'] || '').startsWith(STAND_IN));
  if (hire.rows.length !== before) D2RMM.writeTsv(bank + 'hireling.txt', hire);
}

// the names go into the game's own file: it looks up the first and the last one while it reads the tables
function addAct4Names() {
  const file = 'local\\lng\\strings\\mercenaries.json';
  const strings = D2RMM.readJson(file);
  ACT4_NAMES.forEach((name, i) => {
    if (strings.some((s) => s && s.Key === nameKey(i))) return;   // the Skorbis Safeguards Bundle (above) added them already: same names
    const entry = { id: D2RMM.getNextStringID(), Key: nameKey(i) };
    ['enUS', 'zhTW', 'deDE', 'esES', 'frFR', 'itIT', 'koKR', 'plPL', 'esMX', 'jaJP', 'ptBR', 'ruRU', 'zhCN'].forEach((lang) => { entry[lang] = name; });
    strings.push(entry);
  });
  D2RMM.writeJson(file, strings);
}

// the texts of the window's Physical Resistance row (shared block); the Skorbis UI Bundle adds the same two, so the first mod does it
function addWindowTexts() {
  const file = 'local\\lng\\strings\\ui.json';
  const strings = D2RMM.readJson(file);
  const missing = Object.entries({ skPhysicalResist: 'Physical Resistance', skTipPhysicalResist: 'Reduces Physical damage received.' })
    .filter(([key]) => !strings.some((s) => s && s.Key === key));
  if (!missing.length) return;
  missing.forEach(([key, text]) => {
    const entry = { id: D2RMM.getNextStringID(), Key: key };
    ['enUS', 'zhTW', 'deDE', 'esES', 'frFR', 'itIT', 'koKR', 'plPL', 'esMX', 'jaJP', 'ptBR', 'ruRU', 'zhCN'].forEach((lang) => { entry[lang] = text; });
    strings.push(entry);
  });
  D2RMM.writeJson(file, strings);
}

// small skill icons: the game has only the ones its own mercenaries use. The plugin offers a longer sheet (the game's 29 icons,
// then these), so the hire window and the mercenary window must look there
const ICONS = ['teeth', 'bone spear', 'bone spirit', 'decrepify', 'amplify damage', 'lower resist', 'life tap', 'bone armor', 'dim vision',
  'pierce', 'fend', 'meteor', 'frozen orb', 'nova', 'fire mastery', 'cold mastery', 'lightning mastery',
  'battle orders', 'war cry', 'whirlwind',
  'berserk', 'magic arrow', 'strafe', 'slow missiles', 'double throw', 'throwing mastery', 'increased speed', 'shout'];
const ICON_SHEET = 'D2RLoader/skorbis-merc-bundle/HrSkillIcon';
function useIconSheet(widget) {
  if (widget.fields && widget.fields.skillIconFilename) widget.fields.skillIconFilename = ICON_SHEET;
  (widget.children || []).forEach(useIconSheet);
}
// More than 3 skills: the game fills Skill0 .. Skill5 by name when they are there, but its windows only have three. The icons share the
// room of the window (right = where it ends) and get smaller when they must. While no mercenary has a 4th skill nothing changes.
function mostSkills() {
  let most = 0;
  ['global\\excel\\', 'global\\excel\\base\\'].forEach((bank) => D2RMM.readTsv(bank + 'hireling.txt').rows.forEach((row) => {
    most = Math.max(most, [1, 2, 3, 4, 5, 6].filter((n) => String(row['Skill' + n] || '').trim() !== '').length);
  }));
  return most;
}
function addSkillPlaces(widget, count, right) {
  const kids = widget.children || [];
  const icons = [0, 1, 2].map((i) => kids.find((c) => c && c.name === 'Skill' + i));
  if (icons.every((c) => c && c.fields && c.fields.rect && typeof c.fields.rect.x === 'number')) {
    if (kids.some((c) => c && c.name === 'Skill3')) return;
    const first = icons[0].fields.rect, ICON = 130, GAP = 4;
    const scale = first.scale || 1, step = icons[1].fields.rect.x - first.x;
    const width = Math.min(ICON * scale, (right - first.x - (count - 1) * GAP) / count);
    const pitch = Math.min(step, (right - first.x - width) / (count - 1));
    const y = first.y + (ICON * scale - width) / 2;
    const all = [];
    for (let i = 0; i < count; i += 1) {
      const icon = JSON.parse(JSON.stringify(icons[Math.min(i, 2)]));
      icon.name = 'Skill' + i;
      Object.assign(icon.fields.rect, { x: Math.round(first.x + i * pitch), y: Math.round(y), scale: Math.floor(width / ICON * 100) / 100 });
      all.push(icon);
    }
    const at = kids.indexOf(icons[0]);
    widget.children = kids.filter((c) => !icons.includes(c));
    widget.children.splice(at, 0, ...all);
    // the UI Bundle's hover areas, when it ran first: as many as icons, each one on its icon
    const areas = widget.children.filter((c) => c && /^SkorbisMercSkill\dTip$/.test(c.name || ''));
    if (areas.length > 0) {
      const place = widget.children.indexOf(areas[0]), size = Math.round(all[0].fields.rect.scale * ICON);
      widget.children = widget.children.filter((c) => !areas.includes(c));
      widget.children.splice(place, 0, ...all.map((icon, i) => {
        const area = JSON.parse(JSON.stringify(areas[0]));
        area.name = 'SkorbisMercSkill' + i + 'Tip';
        Object.assign(area.fields.rect, { y: icon.fields.rect.y, width: size, height: size });
        return area;
      }));
    }
    return;
  }
  kids.forEach((c) => c && addSkillPlaces(c, count, right));
}
function addAct4Icons() {
  const most = mostSkills();
  ['global\\excel\\', 'global\\excel\\base\\'].forEach((bank) => {
    const data = D2RMM.readTsv(bank + 'skilldesc.txt');
    data.rows.forEach((row) => {
      const n = ICONS.indexOf(row.skilldesc);
      if (n >= 0 && !row.HireableIconCel) row.HireableIconCel = String(29 + n);
    });
    D2RMM.writeTsv(bank + 'skilldesc.txt', data);
  });
  const LAYOUTS = 'global\\ui\\layouts\\';
  [['hiremenupanelhd.json', 631], ['controller\\hiremenupanelhd.json', 1466], ['controller\\hirelinginventorypanelhd.json', 1271],
    ['controller\\pc\\handheld\\hirelinginventorypanelhd.json', 1271]].forEach(([file, right]) => {
    const other = D2RMM.readJson(LAYOUTS + file);
    if (most > 3) addSkillPlaces(other, most, right);
    useIconSheet(other);
    D2RMM.writeJson(LAYOUTS + file, other);
  });
  if (most > 3) addSkillPlaces(layout, most, 1067);   // the tall window (shared block) has its places already
  useIconSheet(layout);
}

// the pictures in the empty weapon slots: a weapon and a shield as for the Iron Wolf, and for the thrower as for the one with Frenzy
function addNewSlots(monsterClass, throwerClass) {
  const slots = layout.fields.slotBackgroundOverrides;
  const wolf = Array.isArray(slots) && slots.find((o) => o.monsterClass === 359);
  if (wolf) slots.push(Object.assign({}, wolf, { monsterClass }));
  const frenzy = Array.isArray(slots) && slots.find((o) => o.monsterClass === 560);
  if (frenzy) slots.push(Object.assign({}, frenzy, { monsterClass: throwerClass }));
}

// ---- several mercenaries: the page bar under the values and the list that opens above it ----
// "Merc 2 / 5 - Name" with the game's own stash arrows. Both stand far outside the screen until the plugin brings them in (several_ui.cpp,
// same numbers and names there): with fewer than two mercenaries, or without the plugin, the window looks as before. Hidden is not enough,
// the game shows everything again when it opens the window. The plugin reads the clicks itself and writes every text.
function severalBar() {
  const BAR = { x: -6000, y: 1583, width: 697, height: 64 };   // the plugin: x 232
  const LIST = { bottom: 1566, pad: 9, row: 87 };
  const rgb = (r, g, b) => ({ r, g, b, a: 255 });
  const box = (name, x, y, width, height, c, a) => ({ type: 'RectangleWidget', name, fields: { rect: { x, y, width, height }, color: [c[0] / 255, c[1] / 255, c[2] / 255, a] } });
  const text = (name, x, y, width, height, color, size, h, face) => ({ type: 'TextBoxWidget', name, fields: { rect: { x, y, width, height },
    style: { fontColor: color, pointSize: size, fontFace: face || 'Exocet', alignment: { h, v: 'center' }, dropShadow: '$DefaultDropShadow', spacing: '$MinimumSpacing', options: { lineWrap: false } } } });
  const arrow = (name, x, file) => ({ type: 'ButtonWidget', name, fields: { rect: { x, y: 0, width: 64, height: 64 }, filename: 'PANEL\\Stash\\' + file,
    normalFrame: 0, hoveredFrame: 1, pressedFrame: 2, disabledFrame: 3 } });
  const GOLD_LINE = [126, 100, 48], DARK_LINE = [50, 40, 22], BLACK = [6, 6, 7];
  const GOLD = '$FontColorGoldYellow', WHITE = '$FontColorWhite', DEAD = rgb(120, 120, 120), FREE = rgb(96, 96, 96);

  const bar = [
    box('SkorbisMercBarLine', 0, 0, BAR.width, BAR.height, GOLD_LINE, 1),
    box('SkorbisMercBarLine2', 2, 2, BAR.width - 4, BAR.height - 4, DARK_LINE, 1),
    box('SkorbisMercBarBack', 4, 4, BAR.width - 8, BAR.height - 8, BLACK, 1),
  ];
  // the arrow of the belt on the top edge: there is a list (40 x 20, tools/make_bar_arrow.py)
  copyArt('merc_bar_arrow');
  bar.push({ type: 'ImageWidget', name: 'SkorbisMercBarTop', fields: { rect: { x: Math.round(BAR.width / 2) - 20, y: -19 }, filename: 'PANEL\\SkorbisMerc\\merc_bar_arrow' } });
  bar.push(text('SkorbisMercBarText', 74, 0, BAR.width - 148, BAR.height, GOLD, '$MediumFontSize', 'center'));
  bar.push(text('SkorbisMercBarTextOpen', 74, 0, BAR.width - 148, BAR.height, WHITE, '$MediumFontSize', 'center'));
  bar.push(arrow('SkorbisMercBarLeft', 4, 'Stash_LeftArrow'));
  bar.push(arrow('SkorbisMercBarRight', BAR.width - 68, 'Stash_RightArrow'));

  const list = [box('SkorbisMercListFrame0', 0, LIST.bottom - 100, BAR.width, 100, GOLD_LINE, 1), box('SkorbisMercListFrame1', 0, LIST.bottom - 100, BAR.width, 100, DARK_LINE, 1),
    box('SkorbisMercListFrame2', 0, LIST.bottom - 100, BAR.width, 100, BLACK, 1)];
  const W = BAR.width - 2 * LIST.pad;
  for (let i = 0; i < 5; i += 1) {   // row 0 is the lowest one
    const n = 'SkorbisMercRow' + i;
    const mark = text(n + 'FreeMark', 60, 7, 72, 72, rgb(70, 70, 70), '$MediumLargeFontSize', 'center');
    mark.fields.text = '?';
    const container = (name, children) => ({ type: 'ImageWidget', name, fields: { rect: { x: 0, y: 0, width: W, height: LIST.row }, visible: false }, children });
    list.push({ type: 'ImageWidget', name: n, fields: { rect: { x: LIST.pad, y: LIST.bottom - LIST.pad - (i + 1) * LIST.row, width: W, height: LIST.row }, visible: false }, children: [
      { type: 'ClickCatcherWidget', name: n + 'Catcher', fields: { rect: { x: 0, y: 0, width: W, height: LIST.row } } },
      container(n + 'Hover', [box(n + 'HoverBack', 0, 1, W, LIST.row - 2, [34, 70, 28], 1)]),
      container(n + 'Shown', [box(n + 'ShownLine', 0, 1, W, LIST.row - 2, [96, 150, 235], 1), box(n + 'ShownBack', 2, 3, W - 4, LIST.row - 6, [10, 16, 32], 1)]),
      text(n + 'Number', 4, 0, 52, LIST.row, GOLD, '$MediumFontSize', 'center'),
      { type: 'ImageWidget', name: n + 'Picture', fields: { rect: { x: 60, y: 7 }, filename: 'HIREABLES\\rogueicon' } },
      text(n + 'Name', 150, 4, 360, 44, WHITE, '$MediumFontSize', 'left'),
      text(n + 'NameDead', 150, 4, 360, 44, DEAD, '$MediumFontSize', 'left'),
      text(n + 'Type', 150, 44, 400, 36, GOLD, '$SmallFontSize', 'left', 'Formal'),
      text(n + 'TypeDead', 150, 44, 400, 36, DEAD, '$SmallFontSize', 'left', 'Formal'),
      text(n + 'Life', 510, 0, W - 528, LIST.row, rgb(90, 190, 70), '$MediumFontSize', 'right'),
      text(n + 'LifeMid', 510, 0, W - 528, LIST.row, rgb(200, 180, 60), '$MediumFontSize', 'right'),
      text(n + 'LifeLow', 510, 0, W - 528, LIST.row, rgb(220, 110, 40), '$MediumFontSize', 'right'),
      text(n + 'Dead', 510, 0, W - 528, LIST.row, rgb(214, 72, 64), '$MediumFontSize', 'right'),
      container(n + 'Free', [text(n + 'FreeNumber', 4, 0, 52, LIST.row, FREE, '$MediumFontSize', 'center'), box(n + 'FreeLine', 60, 7, 72, 72, [70, 70, 70], 1),
        box(n + 'FreeBack', 62, 9, 68, 68, [16, 16, 17], 1), mark,
        text(n + 'FreeText', 150, 0, 400, LIST.row, FREE, '$MediumFontSize', 'left')]),
    ] });
  }
  const kids = layout.children;
  // a dead one in the window: his life, a dark layer over everything, the title. Outside the screen as the bar, the plugin: x 0
  const life = JSON.parse(JSON.stringify(kids.find((c) => c.name === 'HPStat') || text('', 328, 1161, 237, 59, WHITE, '$SmallFontSize', 'center')));
  const title = { type: 'TextBoxWidget', name: 'SkorbisMercDeadTitle', fields: { rect: '$InGamePanelTitleRect',
    style: { fontColor: rgb(150, 150, 150), pointSize: '$LargeFontSize', dropShadow: '$DefaultDropShadow', alignment: { h: 'center', v: 'center' }, spacing: '$ReducedSpacing' } } };
  kids.push({ type: 'ImageWidget', name: 'SkorbisMercDead', fields: { rect: { x: BAR.x, y: 0, width: 1162, height: 1713 } }, children: [
    Object.assign(life, { name: 'SkorbisMercDeadLife' }), box('SkorbisMercDeadDark', 14, 14, 1120, 1671, [0, 0, 0], 0.45), title] });
  kids.push({ type: 'ImageWidget', name: 'SkorbisMercBar', fields: { rect: BAR }, children: bar });
  kids.push({ type: 'ImageWidget', name: 'SkorbisMercList', fields: { rect: { x: BAR.x, y: 0, width: BAR.width, height: LIST.bottom } }, children: list });

  // the list "who leaves?" over the hire window when the maximum is reached. Outside the screen as well; the plugin sets the height and texts
  const p = 'SkorbisReplace', TOP = 78, FOOT = 168, full = TOP + 5 * LIST.row + FOOT, red = rgb(214, 72, 64);
  const ask = [{ type: 'ClickCatcherWidget', name: p + 'Catcher', fields: { rect: { x: 0, y: 0, width: BAR.width, height: full } } },
    box(p + 'Frame0', 0, 0, BAR.width, full, [170, 138, 66], 1), box(p + 'Frame1', 3, 3, BAR.width - 6, full - 6, [60, 48, 24], 1), box(p + 'Frame2', 6, 6, BAR.width - 12, full - 12, BLACK, 1),
    text(p + 'Title', 10, 14, BAR.width - 20, 56, GOLD, '$MediumLargeFontSize', 'center')];
  for (let i = 0; i < 5; i += 1) {   // row 0 is the highest one
    const n = p + 'Row' + i;
    ask.push({ type: 'ImageWidget', name: n, fields: { rect: { x: LIST.pad, y: TOP + i * LIST.row, width: W, height: LIST.row } }, children: [
      { type: 'ImageWidget', name: n + 'Hover', fields: { rect: { x: 0, y: 0, width: W, height: LIST.row } }, children: [box(n + 'HoverBack', 0, 1, W, LIST.row - 2, [34, 70, 28], 1)] },
      text(n + 'Number', 4, 0, 52, LIST.row, GOLD, '$MediumFontSize', 'center'),
      { type: 'ImageWidget', name: n + 'Picture', fields: { rect: { x: 60, y: 7 }, filename: 'HIREABLES\\rogueicon' } },
      text(n + 'Name', 150, 4, 300, 44, WHITE, '$MediumFontSize', 'left'),
      text(n + 'NameDead', 150, 4, 300, 44, DEAD, '$MediumFontSize', 'left'),
      text(n + 'Type', 150, 44, 320, 36, GOLD, '$SmallFontSize', 'left', 'Formal'),
      text(n + 'TypeDead', 150, 44, 320, 36, DEAD, '$SmallFontSize', 'left', 'Formal'),
      text(n + 'Right', 400, 0, W - 418, LIST.row, GOLD, '$MediumFontSize', 'right'),
      text(n + 'RightDead', 400, 0, W - 418, LIST.row, red, '$MediumFontSize', 'right'),
    ] });
  }
  ask.push({ type: 'ImageWidget', name: p + 'Foot', fields: { rect: { x: 0, y: full - FOOT, width: BAR.width, height: FOOT } }, children: [
    text(p + 'Line0', 10, 10, BAR.width - 20, 40, WHITE, '$SmallFontSize', 'center', 'Formal'),
    text(p + 'Line1', 10, 50, BAR.width - 20, 40, WHITE, '$SmallFontSize', 'center', 'Formal'),
    text(p + 'Cancel', 220, 100, BAR.width - 440, 54, WHITE, '$MediumFontSize', 'center'),
    text(p + 'CancelOver', 220, 100, BAR.width - 440, 54, '$FontColorBlue', '$MediumFontSize', 'center'),
  ] });
  const foot = ask[ask.length - 1].children;
  [['Yes', 130], ['No', 367]].forEach(([word, x]) => foot.push(text(p + word, x, 100, 200, 54, WHITE, '$MediumFontSize', 'center'), text(p + word + 'Over', x, 100, 200, 54, '$FontColorBlue', '$MediumFontSize', 'center')));
  const HIRE = 'global\\ui\\layouts\\hiremenupanelhd.json';
  const hire = D2RMM.readJson(HIRE);
  hire.children.push({ type: 'ImageWidget', name: p, fields: { rect: { x: BAR.x, y: 330, width: BAR.width, height: full } }, children: ask });
  D2RMM.writeJson(HIRE, hire);
  // the same list in a panel of the plugin: resurrect and dismiss, in the middle of the screen
  D2RMM.writeJson('global\\ui\\layouts\\skorbis-merc-bundle\\merclisthd.json', { type: 'Panel', name: 'skorbis-merc-bundle/MercList',
    fields: { rect: { x: -BAR.width / 2 + 0.5, y: -full / 2 - 0.5, width: BAR.width, height: full }, anchor: { x: 0.5, y: 0.5 }, priority: 30 },
    children: [{ type: 'ImageWidget', name: p, fields: { rect: { x: 0, y: 0, width: BAR.width, height: full } }, children: ask }] });
}

// ==== with a controller: slots, their pictures and the bar in the controller's mercenary window ====
// The window itself is the shared block's (buildPad): the game's own, with our slot places. A bar "Merc 2 / 5 - Name" with two arrows stands under
// the values: the plugin writes the text and gets the clicks (several_pad.cpp, same names there). It stands on the screen from the start, so
// that the way of the D-pad never leads out of it. Art: tools/make_controller_doll.py (merc_pad_box_<slot>, places as there).
// A layout based on another one takes over the fields of widgets with the same name, and no widget it does not name itself.
const PAD = { bar: { x: 304, y: 1320, width: 697, height: 64 }, frame: { x: 13, y: 11 },
  slots: { gloves: { x: 179, y: 466 }, feet: { x: 931, y: 466 }, belt: { x: 553, y: 564 }, right_hand: { x: 415, y: 564 }, left_hand: { x: 789, y: 564 }, neck: { x: 789, y: 191 } } };
function controllerWindow() {
  const on = (location) => enabled.some((s) => s.location === location);
  // the first of these slots that is there: a way must never lead to a slot that is switched off
  const to = (...names) => ({ name: 'slot_' + names.find((n) => ['head', 'torso', 'right_arm', 'left_arm'].includes(n) || on(n)) });
  const LEFT = { name: 'SkorbisMercPadLeft' }, RIGHT = { name: 'SkorbisMercPadRight' }, OUT = { panelBoundary: true };   // OUT = over to the inventory
  const low = (locations, other) => { const n = locations.find(on); return n ? { name: 'slot_' + n } : other; };
  const ways = {
    right_arm: { right: to('torso'), up: to('head'), down: low(['gloves', 'right_hand'], LEFT) },
    left_arm: { left: to('neck', 'torso'), right: OUT, up: to('head'), down: low(['feet', 'left_hand'], RIGHT) },
    head: { left: to('right_arm'), right: to('neck', 'left_arm'), down: to('torso') },
    torso: { left: to('right_arm'), right: to('left_arm'), up: to('head'), down: low(['belt', 'right_hand', 'left_hand'], LEFT) },
    gloves: { right: to('right_hand', 'belt', 'left_hand', 'feet', 'torso'), up: to('right_arm'), down: LEFT },
    belt: { left: to('right_hand', 'gloves', 'right_arm'), right: to('left_hand', 'feet', 'left_arm'), up: to('torso'), down: LEFT },
    feet: { left: to('left_hand', 'belt', 'right_hand', 'gloves', 'torso'), right: OUT, up: to('left_arm'), down: RIGHT },
    neck: { left: to('head'), right: to('left_arm'), up: to('head'), down: low(['left_hand'], to('feet', 'belt', 'torso')) },
    right_hand: { left: to('gloves', 'right_arm'), right: to('belt', 'left_hand', 'feet', 'torso'), up: to('torso'), down: LEFT },
    left_hand: { left: to('belt', 'right_hand', 'gloves', 'torso'), right: to('feet', 'left_arm'), up: to('neck', 'torso'), down: RIGHT },
  };
  const BAR = PAD.bar;
  const image = (name, x, y, sprite) => ({ type: 'ImageWidget', name, fields: { rect: { x, y }, filename: 'PANEL\\SkorbisMerc\\' + sprite } });
  const picture = (location) => 'merc_pad_box_' + ({ right_hand: 'rring', left_hand: 'lring' }[location] || location);
  const arrow = (name, x, file, navigation) => ({ type: 'ButtonWidget', name, fields: { rect: { x, y: 0, width: 64, height: 64 }, filename: 'PANEL\\Stash\\' + file,
    normalFrame: 0, hoveredFrame: 1, pressedFrame: 2, disabledFrame: 3, navigation } });
  const plate = (name, inside, c) => ({ type: 'RectangleWidget', name, fields: { rect: { x: inside, y: inside, width: BAR.width - 2 * inside, height: BAR.height - 2 * inside }, color: [c[0] / 255, c[1] / 255, c[2] / 255, 1] } });
  const bar = { type: 'Widget', name: 'SkorbisMercPad', fields: { rect: BAR }, children: [
    plate('SkorbisMercPadLine', 0, [126, 100, 48]), plate('SkorbisMercPadLine2', 2, [50, 40, 22]), plate('SkorbisMercPadBack', 4, [6, 6, 7]),
    { type: 'TextBoxWidget', name: 'SkorbisMercPadText', fields: { rect: { x: 74, y: 0, width: BAR.width - 148, height: BAR.height }, text: '',
      style: { fontColor: '$FontColorGoldYellow', pointSize: '$MediumFontSize', fontFace: 'Exocet', alignment: { h: 'center', v: 'center' },
        dropShadow: '$DefaultDropShadow', spacing: '$MinimumSpacing', options: { lineWrap: false } } } },
    arrow('SkorbisMercPadLeft', 4, 'Stash_LeftArrow', { right: RIGHT, up: to('belt', 'gloves', 'torso') }),
    arrow('SkorbisMercPadRight', BAR.width - 68, 'Stash_RightArrow', { left: LEFT, right: OUT, up: to('feet', 'left_arm') }),
  ] };
  let done = 0;
  SkorbisMercWindow.PAD_FILES.forEach((file) => {
    const path = 'global\\ui\\layouts\\' + file;
    const pad = D2RMM.readJson(path);
    const kids = pad.children || [];
    const find = (name) => kids.find((c) => c && c.name === name);
    const back = find('Background');
    if (find('SkorbisMercPad') || !back || String(back.fields.filename).indexOf('Pad_Merc') < 0) return;   // another mod's window: the block has said so
    kids.splice(kids.indexOf(find('slot_left_arm')) + 1, 0, ...enabled.map((s) => ({ type: 'InventorySlotWidget', name: 'slot_' + s.location,
      fields: { rect: Object.assign({}, s.rect, PAD.slots[s.location]), cellSize: '$ItemCellSize', location: s.location, backgroundFilename: 'PANEL\\Inventory\\' + s.bg, isHireable: true } })));
    kids.splice(kids.indexOf(back) + 1, 0, ...enabled.map((s) => image('SkorbisMercPadBox_' + s.location, PAD.slots[s.location].x - PAD.frame.x, PAD.slots[s.location].y - PAD.frame.y,
      picture(s.location))));
    Object.keys(ways).forEach((location) => {
      const slot = find('slot_' + location);
      if (slot) slot.fields.navigation = ways[location];
    });
    kids.push(bar);
    D2RMM.writeJson(path, pad);
    done += 1;
  });
  if (done) enabled.forEach((s) => copyArt(picture(s.location)));
}
// ==== end: with a controller ====

if (has('SkorbisMercPaperdoll')) {
  console.warn(NAME + ': the merc window already has the extra slots, skipped.');
} else {
  addAct4Names();
  addWindowTexts();
  const classes = ['global\\excel\\', 'global\\excel\\base\\'].map((bank) => {
    removeStandIns(bank);
    editInventory(bank + 'inventory.txt');
    editItemTypes(bank + 'itemtypes.txt');
    const act4 = addAct4Rows(bank);
    openHands(bank);
    newSkillCells(bank);
    if (NEW_SKILLS) {
      newSkills(bank);
      addWhirlwind(bank);
    }
    addNewTypes(bank);
    return act4;
  });
  if (classes[0] !== classes[1]) console.error(NAME + ': the two table banks have a different number of monsters, the Act 4 mercenary will look wrong.');
  addAct4Look();
  addStrafeLook();
  addThrowerLook();   // before the Whirlwind: that is for the other two barbarians
  if (NEW_SKILLS) addWhirlwindLook();
  addNewSlots(classes[0], classes[0] + 1);
  addAct4Icons();
  if (windowOk) {
    severalBar();
    editMercWindow();
    controllerWindow();
    console.log(NAME + ': slots ' + (enabled.map((s) => s.location).join(', ') || 'none (all switched off)') + '.');
  } else {
    D2RMM.writeJson(MERC_PATH, layout);
    console.error(NAME + ': no new slots! The mercenary window could not be made taller (another mod changed it too much?).');
  }
}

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
  LF.edit('hirelinginventorypanelhd.json', (L) => { if (LF.place(L, 'Merc', 'left', 'PANEL\\SkorbisMerc')) LF.text(L); });
  LF.art(ART, [1162]);
  LF.edit('hiremenupanelhd.json', (L) => LF.text(L, { only: /^SkorbisReplace/, percent: 100 }));   // the game makes this whole window larger
  LF.edit('skorbis-merc-bundle\\merclisthd.json', (L) => {   // the same list in the middle of the screen: as large as over the hire window
    const { width, height } = L.fields.rect, scale = 1.16;
    LF.rect(L, 'MercListRect', { scale, x: Math.round(-width * scale / 2), y: Math.round(-height * scale / 2) });
    LF.text(L, { percent: 100 });
  });
  LF.finish();
}
largeFont();
