// Skorbis QoL Bundle - data part (D2RMM mod).
// 1. The deposit button: its child layouts for the player inventory and the stash + art. The plugin places it and shows it.
// 2. Option "carryManyUniqueCharms": clears carry1 ("only one at a time") on the unique charms.
// 3. Option "waypointWindow": the taller Waypoint window with room for one more row per act.
// 3b. Option "cowWaypoint": the Secret Cow Level gets a waypoint number and a stone plate for it, that window the row "The Secret Cow Level" (the plugin does the rest).
// 4. The tick box "Light pillar + map sign" in the window of a Loot Filter rule.
// 5. The signs for the map and the labels (one sprite), options "coloured...": item pictures in own colours, options "rune...": effects on runes.
// 6. Options "skip...": the films at the start and of the story do not play.
// 7. Option "noTownRoofs": the hall in the town of Act IV without its roof.
// 8. Option "armoryWindow": the layout of the plugin's Armory window (saved builds).
// 9. The Charm Inventory: its window in every size, the same as a tab for a controller, and its button.

// The plugin: in the release its DLL is in this mod's folder (d2rloader\plugins), so one folder is the whole bundle. D2RMM installs it
// with the mod. No such folder here (a build from source, the DLL is on D2RMM's Plugins tab) = nothing is copied.
D2RMM.copyFile('d2rloader\\plugins', '..\\..\\d2rloader\\plugins', true);

// Art: our sprite (+ its .lowend) from the mod folder into the output mod.
const ART = 'hd\\global\\ui\\panel\\skorbisqol\\';
function copyArt(name) {
  D2RMM.copyFile(ART + name + '.sprite', ART + name + '.sprite', true);
  D2RMM.copyFile(ART + name + '.lowend.sprite', ART + name + '.lowend.sprite', true);
}

// The same, and whether the picture is there now. copyFile says nothing when a file is missing, so the copy is read back.
function hasArt(name) {
  copyArt(name);
  return ['.sprite', '.lowend.sprite'].every((end) => {
    try { return D2RMM.readTxt(ART + name + end) !== ''; } catch (e) { return false; }
  });
}

// Top-level child of a layout by name (first match).
function findChild(layout, name) {
  return (layout.children || []).find((c) => c && c.name === name);
}

// One text of ours in the game's strings, the same in every language. A text that is there already stays (another Skorbis mod wrote it).
function addText(key, text) {
  const file = 'local\\lng\\strings\\ui.json', strings = D2RMM.readJson(file);
  if (strings.some((s) => s && s.Key === key)) return;
  const entry = { id: D2RMM.getNextStringID(), Key: key };
  ['enUS', 'zhTW', 'deDE', 'esES', 'frFR', 'itIT', 'koKR', 'plPL', 'esMX', 'jaJP', 'ptBR', 'ruRU', 'zhCN'].forEach((lang) => { entry[lang] = text; });
  strings.push(entry);
  D2RMM.writeJson(file, strings);
}

// ---- deposit button ----
// Root hidden until the plugin puts it into its slot. No onClickMessage: the plugin binds the clicks (a click target the
// game does not know makes it assert). The smaller ones are for the frames of the Skorbis UI Bundle; without their pictures the normal ones stay.
['deposit_buttonbase', 'deposit_button', 'deposit_button_ready'].forEach(copyArt);
const depositReadyFramed = hasArt('deposit_button_ready_framed'), depositFramed = hasArt('deposit_button_framed') && depositReadyFramed;
if (!depositFramed) console.warn('Deposit: a smaller picture of its button is not in this mod, the normal one stands in the frame.');
const button = (name, sprite, tooltip, visible) => ({
  type: 'ButtonWidget', name: name,
  fields: { rect: { x: 0, y: 0 }, filename: 'PANEL\\SkorbisQol\\' + sprite, normalFrame: 0, pressedFrame: 1, disabledFrame: 2,
    hoveredFrame: 3, tooltipString: tooltip, visible: visible },
});
D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\DepositButtonhd.json', {
  type: 'ImageWidget', name: 'skorbis-qol-bundle/DepositButton',
  fields: { rect: { x: 126, y: 1526, width: 98, height: 98 }, filename: 'PANEL\\SkorbisQol\\Deposit_ButtonBase', visible: false },
  children: [
    button('DepositIdle', 'Deposit_Button', 'Open your stash to deposit', true),
    button('DepositReady', 'Deposit_Button_Ready', 'Deposit stash stackables', false),
  ].concat(depositFramed ? [
    button('DepositIdleFramed', 'Deposit_Button_Framed', 'Open your stash to deposit', false),
    button('DepositReadyFramed', 'Deposit_Button_Ready_Framed', 'Deposit stash stackables', false),
  ] : []),
});

// The same button for a slot on the stash (Skorbis UI Bundle, Stash Buttons): the stash is open there, so always the open chest. The smaller
// one is for the frames of the UI Bundle. Away from the window until the plugin puts it into its slot.
D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\DepositStashhd.json', {
  type: 'ImageWidget', name: 'skorbis-qol-bundle/DepositStash',
  fields: { rect: { x: -5000, y: 1488, width: 98, height: 98 }, filename: 'PANEL\\SkorbisQol\\Deposit_ButtonBase', visible: false },
  children: [
    button('DepositStashPlain', 'Deposit_Button_Ready', 'Deposit stash stackables', true),
  ].concat(depositReadyFramed ? [button('DepositStashFramed', 'Deposit_Button_Ready_Framed', 'Deposit stash stackables', false)] : []),
});

// ---- the same button with a controller: beside the gold box of the controller's inventory (the plugin takes the place from there). The D-pad goes
// left from the gold to it. The button stays visible when Deposit is off, so this way never leads to nothing.
const pad = (name, sprite, tooltip, visible) => {
  const b = button(name, sprite, tooltip, visible);
  b.fields.navigation = { left: { panelBoundary: true }, right: { name: 'gold_button' }, up: { name: 'grid' } };
  return b;
};
D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\DepositPadhd.json', {
  type: 'ImageWidget', name: 'skorbis-qol-bundle/DepositPad',
  fields: { rect: { x: 414, y: 1307, width: 98, height: 98 }, filename: 'PANEL\\SkorbisQol\\Deposit_ButtonBase' },
  children: [
    pad('DepositPadIdle', 'Deposit_Button', 'Deposit stash stackables', true),
    pad('DepositPadReady', 'Deposit_Button_Ready', 'Deposit stash stackables', false),
  ],
});
{
  const path = 'global\\ui\\layouts\\controller\\playerinventoryoriginallayouthd.json';
  const inventory = D2RMM.readJson(path);
  const gold = (inventory.children || []).find((c) => c && c.name === 'gold_button');
  if (gold && gold.fields && gold.fields.navigation) {
    gold.fields.navigation.left = { name: 'DepositPadIdle' };
    D2RMM.writeJson(path, inventory);
  } else console.warn('Deposit button: no gold_button in the controller inventory, the D-pad does not reach it.');
}

// ---- button of Identify All ----
// One layout for a slot in the inventory, one for a slot on the stash; away from the window until the plugin puts it into its slot. The smaller
// button (tools/gen_identify_button.py) is for the frames of the Skorbis UI Bundle; without its picture the normal one stays.
copyArt('identify_button');
const identifyFramed = hasArt('identify_button_framed');
if (!identifyFramed) console.warn('Identify All: the smaller picture of its button is not in this mod, the normal one stands in the frame.');
const identify = (name, sprite, visible) => button(name, sprite, 'Identify all items', visible);
[['IdentifyButton', 'IdentifyInv', 'IdentifyInvFramed'], ['IdentifyStash', 'IdentifyStashPlain', 'IdentifyStashFramed']].forEach(([id, plain, framed]) => {
  D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\' + id + 'hd.json', {
    type: 'ImageWidget', name: 'skorbis-qol-bundle/' + id,
    fields: { rect: { x: -5000, y: 1488, width: 98, height: 98 }, filename: 'PANEL\\SkorbisQol\\Deposit_ButtonBase', visible: false },
    children: [identify(plain, 'Identify_Button', true)].concat(identifyFramed ? [identify(framed, 'Identify_Button_Framed', false)] : []),
  });
});

// ---- button of Stash Anywhere, for a slot in the inventory ----
// Two pictures as for Deposit: lid closed while the stash is closed, lid open while it is open. Both again with the orange portal, for the Town
// Portal reward of the Chronicle. The plugin shows the right one.
// Away from the window until the plugin puts it into its slot. Without its pictures there is no button, the key does the work. (copyFile says nothing
// when a file is missing, so the copy is read back.)
const stashLooks = ['stash_button', 'stash_button_open', 'stash_button_gold', 'stash_button_gold_open'];
const stashThere = (names) => names.every((name) => {
  copyArt(name);
  return ['.sprite', '.lowend.sprite'].every((end) => {
    try { return D2RMM.readTxt(ART + name + end) !== ''; } catch (e) { return false; }
  });
});
// All four again smaller, for the frames of the Skorbis UI Bundle; without those pictures the normal ones stay.
const stashArt = stashThere(stashLooks), stashFramed = stashThere(stashLooks.map((name) => name + '_framed'));
if (!stashArt) console.warn('Stash Anywhere: the picture of its button is not in this mod, so there is no button. The hotkey works.');
else if (!stashFramed) console.warn('Stash Anywhere: a smaller picture of its button is not in this mod, the normal ones stand in the frame.');
D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\StashButtonhd.json', {
  type: 'ImageWidget', name: 'skorbis-qol-bundle/StashButton',
  fields: { rect: { x: -5000, y: 1526, width: 98, height: 98 }, filename: 'PANEL\\SkorbisQol\\Deposit_ButtonBase', visible: false },
  children: stashArt ? [
    button('StashInv', 'Stash_Button', 'Opens your stash', true),
    button('StashInvOpen', 'Stash_Button_Open', 'Closes your stash', false),
    button('StashInvGold', 'Stash_Button_Gold', 'Opens your stash', false),
    button('StashInvGoldOpen', 'Stash_Button_Gold_Open', 'Closes your stash', false),
  ].concat(stashFramed ? [
    button('StashInvFramed', 'Stash_Button_Framed', 'Opens your stash', false),
    button('StashInvOpenFramed', 'Stash_Button_Open_Framed', 'Closes your stash', false),
    button('StashInvGoldFramed', 'Stash_Button_Gold_Framed', 'Opens your stash', false),
    button('StashInvGoldOpenFramed', 'Stash_Button_Gold_Open_Framed', 'Closes your stash', false),
  ] : []) : [],
});

// ---- button of Lock ----
// One picture for each mode (open, worn gear, charms, both), each again a little smaller for the frames of the Skorbis UI Bundle, for a slot in the
// inventory and for one on the stash. The plugin shows the right one of the eight and lays it into its slot; until then it is away from the window.
// Without its pictures there is no button, the two keys do the work (see Stash Anywhere).
const lockLooks = [['Open', 'Lock: open'], ['Gear', 'Locked: worn gear'], ['Charms', 'Locked: charms'], ['All', 'Locked: worn gear and charms']];
const lockArt = (end) => lockLooks.every(([look]) => hasArt('lock_button_' + look.toLowerCase() + end));
const lockPlain = lockArt(''), lockFramed = lockArt('_framed');
if (!lockPlain) console.warn('Lock: the pictures of its button are not in this mod, so there is no button. The keys work.');
else if (!lockFramed) console.warn('Lock: the smaller pictures of its button are not in this mod, the normal ones stand in the frames.');
[['LockButton', 'LockInv'], ['LockStash', 'LockStash']].forEach(([id, prefix]) => {
  const looks = (name, sprite, shown) => lockLooks.map(([look, tooltip]) => {
    const one = button(prefix + look + name, 'Lock_Button_' + look + sprite, tooltip, shown && look === 'Open');
    if (id === 'LockStash' && look === 'Open') one.fields.normalFrame = 1;   // on the stash every button is bright at rest; the open lock is the only dark one
    return one;
  });
  D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\' + id + 'hd.json', {
    type: 'ImageWidget', name: 'skorbis-qol-bundle/' + id,
    fields: { rect: { x: -5000, y: 1526, width: 98, height: 98 }, filename: 'PANEL\\SkorbisQol\\Deposit_ButtonBase', visible: false },
    children: lockPlain ? looks('', '', true).concat(lockFramed ? looks('Framed', '_Framed', false) : []) : [],
  });
});

// ---- Remove a Name: the text of the line in Anya's menu, and the window's button with that text (the plugin lays it over the game's "Personalize") ----
// It stands away from the window until then: hidden is not enough, the game shows everything again when it opens the window, also for Charsi and Larzuk.
{
  const text = 'Remove Name';
  addText('SkorbisRemoveName', text);
  D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\RemoveNameButtonhd.json', {
    type: 'ImageWidget', name: 'skorbis-qol-bundle/RemoveNameButton',
    fields: { rect: { x: -6000, y: 1084, width: 478, height: 120 }, visible: false },
    children: [
      { type: 'ButtonWidget', name: 'RemoveNameConfirm',
        fields: { rect: { x: 0, y: 0 }, filename: 'FrontEnd/HD/Final/FrontEnd_ButtonMed', hoveredFrame: 3, textString: text, pointSize: '$MediumLargeFontSize',
          textColor: '$LightButtonTextColor', 'text/style': '$StyleFEButtonText', onClickMessage: 'ImbueItemPanelMessage:Confirm' } },
    ],
  });
  // The controller: the game's button stays (the focus is on it), a picture of it with our words lies on top.
  const words = (name, rect, style, string) => ({ type: 'TextBoxWidget', name: name,
    fields: { rect: rect, text: string, visible: false, style: Object.assign({ alignment: { h: 'center', v: 'center' } }, style) } });
  D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\RemoveNamePadhd.json', {
    type: 'Widget', name: 'skorbis-qol-bundle/RemoveNamePad',
    fields: { rect: { x: -6000, y: 0, width: 1305, height: 1421 }, visible: false },
    children: [
      { type: 'ImageWidget', name: 'PadButton', fields: { rect: { x: 410, y: 989, width: 470, height: 118 }, filename: 'FrontEnd/HD/Final/FrontEnd_ButtonMed', visible: false } },
      words('PadButtonText', { x: 410, y: 989, width: 470, height: 118 },
        { pointSize: '$MediumLargeFontSize', fontColor: '$LightButtonTextColor', dropShadow: '$DefaultDropShadow', spacing: '$MinimumSpacing' }, text),
    ],
  });
}

// ---- Loot Filter Marks: one more tick box in the window of a rule, on the right of "Rule Type" ----
// The game's own check box. No onClickMessage: the plugin looks at the box while the window is open. It is hidden and stands outside the window until the
// plugin puts it into its place, so without the plugin the window is as before. Mouse and controller have the same layout; the D-pad goes right from
// "Hide" to it. A hidden widget never gets the focus: the game goes on to the neighbour of the hidden one in the same direction (D2R 3.4.95032, 0x867400),
// and the box has none on its right - so while it is hidden, "right" on "Hide" does nothing, as before. This window does not show hidden widgets by itself.
{
  const path = 'global\\ui\\layouts\\lootfilterruledetailspanelhd.json';
  const rule = D2RMM.readJson(path);
  const row = rule && findChild(rule, 'ProfileOptStack');
  const hide = row && findChild(row, 'HideBtn');
  if (hide && hide.fields && hide.fields.navigation) {
    if (!findChild(rule, 'SkorbisMarkBox')) {
      hide.fields.navigation.right = { name: 'SkorbisMarkBox' };
      rule.children.push(
        { type: 'ToggleButtonWidget', name: 'SkorbisMarkBox',
          fields: { rect: { x: -6000, y: 149 }, filename: 'PANEL\\Loot_Filter\\LootFilter_Large_List_Btn_Checkbox',
            focusIndicatorFilename: 'Controller/HoverImages/CheckBox_Hover', untoggledFrame: 0, untoggledPressedFrame: 2, untoggledHoveredFrame: 1,
            untoggledDisabledFrame: 3, toggledFrame: 4, toggledPressedFrame: 6, toggledHoveredFrame: 5, visible: false,
            tooltipString: 'Drops that meet this rule get a light pillar\nand a sign on the map. Only for rules that show.',
            tooltipStyle: { fontStyle: { options: { newlineHandling: 'standard' } } }, tooltipIsTopAligned: false,   // below the box: above it stands the rule's name
            navigation: { left: { name: 'HideBtn' }, up: { name: 'RuleNameInput' }, down: { name: 'ItemListTabs' } } } },
        { type: 'TextBoxWidget', name: 'SkorbisMarkText',
          fields: { rect: { x: -6000, y: 149, width: 640, height: 65 }, text: 'Light pillar + map sign', visible: false,
            style: { fontColor: { r: 130, g: 197, b: 255, a: 255 }, pointSize: '$LootFilterMediumFontSize', dropShadow: '$DefaultDropShadow',
              spacing: '$MinimumSpacing', alignment: { h: 'left', v: 'center' } } } });
      D2RMM.writeJson(path, rule);
    }
  } else console.warn('Loot Filter Marks: another mod changed the window of a rule, the tick box is left out.');
}

// ---- signs on the map and in the labels, coloured pictures, effects on runes ----
[48, 64, 96, 128, 192, 256].forEach((size) => copyArt('compass_' + size));   // Waypoint Compass (tools/gen_compass_art.py)
copyArt('signs');   // always: the plugin decides (Options > Extensions > Map Signs, Monster Dots, Label Signs)

// Runes on the ground: a ring of fire (Ko - Gul) and sparkles (El - Lum). Both are effects the game has itself; the plugin offers a
// calmer copy under these names (rune_fx.cpp), the rune models only get a pointer to them. The high runes have the plugin's light pillar (Options > Extensions > Ground Effects).
const RUNES_LOW = ['el', 'eld', 'tir', 'nef', 'eth', 'ith', 'tal', 'ral', 'ort', 'thul', 'amn', 'sol', 'shael', 'dol', 'hel', 'io', 'lum'];
const RUNES_MIDDLE = ['ko', 'fal', 'lem', 'pul', 'um', 'mal', 'ist', 'gul'];
function runeEffect(rune, effect) {   // the game ignores a scale here (tried 0.5 - 1)
  const path = 'hd\\items\\misc\\rune\\' + rune + '_rune.json';
  const model = D2RMM.readJson(path);
  if (model && (model.entities || []).some((e) => e && e.name === 'skorbis_rune_effect')) return;   // an older Skorbis UI Bundle put it there
  if (!model || !model.entities) return console.warn('Rune effects: ' + path + ' not found - left out.');
  model.dependencies.particles.push({ path: effect });
  model.entities.push({
    type: 'Entity', name: 'skorbis_rune_effect', id: 1397442930,
    components: [
      { type: 'VfxDefinitionComponent', name: 'skorbis_rune_effect_vfx', filename: effect, hardKillOnDestroy: false },
      { type: 'TransformDefinitionComponent', name: 'skorbis_rune_effect_transform', position: { x: 0, y: 0, z: 0 }, orientation: { x: 0, y: 0, z: 0, w: 1 }, scale: { x: 1, y: 1, z: 1 }, inheritOnlyPosition: true },
    ],
  });
  D2RMM.writeJson(path, model);
}
function runeEffects() {
  if (config.runeFireRing) RUNES_MIDDLE.forEach((r) => runeEffect(r, 'data/hd/vfx/particles/d2rloader/skorbis-qol-bundle/fire_ring.particles'));
  if (config.runeSparkles) RUNES_LOW.forEach((r) => runeEffect(r, 'data/hd/vfx/particles/d2rloader/skorbis-qol-bundle/sparkles.particles'));
}

// Coloured item pictures (tools/gen_item_pictures.py): the game's own pictures with a colour. Jewels, shards and statues have a picture each, so ours
// takes its place; the three keys share one, so every key gets an own name (picture + the model on the ground, which stays the same).
const ITEM_ART = 'hd\\global\\ui\\items\\misc\\';
const ITEM_KEYS = { pk1: 'sk_key_terror', pk2: 'sk_key_hate', pk3: 'sk_key_destruction' };
function itemPictures(folder, names) {
  names.forEach((n) => ['.sprite', '.lowend.sprite'].forEach((end) => D2RMM.copyFile(ART + 'items\\' + n + end, ITEM_ART + folder + '\\' + n + end, true)));
}
function colouredKeys() {
  const ITEMS = 'hd\\items\\items.json', MODEL = 'hd\\items\\misc\\key\\';
  const items = D2RMM.readJson(ITEMS), model = D2RMM.readJson(MODEL + 'mephisto_key.json');
  const rows = Object.keys(ITEM_KEYS).map((code) => (items || []).find((r) => r && r[code]));
  if (!model || !rows.every((r, i) => r && r[Object.keys(ITEM_KEYS)[i]].asset === 'key/mephisto_key')) return console.warn('Coloured keys: another mod changed the keys - left out.');
  Object.keys(ITEM_KEYS).forEach((code, i) => {
    rows[i][code].asset = 'key/' + ITEM_KEYS[code];
    D2RMM.writeJson(MODEL + ITEM_KEYS[code] + '.json', Object.assign({}, model, { name: ITEM_KEYS[code] }));
  });
  D2RMM.writeJson(ITEMS, items);
  itemPictures('key', Object.keys(ITEM_KEYS).map((code) => ITEM_KEYS[code]));
}
function colouredPictures() {
  if (config.colouredJewels) itemPictures('body_part', ['fire', 'cold', 'lightning', 'poison', 'physical', 'magic'].map((n) => 'fragment_' + n));
  if (config.colouredKeys) colouredKeys();
  if (config.colouredShards) itemPictures('shard', ['mote_of_anguish', 'mote_of_pain', 'mote_of_hatred', 'mote_of_terror', 'mote_of_destruction']);
  if (config.colouredStatues) itemPictures('shard', ['talics_anguish', 'korlics_pain', 'madawcs_ire', 'bulkathos_nightmare', 'worusks_end']);
}

runeEffects();
colouredPictures();

// ---- Waypoint window: as tall as the Skorbis windows (1713 instead of 1507, growing upward, bottom edge unchanged), the rows
// 131 apart instead of 123, so exactly one more row fits under the nine. The expansion layout (5 acts) and the controller layouts
// are based on the original one (4 acts); the controller ones keep their own size, rows and art. Art: tools/gen_waypoint_art.py,
// the side bar piece above the hinge has its own name (waypoint_sidebartop), so no other mod writes the same file.
// Skipped when another mod changed the window already (an older Skorbis UI Bundle built the same window: SkorbisSideBarTopL).
const WAY_ORIG = 'global\\ui\\layouts\\waypointspaneloriginalhd.json';
const WAY_EXP = 'global\\ui\\layouts\\waypointspanelexpansionhd.json';

// true = the window is ours now
function waypointWindow() {
  const L = D2RMM.readJson(WAY_ORIG);
  const buttons = (findChild(L, 'Templates') || {}).children || [];
  const row = buttons.find((c) => c.name === 'UnselectableButtonTemplate');
  if (findChild(L, 'SkorbisSideBarTopL') || L.fields.buttonOffset !== 123 || !row) {
    console.warn('Skorbis QoL Bundle: the Waypoint window was changed by another mod already, skipped.');
    return false;
  }
  const W = 1162, H = 1713;
  L.fields.rect = { x: 236, y: -857, width: W, height: H };
  L.children.forEach((c) => {
    if (c.type === 'ClickCatcherWidget' && c.fields) c.fields.rect = { x: 0, y: 0, width: W, height: H };
  });
  const bg = findChild(L, 'Background');
  if (bg) bg.fields.filename = 'PANEL\\SkorbisQol\\Waypoint_BG';
  const hinge = findChild(L, 'LeftHinge');
  if (hinge && hinge.fields) hinge.fields.rect = { x: -236, y: 836 };
  L.children.splice(hinge ? L.children.indexOf(hinge) + 1 : 2, 0, { type: 'ImageWidget', name: 'SkorbisSideBarTopL',
    fields: { rect: { x: -236, y: 0 }, filename: 'PANEL\\SkorbisQol\\Waypoint_SideBarTop' } });
  L.fields.buttonOffset = 131;
  const art = { UnselectableButtonTemplate: 'Waypoint_Row_Off', SelectableButton: 'Waypoint_Row', CurrentButton: 'Waypoint_Row_Here' };
  buttons.forEach((c) => { if (art[c.name]) c.fields.filename = 'PANEL\\SkorbisQol\\' + art[c.name]; });
  const zone = (row.children || []).find((c) => c.name === 'TerrorZone');   // the rows are 8 higher
  const zr = zone && zone.fields && zone.fields.rect;
  if (zr && typeof zr === 'object' && typeof zr.y === 'number') zr.y += 4;
  const overlay = findChild(L, 'Overlay');
  if (overlay) overlay.fields.filename = 'PANEL\\SkorbisQol\\Waypoint_Overlay';
  D2RMM.writeJson(WAY_ORIG, L);

  const E = D2RMM.readJson(WAY_EXP);   // a new widget only shows when it is listed here too
  if (!findChild(E, 'SkorbisSideBarTopL')) {
    const eh = findChild(E, 'LeftHinge');
    E.children.splice(eh ? E.children.indexOf(eh) + 1 : 3, 0, { type: 'ImageWidget', name: 'SkorbisSideBarTopL' });
  }
  D2RMM.writeJson(WAY_EXP, E);
  ['waypoint_bg', 'waypoint_overlay', 'waypoint_row', 'waypoint_row_off', 'waypoint_row_here', 'waypoint_sidebartop'].forEach(copyArt);
  return true;
}

const tallWaypoints = config.waypointWindow ? waypointWindow() : false;

// ---- Secret Cow Level Waypoint ----
// levels.txt: waypoint number 39 for the Secret Cow Level, the first one the game does not use (0 to 38; it keeps 112 per difficulty). Only a free number on an
// area without one: another mod's waypoint stays as it is. With the option off no table and no file is touched.
// WarpDist: how far from the ways in of an area monsters keep away when it is filled (2025 = 45 x 45 steps, 1024 = 32 x 32).
// true = the Secret Cow Level has our number in both tables
function cowNumber() {
  const NUMBER = '39';
  let all = true;
  ['global\\excel\\levels.txt', 'global\\excel\\base\\levels.txt'].forEach((path) => {
    const data = D2RMM.readTsv(path);
    const key = (name) => data.headers.find((h) => String(h).trim() === name);
    const idKey = key('Id'), wayKey = key('Waypoint'), distKey = key('WarpDist');
    const farm = idKey && wayKey ? data.rows.find((row) => cell(row, idKey) === '39') : null;
    if (!farm || cell(farm, wayKey) !== '255' || data.rows.some((row) => cell(row, wayKey) === NUMBER)) {
      console.warn('Secret Cow Level Waypoint: ' + path + ' was changed by another mod already or number 39 is taken, left as it is.');
      all = false;
      return;
    }
    farm[wayKey] = NUMBER;
    if (distKey && cell(farm, distKey) === '2025') farm[distKey] = '1024';
    D2RMM.writeTsv(path, data);
  });
  return all;
}
function cell(row, key) { return String(row[key] === undefined || row[key] === null ? '' : row[key]).trim(); }

// lvlprest.txt, the camp of the Cow King ("Act 1 - Bivouac", used in the Secret Cow Level only): Scan = the game looks through the map file of the camp for a
// waypoint and lets portals come out there. The game's own file has none, the plugin adds ours; with a map file of another mod that has one, Scan finds it.
function cowScan() {
  ['global\\excel\\lvlprest.txt', 'global\\excel\\base\\lvlprest.txt'].forEach((path) => {
    const data = D2RMM.readTsv(path);
    const key = (name) => data.headers.find((h) => String(h).trim() === name);
    const nameKey = key('Name'), scanKey = key('Scan');
    const camp = nameKey && scanKey ? data.rows.find((row) => cell(row, nameKey) === 'Act 1 - Bivouac') : null;
    if (!camp) { console.warn('Secret Cow Level Waypoint: ' + path + ' has no row "Act 1 - Bivouac", left as it is.'); return; }
    if (cell(camp, scanKey) === '1') return;
    camp[scanKey] = '1';
    D2RMM.writeTsv(path, data);
  });
}

// The stone plate under the waypoint: one more model in the scenery of the camp, a plate the game has in Act IV. 2 units = 1 step of the map, so this is
// the place where the plugin puts the waypoint (42 / 4 of the camp, before its gate). Only the look: the plate does nothing by itself.
function cowPlate() {
  const path = 'hd\\env\\preset\\act1\\outdoors\\bivouac.json';
  const MODEL = 'data/hd/env/model/act4/mesa/act4_mesa_props/warp_pad01.model', NAME = 'skorbis_cow_waypoint_plate';
  let camp = null;
  try { camp = D2RMM.readJson(path); } catch (e) { camp = null; }
  if (!camp || !Array.isArray(camp.entities)) { console.warn('Secret Cow Level Waypoint: no stone plate, ' + path + ' could not be read.'); return; }
  const parts = (entity) => (entity && entity.components) || [];
  if (camp.entities.some((entity) => parts(entity).some((c) => c && c.filename === MODEL))) return;   // another mod has put one there
  let id = 390039039;
  while (camp.entities.some((entity) => entity && entity.id === id)) id += 1;
  camp.entities.push({
    type: 'Entity', name: NAME, id: id,
    components: [
      { type: 'TransformDefinitionComponent', name: NAME + '_TransformDefinitionComponent', position: { x: 85, y: -0.5, z: 9.4 },
        orientation: { x: 0, y: 0, z: 0, w: 1 }, scale: { x: 1, y: 1, z: 1 }, inheritOnlyPosition: false },
      { type: 'ModelDefinitionComponent', name: NAME + '_ModelDefinitionComponent', filename: MODEL, visibleLayers: 1, lightMask: 19, shadowMask: 3,
        ghostShadows: false, floorModel: true, terrainBlendEnableYUpBlend: false, terrainBlendMode: 1 },
    ],
  });
  const models = camp.dependencies && camp.dependencies.models;
  if (Array.isArray(models) && !models.some((m) => m && m.path === MODEL)) models.push({ path: MODEL });
  D2RMM.writeJson(path, camp);
}
if (config.cowWaypoint && cowNumber()) { cowScan(); cowPlate(); }

// The row under the nine of Act I: a layout of its own, because the game's list ends at nine. It looks like the other rows (the same pictures and
// text) and stands away from the window until the plugin puts it into its place. The file is always there, without buttons when there is no room for it.
const COW_ROW = 'skorbis-qol-bundle\\CowWaypointRowhd.json';
{
  const row = (name, sprite, color, text) => ({ type: 'ButtonWidget', name: name,
    fields: { rect: { x: 0, y: 0 }, filename: 'PANEL\\SkorbisQol\\' + sprite, normalFrame: 0, pressedFrame: name.startsWith('CowRowOn') ? 1 : 0, textString: text || 'The Secret Cow Level',
      pointSize: '$MediumPanelFontSize', textColor: color, 'text/rect': { x: 210 },
      forceTextLeftAlignment: true,   // a button centres its text whatever its text/style says; the game's code moves its own rows to the left
      visible: false } });
  const shown = config.cowWaypoint && tallWaypoints;
  if (config.cowWaypoint && !shown) console.warn('Secret Cow Level Waypoint: the row needs the option "Waypoint window". The waypoint itself works without it.');
  D2RMM.writeJson('global\\ui\\layouts\\' + COW_ROW, {
    type: 'Widget', name: 'skorbis-qol-bundle/CowWaypointRow',
    fields: { rect: { x: -5000, y: 1443, width: 858, height: 137 }, visible: false },
    children: shown ? [
      row('CowRowOff', 'Waypoint_Row_Off', { r: 105, g: 105, b: 105, a: 255 }),
      row('CowRowOn', 'Waypoint_Row', '$FontColorGoldYellow'),
      row('CowRowHere', 'Waypoint_Row_Here', '$FontColorBlue'),
      // the other name (a setting of the plugin): what the game says in orange when terror strikes the level
      row('CowRowOffJoke', 'Waypoint_Row_Off', { r: 105, g: 105, b: 105, a: 255 }, 'A Non-existent Level'),
      row('CowRowOnJoke', 'Waypoint_Row', '$FontColorOrange', 'A Non-existent Level'),
      row('CowRowHereJoke', 'Waypoint_Row_Here', '$FontColorBlue', 'A Non-existent Level'),
    ] : [],
  });
}

// ---- button of the Armory ---- the same two layouts, with armoryWindow (packages of the art: tools/gen_armory_art.py --buttons)
// Five pictures: closed, pressed, off, open under the mouse, and closed but bright = at rest on the stash, where every button is bright. In the inventory
// it is dark at rest like the others there.
function armoryButton() {
  copyArt('armory_button');
  const framed = hasArt('armory_button_framed');
  if (!framed) console.warn('Armory: the smaller picture of its button is not in this mod, the normal one stands in the frame.');
  [['ArmoryStash', 4], ['ArmoryInv', 0]].forEach(([id, rest]) => {
    const buttons = [button(id + 'Plain', 'Armory_Button', 'Armory', true)].concat(framed ? [button(id + 'Framed', 'Armory_Button_Framed', 'Armory', false)] : []);
    buttons.forEach((one) => { one.fields.normalFrame = rest; });
    D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\' + id + 'hd.json', {
      type: 'ImageWidget', name: 'skorbis-qol-bundle/' + id,
      fields: { rect: { x: -5000, y: 1488, width: 98, height: 98 }, filename: 'PANEL\\SkorbisQol\\Deposit_ButtonBase', visible: false },
      children: buttons,
    });
  });
}

// The game colours the picture of most uniques and sets when it draws an item. The worn gear in the Armory gets the same colour from the game's own numbers
// (SpriteColoringHelper in globaldatahd.json, read here): for each place one hidden picture widget for each colour that fits there. The next line is made by
// tools/gen_armory_colours.py: place -> colour:InvTrans of the base, or :the picture when the game has numbers for that one.
const ARMORY_COLOURS = {"1": "blac:2 blac:8 blac:armor/helmet/coif_of_glory blac:armor/helmet/crown bwht:armor/pelt/wolf_head cblu:armor/helmet/great_helm cgrn:armor/helmet/cap_hat cgrn:armor/helmet/wormskull dblu:8 dblu:armor/helmet/crown dgld:8 dgld:armor/helmet/crown dgld:armor/pelt/falcon_mask dgld:armor/helmet/wormskull dgrn:2 dgry:armor/helmet/great_helm dgry:armor/helmet/wormskull dpur:2 dred:2 dred:armor/helmet/coif_of_glory lblu:2 lgld:8 lgld:armor/helmet/great_helm lgry:armor/helmet/avenger_guard lgry:armor/helmet/bone_helm lgry:armor/helmet/crown lgry:armor/helmet/great_helm lpur:8 lyel:8 oran:8 oran:armor/pelt/antlers whit:2 whit:armor/helmet/great_helm", "3": "blac:8 blac:armor/armor/leather_armor blac:armor/armor/light_plate blac:armor/armor/quilted_armor cblu:armor/armor/light_plate cgrn:armor/armor/field_plate cgrn:armor/armor/scale_mail cgrn:armor/armor/victors_silk cred:armor/armor/hard_leather_armor dblu:armor/armor/leather_armor dblu:armor/armor/splint_mail dblu:armor/armor/victors_silk dgld:8 dgrn:armor/armor/chain_mail dgrn:armor/armor/ring_mail dgry:armor/armor/field_plate dgry:armor/armor/full_plate_mail dgry:armor/armor/ironpelt dgry:armor/armor/scale_mail dpur:armor/armor/gothic_plate dred:armor/armor/hard_leather_armor dred:armor/armor/leather_armor dred:armor/armor/splint_mail dyel:armor/armor/breast_plate dyel:armor/armor/full_plate_mail lblu:armor/armor/quilted_armor lgld:armor/armor/breast_plate lgld:armor/armor/full_plate_mail lgld:armor/armor/quilted_armor lgld:armor/armor/splint_mail lgrn:armor/armor/studded_leather lgry:8 lgry:armor/armor/quilted_armor lgry:armor/armor/ring_mail lgry:armor/armor/studded_leather lgry:armor/armor/victors_silk lred:armor/armor/hard_leather_armor lred:armor/armor/splint_mail lyel:armor/armor/chain_mail oran:armor/armor/breast_plate oran:armor/armor/full_plate_mail whit:armor/armor/field_plate whit:armor/armor/gothic_plate", "4": "blac:2 blac:8 blac:weapon/staff/skullcollector bwht:2 bwht:weapon/knife/warshrike cblu:2 cblu:8 cblu:weapon/scepter/scepter cgrn:2 cgrn:8 cgrn:weapon/bow/pus_spiter cred:2 cred:8 dblu:2 dblu:8 dgld:2 dgld:8 dgld:weapon/staff/skullcollector dgrn:2 dgrn:8 dgry:2 dgry:weapon/h2h/natalyas_mark dpur:2 dpur:8 dred:2 dred:8 dred:armor/shield/pelta_lunata dred:weapon/scepter/scepter dyel:8 lblu:2 lblu:8 lblu:weapon/bow/whichwild_string lgld:2 lgld:8 lgrn:8 lgrn:armor/shield/bverrit_keep lgry:2 lgry:5 lgry:8 lpur:2 lpur:8 lpur:weapon/scepter/scepter lred:2 lred:5 lred:8 lred:armor/shield/bverrit_keep lyel:2 lyel:8 lyel:weapon/spear/soulfeast_tine oran:2 whit:2 whit:8 whit:armor/shield/bverrit_keep", "5": "blac:2 blac:8 blac:weapon/staff/skullcollector bwht:2 bwht:weapon/knife/warshrike cblu:2 cblu:8 cblu:weapon/scepter/scepter cgrn:2 cgrn:8 cgrn:weapon/bow/pus_spiter cred:2 cred:8 dblu:2 dblu:8 dgld:2 dgld:8 dgld:weapon/staff/skullcollector dgrn:2 dgrn:8 dgry:2 dgry:weapon/h2h/natalyas_mark dpur:2 dpur:8 dred:2 dred:8 dred:armor/shield/pelta_lunata dred:weapon/scepter/scepter dyel:8 lblu:2 lblu:8 lblu:weapon/bow/whichwild_string lgld:2 lgld:8 lgrn:8 lgrn:armor/shield/bverrit_keep lgry:2 lgry:5 lgry:8 lpur:2 lpur:8 lpur:weapon/scepter/scepter lred:2 lred:5 lred:8 lred:armor/shield/bverrit_keep lyel:2 lyel:8 lyel:weapon/spear/soulfeast_tine oran:2 whit:2 whit:8 whit:armor/shield/bverrit_keep", "8": "blac:8 blac:armor/belt/light_belt blac:armor/belt/sash_l cgrn:armor/belt/sash_l dgld:armor/belt/heavy_belt dpur:8 dred:8 dred:armor/belt/light_belt dyel:8 dyel:armor/belt/heavy_belt lblu:8 lblu:armor/belt/heavy_belt lgld:8 lgld:armor/belt/light_belt lgry:8 lgry:armor/belt/heavy_belt lred:armor/belt/sash_l lyel:8 lyel:armor/belt/heavy_belt whit:8 whit:armor/belt/light_belt", "9": "blac:8 cred:armor/boot/leather_boots dblu:armor/boot/heavy_boots dgld:armor/boot/leather_boots dgrn:8 dgry:8 dred:8 lblu:armor/boot/leather_boots lgld:8 lgrn:8 lgry:8 lpur:armor/boot/heavy_boots oran:8 whit:8", "10": "cblu:8 dred:8 dred:armor/glove/gaunlets_h dred:armor/glove/heavy_gloves dyel:8 lblu:8 lgld:armor/glove/gaunlets_h lgld:armor/glove/light_gauntlets lgry:armor/glove/gaunlets_h lgry:armor/glove/heavy_gloves lgry:armor/glove/light_gauntlets lpur:armor/glove/heavy_gloves lred:8 oran:armor/glove/heavy_gloves whit:armor/glove/gaunlets_h whit:armor/glove/light_gauntlets"};
function armoryColours() {
  const out = {};
  let f = null;
  try { f = (findChild(D2RMM.readJson('global\\ui\\layouts\\globaldatahd.json'), 'SpriteColoringHelper') || {}).fields; } catch (e) { /* said below */ }
  if (!f || !Array.isArray(f.colorRange) || !Array.isArray(f.colorTransform)) {
    console.warn('Armory: the colours of the game were not found, the pictures of uniques and sets stay without them.');
    return out;
  }
  const same = (path, picture) => String(path) === 'data/hd/global/ui/items/' + picture;
  Object.keys(ARMORY_COLOURS).forEach((place) => {
    out[place] = [];
    ARMORY_COLOURS[place].split(' ').forEach((one) => {
      const [code, part] = one.split(':'), number = !isNaN(part);
      const range = number ? [null, f.colorRange[Number(part)]] : (f.colorRangeOverride || []).find((o) => same(o[0], part));
      const other = (f.colorTransformOverride || []).find((o) => same(o[0], part) && o[1] === code);
      const change = other ? other[2] : f.colorTransform.find((t) => String(t.comment || '').trim().split(' ').pop() === code);
      if (!range || !range[1] || !change) { console.warn('Armory: no colour ' + code + ' for ' + part + ', these pictures stay without it.'); return; }
      out[place].push({ name: code + (number ? part : '_' + part.split('/').pop()),
        fields: { useAdvancedColoring: true, recolorRange: range[1], hsvTransform: change.hsvTransform, tint: change.tintTransform } });   // a picture widget calls the helper's tintTransform "tint"
    });
  });
  return out;
}

// ---- Armory window (the plugin opens it; with its setting [armory] enabled off nothing does) ----
// Our own panel in the look of the Skorbis stash, 1750 x 1713 on the left. ALL places, sizes and colours are here: the plugin (armory_look.cpp) finds
// the parts by name and only fills, shows and hides them; it reads a place from here when it needs one. Counts = armory_view.h, armory_look.cpp.
// tools/draw_armory.py makes a picture of this layout and that code without the game.
// The panel shows every part when it opens, whatever the layout says, and a hidden part still takes the clicks of what is under it. So all that is not
// always there waits far away: each page is one box, the question is one box, and the plugin moves them.
function armoryWindow() {
  const NAME = 'skorbis-qol-bundle/ArmoryPanel', P = 'PANEL\\SkorbisQol\\';
  const W = 1750, H = 1713, BUILDS = 5, PAGES = 5, LETTERS = 100, FAR = -6000;
  const L = 102, R = 1638;                                                  // everything on the stone lies between these two
  const rgb = (r, g, b) => ({ r: r, g: g, b: b, a: 255 });
  const COLOURS = { w: '$FontColorWhite', g: '$FontColorGoldYellow', d: rgb(125, 125, 125), k: rgb(80, 80, 80), l: rgb(200, 200, 200), r: '$FontColorRed', x: rgb(150, 80, 80),
    n: '$FontColorGreen', b: '$FontColorBlue', y: '$FontColorYellow', o: '$FontColorOrange', p: rgb(174, 90, 255), t: rgb(130, 197, 255) };
  const BOXF = [12, 11, 10], BOXE = [150, 132, 86], FILL = [16, 15, 14], EDGE = [92, 82, 64], FILL_ON = [66, 50, 26], EDGE_ON = [214, 190, 120];
  let c;                                                                    // the box the next parts go into
  const add = (type, name, x, y, w, h, fields) => c.push({ type: type, name: name, fields: Object.assign({ rect: { x: x, y: y, width: w, height: h } }, fields) });
  const img = (name, x, y, w, h, file) => add('ImageWidget', name, x, y, w, h, { filename: file.includes('\\') ? file : P + file });
  const rect = (name, x, y, w, h, [r, g, b], a) => add('RectangleWidget', name, x, y, w, h, { color: [r / 255, g / 255, b / 255, a === undefined ? 1 : a] });
  const area = (name, x, y, w, h) => add('Widget', name, x, y, w, h, {});   // nothing to see: a place the plugin asks for (mouse, pictures)
  // over the place of an item: the game's own tooltip, the plugin gives it the text of the item (armory_tips.cpp). '' = no tooltip
  const hover = (name, x, y, w, h) => add('FocusableWidget', name + 'H', x, y, w, h, { tooltipString: '', tooltipStyle: '$TooltipStyle' });
  const plain = (size, color, align) => ({ pointSize: size, fontColor: color, fontFace: 'Exocet', alignment: { h: align, v: 'center' }, dropShadow: '$DefaultDropShadow', options: { lineWrap: false } });
  // one text box for each colour the text can have: name_w, name_g ...
  const text = (name, x, y, w, h, size, colours, align, wrap, t) => colours.split('').forEach((k) => add('TextBoxWidget', name + '_' + k, x, y, w, h, Object.assign({
    style: Object.assign(plain(size, COLOURS[k], align || 'left'), { options: { lineWrap: !!wrap } }) }, t ? { text: t } : {})));
  // a name that may be long: name + 'M' = the same line in smaller letters, name + 'S' = two lines of small ones, for the names that do not fit (SayLong in armory_look.cpp)
  const long = (name, i, x, y, w, h, [middle, small], colours, align, X, W) => {
    text(name + 'M' + i, x, y, w, h, middle, colours, align);
    const from = c.length;
    text(name + 'S' + i, X === undefined ? x : X, y, W, h, small, colours, align, true);
    c.slice(from).forEach((one) => { one.fields.style.spacing = { leading: 0.8 }; });
  };
  // frames are 3 units: thinner ones lose a side on some screens
  const framed = (name, x, y, w, h, fill, edge, a) => { rect(name + 'E', x, y, w, h, edge); rect(name + 'F', x + 3, y + 3, w - 6, h - 6, fill, a); };
  const box = (name, x, y, w, h) => framed(name, x, y, w, h, BOXF, BOXE);
  // a small button of our own that can be on: the lit one waits in a box of its own over the plain one
  const inside = (name, x, y, w, h, fn) => { const out = c; c = []; fn(); const kids = c; c = out; c.push({ type: 'Widget', name: name, fields: { rect: { x: x, y: y, width: w, height: h } }, children: kids }); };
  const toggle = (name, x, y, w, h) => { framed(name + 'p', x, y, w, h, FILL, EDGE); inside(name + 'o', x, y, w, h, () => framed(name + 'l', 0, 0, w, h, FILL_ON, EDGE_ON)); area(name + 'a', x, y, w, h); };
  const button = (name, x, y, file, t, size) => add('ButtonWidget', name, x, y, file === SMALL ? 279 : 531, file === SMALL ? 79 : 102, { filename: file, normalFrame: 0, pressedFrame: 1, disabledFrame: 2, hoveredFrame: 3,
    textString: t, pointSize: size, textColor: '$FontColorWhite' });
  const SMALL = 'PANEL\\Party\\InviteButton', BIG = 'PANEL\\Modals\\ModalButton';
  const page = (i, fn) => inside('SkaPg' + i, FAR, 0, W, H, fn);

  // ---- the frame of the window ----
  const all = c = [
    { type: 'ClickCatcherWidget', name: 'SkaCatchL', fields: { rect: { x: -236, y: 0, width: 740, height: 2160 } } },
    { type: 'ImageWidget', name: 'SkaBorder', fields: { rect: { x: -236, y: 0 }, filename: '$LeftSideSprite' } },
    { type: 'ClickCatcherWidget', name: 'SkaCatch', fields: { rect: { x: 0, y: 0, width: W, height: H } } },
  ];
  img('SkaBg', 0, 0, W, H, 'armory_bg');
  c.push({ type: 'ImageWidget', name: 'SkaHinge', fields: { rect: { x: -236, y: 836 }, filename: '$LeftHingeSprite' } });
  img('SkaSide', -236, 0, 243, 330, 'armory_side');
  c.push({ type: 'TextBoxWidget', name: 'SkaTitle', fields: { rect: { x: 95, y: 64, width: 1560, height: 71 }, style: '$StyleTitleBlock', text: 'Armory' } });
  c.push({ type: 'ButtonWidget', name: 'SkaClose', fields: { rect: { x: W - 87, y: 9 }, filename: 'PANEL\\closebtn_4x', hoveredFrame: 3, tooltipString: '@d2r:strClose',
    sound: 'cursor_close_window_hd', onClickMessage: 'PanelManager:ClosePanel:' + NAME } });
  for (let i = 0; i < BUILDS; i++) {
    const x = 95 + i * 312;
    img('SkaTabOff' + i, x, 156, 312, 73, 'armory_tab'); img('SkaTabOn' + i, x, 156, 312, 73, 'armory_tab_on');
    text('SkaTabT' + i, x, 156, 312, 66, 26, 'gdr', 'center'); area('SkaTab' + i, x, 156, 312, 66);
  }
  for (let i = 0; i < LETTERS; i++) img('SkaK' + i, FAR, 0, 40, 48, 'al26_41');
  [['SkaPrev', 553, 'Stash_LeftArrow'], ['SkaNext', 1138, 'Stash_RightArrow']].forEach(([name, x, file]) => add('ButtonWidget', name, x, 1430, 64, 64,
    { filename: 'PANEL\\Stash\\' + file, normalFrame: 0, pressedFrame: 2, hoveredFrame: 1, disabledFrame: 3 }));
  text('SkaPage', 640, 1430, 470, 62, 28, 'g', 'center'); area('SkaPageA', 617, 1404, 521, 90); area('SkaPageW', 553, 1400, 649, 94); img('SkaPageUp', 641, 1407, 465, 25, 'armory_page_up');   // A: the list opens there. W: with the arrows, the wheel turns the pages there
  text('SkaNote', 566, 1548, 620, 74, 20, 'wdrl', 'center', true); text('SkaNoteA', 560, 1546, 630, 36, 18, 'r', 'center'); text('SkaNoteB', 560, 1582, 630, 36, 18, 'gd', 'center');
  area('SkaNoteBox', 560, 1540, 630, 92);
  button('SkaSave', 112, 1312, SMALL, 'Save', 24); button('SkaRename', 408, 1312, SMALL, 'Rename', 24); button('SkaDelete', 704, 1312, SMALL, 'Delete', 24);
  button('SkaWear', 1100, 1300, BIG, 'Equip', 28);
  // a dark layer over each while it can not be used (the letters of a button have one colour only)
  [['Save', 112, 1312, 279, 79], ['Rename', 408, 1312, 279, 79], ['Delete', 704, 1312, 279, 79], ['Wear', 1100, 1300, 531, 102]].forEach(([n, x, y, w, h]) => rect('Ska' + n + 'N', x, y, w, h, [0, 0, 0], 110 / 255));
  // Vault, stash, Armory: the plugin puts them where they stand on the stash (window_row.h). This window's own one is open, the others wait as there
  [['SkaWayV', 'window_vault', 4], ['SkaWayC', 'window_chest', 4], ['SkaWayA', 'window_armory', 1]].forEach(([name, file, rest]) => {
    copyArt(file);
    c.push({ type: 'ButtonWidget', name: name, fields: { rect: { x: FAR, y: 1488, width: 98, height: 98 }, filename: P + file, normalFrame: rest, pressedFrame: 1, disabledFrame: 2, hoveredFrame: 3,
      tooltipString: '', sound: 'cursor_menu_select_hd' } });
  });
  // pieces are missing: the red sign of D2RLoader's own Play button, its picture comes from the loader
  img('SkaWarn', 1450, 1317, 64, 64, 'FrontEnd\\HD\\Final\\FrontEnd_Character_Environment_Warning');

  // ---- page 1: gear ----
  const SLOTS = { 1: [493, 262, 215, 213], 2: [729, 427, 120, 120], 3: [493, 502, 215, 314], 4: [117, 307, 217, 412], 5: [870, 307, 217, 412], 6: [355, 841, 118, 118],
    7: [729, 841, 120, 118], 8: [493, 841, 215, 118], 9: [870, 744, 217, 215], 10: [117, 744, 217, 215] };   // by the game's body location
  // the game's own shapes of the empty places, where its inventory has them (playerinventoryoriginallayouthd.json of the UI Bundle)
  const SHAPES = { 1: [502, 269, 196, 196, 'HeadArmor'], 2: [738, 437, 98, 98, 'Amulet'], 3: [502, 512, 196, 294, 'ChestArmor'], 4: [128, 316, 196, 392, 'Weapon'], 5: [880, 316, 196, 392, 'Weapon'],
    6: [364, 854, 98, 98, 'Ring'], 7: [738, 854, 98, 98, 'Ring'], 8: [503, 853, 196, 98, 'Belt'], 9: [879, 756, 196, 196, 'Boots'], 10: [127, 756, 196, 196, 'Glove'] };
  const tones = armoryColours();
  // the piece of the inventory window with the worn gear; id = the letters in front of the names
  const doll = (id) => {
    img(id + 'Doll', 101, 246, 1000, 724, 'armory_doll');
    Object.keys(SHAPES).forEach((k) => { const [x, y, w, h, file] = SHAPES[k]; img(id + 'Emp' + k, x, y, w, h, 'PANEL\\Inventory\\Inventory_Paperdoll_' + file); });
    // the weapons of the game's mercenaries: 0 bow, 1 spears, 2 swords, 3 shield, 4 great swords
    if (id === 'Skm') [4, 5].forEach((k) => [0, 1, 2, 3, 4].forEach((f) => c.push({ type: 'ImageWidget', name: 'SkmEw' + k + f, fields: {
      rect: { x: SHAPES[k][0], y: SHAPES[k][1], width: 196, height: 392 }, filename: 'PANEL\\Hireling\\HireablePanel\\Hireables_Paperdoll', frame: f } })));
    Object.keys(SLOTS).forEach((k) => {
      const [x, Y, w, h] = SLOTS[k];
      if (id === 'Ska') rect('SkaNew' + k, x + 6, Y + 6, w - 12, h - 12, [40, 80, 190], 60 / 255);
      img(id + 'Pic' + k, FAR, 0, 98, 98, 'al26_41');
      (tones[k] || []).forEach((t) => { img(id + 'Co' + k + '_' + t.name, FAR, 0, 98, 98, 'al26_41'); Object.assign(c[c.length - 1].fields, t.fields); });   // the same, in the game's colour
      text(id + 'Word' + k, x + 6, Y, w - 12, h, 18, 'l', 'center', true);
      if (![2, 6, 7].includes(+k)) {                                          // an ethereal piece: the ground of its place over it (gen_armory_art.py), and the blue of "goes on" again
        img(id + 'Eth' + k, x, Y, w, h, 'armory_eth' + k);
        if (id === 'Ska') rect('SkaEtb' + k, x + 6, Y + 6, w - 12, h - 12, [40, 80, 190], 0.13);
      }
      if ([1, 3, 4, 5].includes(+k)) for (let i = 0; i < 6; i++) { img(id + 'So' + k + '_' + i, FAR, 0, 98, 98, 'armory_socket'); img(id + 'Ge' + k + '_' + i, FAR, 0, 98, 98, 'al26_41'); }   // its sockets, and what is in them
      if (id === 'Ska') { rect('SkaOff' + k, x + 6, Y + 6, w - 12, h - 12, [77, 21, 22], 0.67); text('SkaLost' + k, x - 20, Y + Math.round(h / 2) - 20, w + 40, 40, 22, 'r', 'center'); }
      area(id + 'Cell' + k, x, Y, w, h); hover(id + 'Cell' + k, x, Y, w, h);
    });
  };
  page(0, () => {
    doll('Ska');
    [117, 870].forEach((x, side) => [0, 1].forEach((k) => { const n = 'SkaSet' + (side * 2 + k); toggle(n, x + k * 108, 256, 108, 46); text('SkaSetT' + (side * 2 + k), x + k * 108, 256, 108, 46, 24, 'wd', 'center'); }));
    const x = 1118, y = 247, X = x + 24, WI = 472;
    box('SkaSideB', x, y, 520, 722);
    text('SkaBoxT', x, y + 8, 520, 52, 27, 'g', 'center'); img('SkaRule0', x + 30, y + 62, 460, 2, 'armory_rule460');
    [0, 1].forEach((i) => { text('SkaCnt' + i, X, y + 80 + i * 44, 50, 44, 26, 'wdr', 'right'); text('SkaCntT' + i, X + 68, y + 80 + i * 44, 400, 44, 24, 'wdr'); });
    text('SkaOld', X, y + 172, WI, 76, 22, 'l', 'left', true); img('SkaRule1', x + 30, y + 264, 460, 2, 'armory_rule460');
    img('SkaCoin', X - 6, y + 290, 98, 98, 'ITEMS\\misc\\quest\\token_of_absolution'); text('SkaCoinA', X + 110, y + 286, 360, 44, 24, 'w'); text('SkaCoinB', X + 110, y + 330, 366, 44, 22, 'g');
    text('SkaCostA', X, y + 282, WI, 44, 24, 'wr'); text('SkaCostB', X, y + 326, WI, 44, 24, 'l'); img('SkaRule2', x + 30, y + 548, 460, 2, 'armory_rule460');
    text('SkaLvlA', X, y + 566, WI, 40, 22, 'd'); text('SkaLvlB', X, y + 606, WI, 40, 22, 'd'); text('SkaBlue', X, y + 658, WI + 10, 40, 19, 't');
    img('SkaRule3', x + 30, y + 424, 460, 2, 'armory_rule460'); text('SkaChmA', X, y + 440, WI, 44, 24, 'wd'); text('SkaChmB', X, y + 484, WI + 10, 44, 20, 'lr');
    for (let i = 0; i < 6; i++) text('SkaKeep' + i, X, y + 90 + i * 76, WI, 76, 24, i === 0 ? 'w' : 'l', 'left', true);
    const top = 987, row = 46, mid = (L + R) / 2;
    box('SkaListB', L, top, R - L, 296); rect('SkaListMid', mid - 1, top + 14, 3, 6 * row - 8, EDGE);
    text('SkaListNote', L + 200, top, R - L - 400, 296, 24, 'd', 'center', true);
    for (let i = 0; i < 12; i++) {
      const rx = i < 6 ? L + 18 : mid + 18, ry = top + 10 + (i % 6) * row, k = i < 6 ? 150 : 240, rw = (R - L) / 2 - 36;
      text('SkaRowA' + i, rx, ry, k - 8, row, 22, 'd'); text('SkaRowB' + i, rx + k, ry, rw - k, row, 23, 'gwbynodxk'); long('SkaRowB', i, rx + k, ry, rw - k, row, [20, 17], 'gwbynodx', 'left', undefined, rw - k - 192); text('SkaRowC' + i, rx + rw - 172, ry, 172, row, 21, 'dtr', 'right');
      area('SkaRow' + i, rx, ry, rw, row); hover('SkaRow' + i, rx, ry, rw, row);
    }
  });

  // ---- page 2: mercenaries, only to look at ----
  page(1, () => {
    const MERCS = 5, cw = 302, fy = 987;                                    // the gear where it is on page 1, the row of portraits below it, where that page has its list
    for (let i = 0; i < MERCS; i++) {
      const x = L + i * (cw + 6);
      inside('SkmOff' + i, x, fy, cw, 132, () => framed('SkmOff' + i + 'b', 0, 0, cw, 132, FILL, EDGE)); inside('SkmOn' + i, x, fy, cw, 132, () => framed('SkmOn' + i + 'b', 0, 0, cw, 132, FILL_ON, EDGE_ON));
      img('SkmFace' + i, x + 12, fy + 12, 108, 108, 'al26_41');                   // the game's own portraits, put in by the plugin
      text('SkmName' + i, x + 130, fy + 21, cw - 138, 40, 23, 'gw'); text('SkmType' + i, x + 126, fy + 59, cw - 128, 60, 17, 'dl', 'left', true);
      area('SkmMer' + i, x, fy, cw, 132);
    }
    doll('Skm');
    const COVERS = { 2: [609, 164, 764, 330], 6: [245, 583, 389, 721], 7: [609, 583, 757, 721], 8: [389, 583, 609, 721], 9: [757, 478, 997, 721], 10: [3, 478, 245, 721], 4: [3, 3, 262, 64], 5: [750, 3, 997, 64] };   // on the doll, = gen_armory_art.py
    // plain stone: a mercenary does not have this place. 4 and 5 always: he has one weapon set, so no buttons above his weapons
    Object.keys(COVERS).forEach((k) => { const [x0, y0, x1, y1] = COVERS[k]; img((k === '4' || k === '5' ? 'SkmBar' : 'SkmNo') + k, 101 + x0, 246 + y0, x1 - x0, y1 - y0, 'armory_no' + k); });
    const x = 1118, y = 247;
    box('SkmSideB', x, y, 520, 722);
    text('SkmTitle', x, y + 8, 520, 52, 27, 'g', 'center'); text('SkmSub', x, y + 56, 520, 40, 22, 'l', 'center'); img('SkmRule0', x + 30, y + 106, 460, 2, 'armory_rule460');
    text('SkmSay', x + 40, y + 130, 440, 300, 24, 'l', 'center', true);
    for (let i = 0; i < 10; i++) {
      text('SkmRowA' + i, x + 24, y + 120 + i * 46, 184, 46, 22, 'd'); text('SkmRowB' + i, x + 216, y + 120 + i * 46, 296, 46, 22, 'gwbynodk'); long('SkmRowB', i, x + 216, y + 120 + i * 46, 296, 46, [20, 17], 'gwbynod', 'left', undefined, 296); area('SkmRow' + i, x + 24, y + 120 + i * 46, 472, 46); hover('SkmRow' + i, x + 24, y + 120 + i * 46, 472, 46);
    }
    img('SkmRule1', x + 30, y + 596, 460, 2, 'armory_rule460'); text('SkmOnly', x + 24, y + 606, 472, 104, 22, 'd', 'center', true);
  });

  // ---- page 3: the character inventory and the Charm Inventory as saved. The plugin (armory_charm_look.cpp) puts lines, pictures and shades where they belong ----
  page(2, () => {
    const G = [[L + 3, 740, 444], [R - 743, 740, 888]], many = (pool, n, colour, a) => { for (let i = 0; i < n; i++) rect(pool + i, FAR, 0, 71, 71, colour, a); };   // counts = CHARMS
    G.forEach(([x, w, h], g) => {
      text('SkaGrT' + g, x, 247, 460, 42, 26, 'gd'); text('SkaGrN' + g, x + 470, 247, 270, 42, 21, 'd', 'right'); area('SkaGrid' + g, x, 295, w, h);
      rect('SkaGrE' + g, FAR, 0, 740, h, [120, 98, 60]); rect('SkaGrF' + g, FAR, 0, 740, h, [6, 6, 7]);
      for (let i = 0; i < 15; i++) { rect('SkaGrV' + (g * 16 + i), FAR, 0, 3, h, [74, 60, 40]); rect('SkaGrH' + (g * 16 + i), FAR, 0, 740, 3, [74, 60, 40]); }
    });
    // CHARMS: under the pictures blue = comes back, brown = no picture for it; over them grey = left alone, red = not found
    many('SkaGrB', 180, [40, 80, 190], 130 / 255); many('SkaGrO', 40, [92, 82, 64], 0.8);
    for (let i = 0; i < 180; i++) img('SkaGrP' + i, FAR, 0, 74, 74, 'al26_41');
    many('SkaGrD', 120, [17, 17, 18], 0.67); many('SkaGrR', 60, [110, 18, 18], 0.67);
    inside('SkaIgn', L, 762, 746, 396, () => {
      box('SkaIgnB', 0, 0, 746, 396);
      const check = (name, frame) => add('ImageWidget', name, 24, 18, 70, 70, { filename: 'Lobby\\CreateGame\\CreateGame_AdvancedCheckbox', frame: frame });
      check('SkaIgnOff', 0); check('SkaIgnOn', 4);
      text('SkaIgnT', 108, 18, 620, 66, 24, 'wd'); text('SkaIgnA', 24, 92, 700, 70, 21, 'l', 'left', true, 'With the box ticked, no charm in the left inventory is moved.');
      img('SkaIgnR', 23, 180, 700, 2, 'armory_rule700');
      [[[40, 80, 190], 'Comes back when you equip it.'], [[130, 20, 20], 'This charm was not found.'], [[60, 60, 60], 'Stays where it is.']].forEach(([colour, t], i) => {
        framed('SkaIgnC' + i, 24, 200 + i * 56, 40, 40, colour, EDGE); text('SkaIgnL' + i, 84, 198 + i * 56, 640, 44, 22, 'l', 'left', false, t);
      });
    });
    for (let i = 0; i < 180; i++) hover('SkaChm' + i, FAR, 0, 74, 74);   // one for each charm there can be, as many as pictures; the plugin puts it on its charm
  });

  // ---- page 4: stats ----
  page(3, () => {
    [['Stats', L], ['Skills', L + 774]].forEach(([title, x], t) => {
      const y = 247, w = 762;
      box('SkaStBox' + t, x, y, w, 396); add('TextBoxWidget', 'SkaStT' + t, x + 24, y + 6, 300, 52, { text: title, style: plain(27, COLOURS.g, 'left') });
      add('TextBoxWidget', 'SkaStS' + t, x + w - 424, y + 6, 190, 52, { text: 'Saved', style: plain(23, COLOURS.d, 'right') }); add('TextBoxWidget', 'SkaStN' + t, x + w - 214, y + 6, 190, 52, { text: 'Now', style: plain(23, COLOURS.d, 'right') });
      img('SkaStR' + t, x + 30, y + 62, 700, 2, 'armory_rule700');
      for (let i = 0; i < 5; i++) {
        const Y = y + 72 + i * 62, n = t * 5 + i;
        if (i % 2) rect('SkaStZ' + n, x + 4, Y, w - 8, 62, [255, 255, 255], 8 / 255);
        text('SkaStA' + n, x + 24, Y, 270, 62, 25, 'w'); text('SkaStB' + n, x + w - 484, Y, 250, 62, 26, 'wnr', 'right'); text('SkaStC' + n, x + w - 214, Y, 190, 62, 26, 'd', 'right');
        long('SkaStB', n, x + w - 484, Y, 250, 62, [22, 17], 'wnr', 'right', undefined, 250); long('SkaStC', n, x + w - 214, Y, 190, 62, [22, 17], 'd', 'right', x + w - 218, 194);   // 16 units stay free between the two columns
      }
    });
    box('SkaTkBox', L, 670, R - L, 150); img('SkaTk', L + 40, 696, 98, 98, 'ITEMS\\misc\\quest\\token_of_absolution');
    text('SkaTkA', L + 170, 692, 1340, 50, 25, 'wr'); text('SkaTkB', L + 170, 744, 1340, 50, 23, 'g');
  });

  // ---- page 5: skills, the trees of all classes from the game's tables; the plugin takes the one it needs, by the game's skill numbers ----
  page(4, () => {
    const CW = 504, CLASSES = [['ama', 'Amazon\\AmSkillIcon', 'Am'], ['sor', 'Sorceress\\SoSkillIcon', 'So'], ['nec', 'Necromancer\\NeSkillIcon', 'Ne'], ['pal', 'Paladin\\PaSkillIcon', 'Pa'],
      ['bar', 'Barbarian\\BaSkillIcon', 'Ba'], ['dru', 'Druid\\DrSkillIcon', 'Dr'], ['ass', 'Assassin\\AsSkillIcon', 'As'], ['war', 'Warlock\\WaSkillIcon', 'Wa']];
    const skills = D2RMM.readTsv('global\\excel\\skills.txt').rows, desc = {};
    D2RMM.readTsv('global\\excel\\skilldesc.txt').rows.forEach((d) => { desc[d.skilldesc] = d; });
    const T = 247, Q = 92, SX = 160, SY = 130, IX = 20, IY = 104;                 // numbers = TREE in gen_armory_art.py and DrawSkills in armory_look.cpp
    const place = (t, col, row) => [L + t * (CW + 12) + IX + (col - 1) * SX, T + IY + (row - 1) * SY];
    for (let t = 0; t < 3; t++) img('SkaTr' + t, L + t * (CW + 12), T, CW, 872, 'armory_tree');
    CLASSES.forEach(([code, icons, short], n) => inside('SkaTree' + n, FAR, 0, W, H, () => {
      for (let t = 0; t < 3; t++) add('TextBoxWidget', 'SkaTrT' + n + t, L + t * (CW + 12), T + 6, CW, 38, { text: '@SkillCategory' + short + (t + 1), style: plain(24, COLOURS.w, 'center') });
      const own = {};                                                        // by the skill's name: its tree, column, row
      skills.forEach((s, id) => {
        const d = s.charclass === code ? desc[s.skilldesc] : null, p = d ? parseInt(d.SkillPage) : 0;
        if (p) own[s.skill] = { id: id, t: code === 'war' ? p - 1 : 3 - p, col: parseInt(d.SkillColumn), row: parseInt(d.SkillRow), cel: parseInt(d.IconCel), needs: [s.reqskill1, s.reqskill2, s.reqskill3] };   // t: left to right as in the game's window
      });
      const list = Object.keys(own).map((k) => own[k]);
      // arrows from a skill to those that need it, below everything: straight down, or slanted into the corner of the next column
      let k = 0;
      const arrow = (x, y, w, h, file) => img('SkaAr' + n + '_' + k++, x, y, w, h, file);
      list.forEach((to) => to.needs.forEach((name) => {
        const from = own[name];
        if (!from || from.t !== to.t || to.row <= from.row || Math.abs(to.col - from.col) > 1) return;
        const [x, y] = place(from.t, from.col, from.row), [X, Y] = place(to.t, to.col, to.row), down = to.row - from.row, side = to.col - from.col;
        if (side === 0) { if (down < 5) arrow(x + 46 - 25, y + Q + 7, 50, down * SY - Q - 13, 'armory_arrow' + down); return; }
        const far = down > 1, size = far ? 128 : 84;                        // far: it leaves the straight way down from there
        arrow(side > 0 ? X - size + 6 : X + Q - 6, Y - size + 6, size, size, 'armory_arrow_' + (side > 0 ? 'r' : 'l') + (far ? 2 : 1));
        if (far && !list.some((one) => one.t === from.t && one.col === from.col && one.row >= to.row && one.needs.includes(name))) arrow(x + 46 - 25, y + Q + 7, 50, 50, 'armory_arrow_s');
      }));
      list.forEach((one) => {
        const [x, y] = place(one.t, one.col, one.row);
        img('SkaCl' + one.id, x - 7, y - 7, 152, 107, 'armory_cell');         // its frame and the box for its points
        c.push({ type: 'ImageWidget', name: 'SkaIc' + one.id, fields: { rect: { x: x, y: y, scale: Q / 130 }, filename: 'SPELLS\\' + icons, frame: one.cel } });
        area('SkaSk' + one.id, x, y, Q, Q);
      });
    }));
    for (let t = 0; t < 3; t++) text('SkaSp' + t, L + t * (CW + 12), T + 42, CW, 38, 24, 'w', 'center');
    // over each of the class's 30 skills: a dark layer while it is not there, its level or its points, its key as the game writes it over the skill row. The plugin puts them there
    for (let i = 0; i < 30; i++) inside('SkaOn' + i, FAR, 0, 150, 100, () => {
      rect('SkaDim' + i, 0, 0, Q, Q, [0, 0, 0], 150 / 255); text('SkaRk' + i, 82, 50, 80, 42, 24, 'wnrb', 'center');
      add('TextBoxWidget', 'SkaKy' + i, FAR, 0, 110, 60, { style: '$SkillHotkeyTextStyle', useAltStyleIfDoesntFit: true, altStyle: '$SkillHotkeyTextAltStyle' });
    });
    // below the trees: the skills on the mouse buttons and the skill keys, in the look of the game's option "Display Active Skill Bindings".
    // Two icons of every skill (it can lie on a mouse button and on a key) wait far away, the plugin lays at most 16 into the row (DrawBindings in armory_look.cpp)
    const B = 92, BINDINGS = 16;
    img('SkaOtB', L, 1131, 1536, 156, 'armory_keys'); text('SkaOtT', L, 1137, 1536, 36, 24, 'w', 'center'); text('SkaOtC', L + 1036, 1137, 480, 36, 19, 'd', 'right'); text('SkaOtN', L + 20, 1186, 1496, 92, 22, 'l', 'center');
    const sheets = {};
    CLASSES.forEach(([code, icons]) => { sheets[code] = icons; });
    skills.forEach((s, id) => {
      const d = desc[s.skilldesc], cel = d ? parseInt(d.IconCel) : NaN, file = s.charclass ? sheets[s.charclass] : id < 350 || id === 411 ? 'SubMenu\\Skillicon' : '';   // later ones without a class: their sheet is not known
      if (file && !isNaN(cel)) ['SkaOt', 'SkaOu'].forEach((set) => c.push({ type: 'ImageWidget', name: set + id, fields: { rect: { x: FAR, y: 0, scale: B / 130 }, filename: 'SPELLS\\' + file, frame: cel } }));
    });
    for (let i = 0; i < 4; i++) img('SkaRing' + i, FAR, 0, 100, 100, 'armory_ring');   // the skills on the mouse buttons: 0, 1 on the trees, 2, 3 in the row; red, the plugin gives them the player's colour
    for (let i = 0; i < BINDINGS; i++) {
      text('SkaOx' + i, FAR, 0, B, B, 13, 'l', 'center', true); area('SkaOk' + i, FAR, 0, B, B);
      add('TextBoxWidget', 'SkaOy' + i, FAR, 0, 100, 60, { style: '$SkillHotkeyTextStyle', useAltStyleIfDoesntFit: true, altStyle: '$SkillHotkeyTextAltStyle' });
    }
    for (let i = 0; i < 4; i++) img('SkaMk' + i, FAR, 0, 40, 48, 'al26_41');   // L and R in the same colour
  });

  // ---- the list of the pages over the page bar, with the mouse only. Its rows look like the page cells of the stash: S = the open page, H = the one under the mouse ----
  const LX = 553, LW = 649, LROW = 56, LH = PAGES * LROW + 28, LY = 1404 - LH;
  inside('SkaLst', FAR, 0, W, H, () => {
    c.push({ type: 'ClickCatcherWidget', name: 'SkaLstC', fields: { rect: { x: LX, y: LY, width: LW, height: LH } } });
    rect('SkaLstE', LX, LY, LW, LH, BOXE); rect('SkaLstF', LX + 3, LY + 3, LW - 6, LH - 6, BOXF);
    for (let i = 0; i < PAGES; i++) {
      const y = LY + 14 + i * LROW;
      inside('SkaLstS' + i, LX + 14, y + 2, LW - 28, LROW - 4, () => framed('SkaLstC' + i, 0, 0, LW - 28, LROW - 4, [58, 46, 27], EDGE_ON));
      rect('SkaLstH' + i, LX + 17, y + 5, LW - 34, LROW - 10, [255, 235, 190], 26 / 255); text('SkaLstT' + i, LX, y, LW, LROW, 28, 'g', 'center'); area('SkaLstA' + i, LX, y, LW, LROW);
    }
  });

  // ---- the question over the window ----
  inside('SkaAsk', FAR, 0, W, H, () => {
    const x = 370, y = 600, w = 1000, h = 620;
    c.push({ type: 'ClickCatcherWidget', name: 'SkaAskC', fields: { rect: { x: 83, y: 156, width: 1578, height: 1540 } } });
    rect('SkaAskS', 83, 229, 1578, 1411, [0, 0, 0], 170 / 255);
    rect('SkaAskE', x, y, w, h, BOXE); rect('SkaAskF', x + 4, y + 4, w - 8, h - 8, BOXF);
    text('SkaAskT', x, y + 20, w, 70, 34, 'g', 'center'); img('SkaAskR', x + 60, y + 100, 880, 2, 'armory_rule880');
    for (let i = 0; i < 4; i++) text('SkaAskL' + i, x + 40, y + 122 + i * 54, w - 80, 54, 26, 'wg', 'center');
    for (let i = 0; i < 5; i++) text('SkaAskM' + i, x + 40, y + 116 + i * 48, w - 80, 48, 26, i === 0 ? 'r' : 'wg', 'center');   // with a warning on top
    ['Wear:Yes, equip it', 'Save:Yes, save it', 'Delete:Yes, delete it'].forEach((t) => { const [n, s] = t.split(':'); button('SkaYes' + n, x + 234, y + 366, BIG, s, 28); });
    button('SkaNo', x + 234, y + 484, BIG, 'No', 28);
  });

  // ---- name and colour of a tab: the colour window of the stash page notes (shared/plugin/colour_window.h) with a field for the name. It waits far away ----
  const cpart = (name, x, y, w, h, file) => img(name, FAR + x, y, w, h, file), ctext = (name, x, y, w, h, size, colour, align, t) => add('TextBoxWidget', name, FAR + x, y, w, h, Object.assign({
    style: plain(size, colour, align) }, t ? { text: t } : {}));
  cpart('CpBg', 0, 0, 1060, 560, 'armory_cp_bg'); ctext('CpTitle', 20, 8, 1020, 66, 29, COLOURS.g, 'center');
  ctext('CpGame', 34, 84, 440, 42, 20, COLOURS.g, 'left', "The game's colours"); ctext('CpMore', 34, 284, 440, 42, 20, COLOURS.g, 'left', 'More colours'); ctext('CpOwn', 500, 84, 440, 42, 20, COLOURS.g, 'left', 'Own colour');
  ctext('CpName', 34, 488, 440, 50, 23, COLOURS.w, 'left');
  ['R', 'G', 'B'].forEach((t, k) => {
    const cy = 163 + k * 66;
    ctext('CpCh' + k, 500, cy - 24, 40, 48, 23, COLOURS.g, 'left', t);
    cpart('CpBase' + k, 566, cy - 11, 340, 22, 'armory_cp_bar'); cpart('CpRamp' + k, 566, cy - 11, 340, 22, 'armory_cp_ramp'); cpart('CpKnob' + k, 566, cy - 20, 18, 40, 'armory_cp_knob');
    ctext('CpNum' + k, 940, cy - 21, 98, 42, 22, COLOURS.w, 'center');
  });
  cpart('CpBtnHi', 500, 490, 166, 46, 'armory_cp_btn');
  ['Clear', 'Cancel', 'Save'].forEach((t, i) => ctext('CpBtn' + i, 500 + i * 180, 490, 166, 46, 22, rgb(235, 225, 190), 'center', t));
  cpart('CpSel', 0, 0, 54, 54, 'armory_cp_sel'); cpart('CpHov', 0, 0, 54, 54, 'armory_cp_hov');
  ctext('SkaNameL', 0, 0, 300, 42, 20, COLOURS.g, 'left', 'Name'); cpart('SkaNameF', 0, 0, 522, 70, 'armory_cp_field');
  for (let i = 0; i < 21; i++) img('SkaR' + i, FAR, 0, 40, 48, 'al26_41');

  // ---- on top of everything: the text of a piece, a row of text boxes for every colour (= TipPool in armory_look.cpp) ----
  rect('SkaTipBg', FAR, 0, 400, 200, [0, 0, 0], 230 / 255);
  Object.entries({ w: 44, r: 12, n: 44, b: 44, g: 16, d: 16, o: 12, y: 6, p: 4, t: 4 }).forEach(([k, n]) => {
    for (let i = 0; i < n; i++) add('TextBoxWidget', 'SkaTip' + k + i, FAR, 0, 400, 38, { style: plain(26, COLOURS[k], 'center') });
  });
  D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\armorypanelhd.json', {
    type: 'Panel', name: NAME, fields: { priority: 10, rect: { x: 236, y: -857, width: W, height: H }, anchor: '$LeftPanelAnchor' }, children: all });
  // our own copies of the stash art (tools/gen_armory_art.py): the window works without the UI Bundle
  ['armory_bg', 'armory_side', 'armory_tab', 'armory_tab_on', 'armory_doll', 'armory_rule460', 'armory_rule700', 'armory_rule880',
    'armory_tree', 'armory_keys', 'armory_ring', 'armory_cell', 'armory_arrow1', 'armory_arrow2', 'armory_arrow3', 'armory_arrow4', 'armory_arrow_s', 'armory_arrow_l1', 'armory_arrow_l2', 'armory_arrow_r1', 'armory_arrow_r2',
    'armory_eth1', 'armory_eth3', 'armory_eth4', 'armory_eth5', 'armory_eth8', 'armory_eth9', 'armory_eth10', 'armory_no4', 'armory_no5', 'armory_no2', 'armory_no6', 'armory_no7', 'armory_no8', 'armory_no9', 'armory_no10', 'armory_page_up', 'armory_cp_bg', 'armory_cp_bar', 'armory_cp_ramp', 'armory_cp_knob', 'armory_cp_btn', 'armory_cp_sel', 'armory_cp_hov', 'armory_cp_field', 'armory_socket', 'armory_socket_soft'].forEach(copyArt);
  for (let code = 33; code < 127; code++) ['al26_', 'al21_'].forEach((name) => copyArt(name + code.toString(16)));
  armoryPad(all);
}

// The same window with a controller: a panel of its own from the same parts, so every page, the tabs and the question keep their numbers and the plugin
// draws both with one code. All of it stands in one box, 86 left of and 78 above the panel, whose place is that of our stash with a controller.
// It is a tab of the game's controller windows (the plugin registers it), so the bar on top is the game's.
// Only here: the stone on the game's own frame, the line with the buttons at the bottom, the signs of LT / RT and LB / RB, the mark (SkaPadM0 to 3) and
// SkaPadGo (and SkaPadGo2, a strip at its left border) = a button over the plate that shows nothing: while it has the game's focus, the buttons are the plugin's (armory_pad.inc). Nothing else here can
// take the focus, so the game's way back from the inventory ends there. Sides, title, X, arrows and large buttons stay away: the controller has buttons for them.
// The window is as wide as our stash. Beside the game's own inventory, which stands further left, it is made smaller, to the width of the game's windows.
function armoryPad(parts) {
  const NAME = 'skorbis-qol-bundle/ArmoryPad', P = 'PANEL\\SkorbisQol\\', UP = 78, BACK = 86, W = 1660, H = 1545;
  let wide = false;
  try {
    const arm = findChild(D2RMM.readJson('global\\ui\\layouts\\controller\\playerinventoryoriginallayouthd.json'), 'slot_right_arm');
    wide = !!arm && arm.fields.rect.x === 287;                             // the inventory of the Skorbis UI Bundle (PAD.inventory there)
  } catch (e) { console.warn('Armory with a controller: the layout of the inventory can not be read, the smaller window is used.'); }
  const S = wide ? 1 : 0.8286, big = (v) => Math.round(v / S);             // the line at the bottom keeps the size of the game's
  const at = wide ? { x: -1366, y: -657 } : { x: -1364, y: -644 };         // the stone begins where the game's left window begins
  const X = (v) => Math.round((v - at.x) / S) + BACK, Y = (v) => Math.round((v - at.y) / S) + UP;   // from the middle of the screen to a place in the box
  // The game goes on by itself while a way is held, a button that names itself does not stop it. So there are two: left held out of the inventory goes to and fro
  // between them and never up into the row of tabs. Numbers = GoWide, GoStrip in armory_pad.h
  const ways = (to) => ({ left: { name: to }, up: { name: to }, down: { name: to }, right: { panelBoundary: true } });
  const go = (name, x, width, to) => ({ type: 'ButtonWidget', name: name, fields: { rect: { x: x, y: 235, width: width, height: 1320 }, filename: P + 'armory_empty', focusIndicatorVisible: false, navigation: ways(to) } });
  const away = ['SkaTitle', 'SkaCatchL', 'SkaBorder', 'SkaHinge', 'SkaSide', 'SkaClose', 'SkaPrev', 'SkaNext', 'SkaPageUp', 'SkaWayV', 'SkaWayC', 'SkaWayA'].concat(...['Save', 'Rename', 'Delete', 'Wear'].map((n) => ['Ska' + n, 'Ska' + n + 'N']));
  const c = JSON.parse(JSON.stringify(parts)).filter((w) => !away.includes(w.name));
  const get = (name) => c.find((w) => w.name === name), put = (before, ...some) => c.splice(c.indexOf(get(before)), 0, ...some);
  const image = (name, x, y, w, h, file, scale) => ({ type: 'ImageWidget', name: name, fields: { rect: Object.assign({ x: x, y: y, width: w, height: h }, scale ? { scale: scale } : {}), filename: P + file } });
  const rect = (name, x, y, w, h, [r, g, b]) => ({ type: 'RectangleWidget', name: name, fields: { rect: { x: x, y: y, width: w, height: h }, color: [r / 255, g / 255, b / 255, 1] } });
  const text = (name, x, y, w, h, size, colour, t) => ({ type: 'TextBoxWidget', name: name, fields: { rect: { x: x, y: y, width: w, height: h }, text: t,
    style: { pointSize: size, fontColor: colour, fontFace: 'Exocet', alignment: { h: 'center', v: 'center' }, dropShadow: '$DefaultDropShadow', options: { lineWrap: false } } } });

  const unhover = (list) => { for (let i = list.length; i--;) if (list[i].type === 'FocusableWidget') list.splice(i, 1); else unhover(list[i].children || []); };
  unhover(c);                                                              // the text of a piece always stands in the plugin's own box here
  Object.assign(get('SkaCatch').fields.rect, { x: 83, y: 156, width: 1578, height: 1405 });
  // the plugin measures the window by SkaBg, so it stays as large as with the mouse and shows nothing
  const plate = [{ type: 'Widget', name: 'SkaBg', fields: { rect: { x: 0, y: 0, width: 1750, height: 1713 } } }];
  if (wide) plate.push(image('SkaPadFrame', BACK, UP, W, H, 'armory_pad_frame'));   // the post between the windows, further right
  plate.push(image('SkaPadPlate', 83, 153, 1578, 1408, 'armory_pad_plate'),
    go('SkaPadGo', 125, 1524, 'SkaPadGo2'), go('SkaPadGo2', 95, 30, 'SkaPadGo'));
  c.splice(c.indexOf(get('SkaBg')), 1, ...plate);

  put('SkaPage_g', rect('SkaPadPageE', 522, 1374, 696, 66, [150, 132, 86]), rect('SkaPadPageF', 525, 1377, 690, 60, [12, 11, 10]));
  Object.assign(get('SkaPage_g').fields.rect, { y: 1374, height: 66 });
  [['SkaNote', 1452], ['SkaNoteA', 1452], ['SkaNoteB', 1496]].forEach(([name, y]) => c.filter((w) => w.name.startsWith(name + '_')).forEach((w) => {
    w.fields.rect = { x: 102, y: y, width: 1536, height: 44 };
    Object.assign(w.fields.style, { pointSize: 24, options: { lineWrap: false } });
  }));
  Object.assign(get('SkaNoteBox').fields.rect, { x: 102, y: 1450, width: 1536, height: 92 });   // the mark goes there when there is more to read
  Object.assign(get('SkaWarn').fields.rect, { x: 102, y: 1453 });          // the plugin puts it beside the text
  const signs = [['LT', 51, 156, 73, '\uE00D'], ['RT', 1655, 156, 73, '\uE00E'], ['LB', 501, 1374, 66, '\uE00B'], ['RB', 1250, 1374, 66, '\uE00C']];
  put('SkaPg0', ...signs.map(([n, x, y, h, t]) => text('SkaPad' + n, x - 50, y, 100, h, 26, '$FontColorWhite', t)),
    image('SkaPadBar', X(-1440), Y(904), 2880, 102, 'armory_pad_bar', wide ? 0 : 1 / S),   // our words over the game's line at the bottom, from the plugin
    text('SkaPadHint', X(-1440), Y(904), big(2880), big(103), big(26), '$FontColorLightGray', ''));
  // "Rename / Delete" and the letters for a name, each a box over the whole window that waits far away. Numbers = armory_pad.h
  const shade = (name, x, y, w, h, [r, g, b], alpha) => ({ type: 'RectangleWidget', name: name, fields: { rect: { x: x, y: y, width: w, height: h }, color: [r / 255, g / 255, b / 255, alpha] } });
  const over = (name, children) => ({ type: 'Widget', name: name, fields: { rect: { x: -6000, y: 0, width: 1750, height: 1713 } }, children: children });
  const framed = (name, x, y, w, h, fill, edge) => [rect(name + 'E', x, y, w, h, edge), rect(name + 'F', x + 3, y + 3, w - 6, h - 6, fill)];
  const MX = 610, MY = 640, lines = ['Rename', 'Delete'].map((t, i) => [t, MY + 104 + i * 84]);
  put('SkaTipBg', over('SkaPadMenu', [shade('SkaPadMenuS', 83, 229, 1578, 1332, [0, 0, 0], 170 / 255), ...framed('SkaPadMenuB', MX, MY, 520, 290, [12, 11, 10], [150, 132, 86]),
    text('SkaPadMenuT', MX, MY + 14, 520, 60, 28, '$FontColorGoldYellow', ''), image('SkaPadMenuL', MX + 30, MY + 82, 460, 2, 'armory_rule460'),
    { type: 'Widget', name: 'SkaPadMenuOn', fields: { rect: { x: -6000, y: 0, width: 440, height: 72 } }, children: framed('SkaPadMenuO', 0, 0, 440, 72, [66, 50, 26], [214, 190, 120]) },
    ...lines.map(([t, y], i) => text('SkaPadMenuR' + i, MX + 40, y, 440, 72, 26, '$FontColorWhite', t))]));
  const KX = 435, KY = 810, keys = [];
  for (let i = 0; i < 40; i++) {
    const x = KX + 17 + i % 10 * 85, y = KY + 14 + Math.floor(i / 10) * 57;
    keys.push(rect('SkaPadKeyB' + i, x, y, 80, 52, [34, 31, 26]), text('SkaPadKey' + i, x, y, 80, 52, 26, '$FontColorWhite', ''));
  }
  put('SkaTipBg', over('SkaPadKeys', [...framed('SkaPadKeysB', KX, KY, 880, 251, [12, 11, 10], [150, 132, 86]), ...keys]));
  put('SkaTipBg', ...[0, 1, 2, 3].map((i) => rect('SkaPadM' + i, -6000, 0, 40, 40, [255, 236, 180])));
  get('SkaAsk').children.find((w) => w.name === 'SkaAskS').fields.rect.height = 1332;   // down to the frame
  D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\armorypadhd.json', {
    type: 'Panel', name: NAME, fields: { priority: 10, rect: Object.assign({ x: at.x, y: at.y, width: W, height: H }, wide ? {} : { scale: S }), anchor: '$LeftPanelAnchor', defaultWidget: 'SkaPadGo' },
    children: [{ type: 'Widget', name: 'SkaPadBox', fields: { rect: { x: -BACK, y: -UP, width: 1750, height: 1713 } }, children: c }] });
  ['armory_pad_frame', 'armory_pad_plate', 'armory_pad_bar', 'armory_empty'].forEach(copyArt);
}

if (config.armoryWindow) {
  armoryWindow();
  armoryButton();
}

// ---- Charm Inventory: the window of the plugin's module (charm_inventory.cpp) ----
// One layout for each size, always written; the plugin takes the one of the size picked in Options > Extensions (restart): skorbis-qol-bundle/CharmPanel_<size> and
// CharmPad_<size>, the grid in both = skorbis-qol-bundle/CharmGrid. The game's left windows are 1507 high, ours 1713 like the other windows of the Suite; it brings
// its frame along, so it stands beside the game's own inventory as well. Art: tools/gen_charm_art.py, built from Dimentio's art with his permission.
// Another mod may have the text already (an older Skorbis UI Bundle has a window of its own, with its own names and files): both get along.
const CHARM_SIZES = {
  half: { cells: { x: 5, y: 4 }, grid: { x: 336, y: 1103 } },
  default: { cells: { x: 10, y: 4 }, grid: { x: 91, y: 1103 } },
  double: { cells: { x: 10, y: 8 }, grid: { x: 91, y: 711 } },
  triple: { cells: { x: 10, y: 12 }, grid: { x: 91, y: 319 } },
  six: { cells: { x: 6, y: 6 }, grid: { x: 287, y: 907 } },
  '10x6': { cells: { x: 10, y: 6 }, grid: { x: 91, y: 907 } },
};
const charmName = (name) => 'skorbis-qol-bundle/Charm' + name;
const charmFile = (name) => 'global\\ui\\layouts\\skorbis-qol-bundle\\' + name + 'hd.json';

function charmPanel(size) {
  const { cells, grid } = CHARM_SIZES[size], W = 1162, H = 1713, root = charmName('Panel_' + size), n = charmName;
  return {
    type: 'Panel', name: root,
    fields: { priority: 10, rect: { x: 236, y: -857, width: W, height: H }, anchor: '$LeftPanelAnchor' },
    children: [
      { type: 'ClickCatcherWidget', name: n('LeftClickCatcher'), fields: { rect: { x: -236, y: 0, width: 740, height: 2160 } } },
      { type: 'ImageWidget', name: n('LeftBorderImage'), fields: { rect: { x: -236, y: 0 }, filename: '$LeftSideSprite' } },
      { type: 'ClickCatcherWidget', name: n('PanelClickCatcher'), fields: { rect: { x: 0, y: 0, width: W, height: H } } },
      { type: 'ImageWidget', name: n('Background'),
        fields: { rect: { x: 0, y: 0, width: W, height: H }, filename: 'PANEL\\SkorbisQol\\CharmInv_Bg_' + size } },
      { type: 'ImageWidget', name: n('LeftHinge'), fields: { rect: { x: -236, y: 836 }, filename: '$LeftHingeSprite' } },
      { type: 'ImageWidget', name: n('SideBarTopL'), fields: { rect: { x: -236, y: 0 }, filename: 'PANEL\\SkorbisQol\\Waypoint_SideBarTop' } },
      { type: 'TextBoxWidget', name: n('Title'),
        fields: { rect: '$InGamePanelTitleRect', style: '$StyleTitleBlock', text: '@skCharmInventory' } },
      { type: 'ButtonWidget', name: n('CloseButton'),
        fields: { rect: { x: 1075, y: 9 }, filename: 'PANEL\\closebtn_4x', hoveredFrame: 3, tooltipString: '@d2r:strClose',
          sound: 'cursor_close_window_hd', onClickMessage: 'PanelManager:ClosePanel:' + root } },
      { type: 'InventoryGridWidget', name: n('Grid'),
        fields: { rect: { x: grid.x, y: grid.y }, cellCount: cells, cellSize: '$ItemCellSize', gemSocketFilename: 'PANEL\\gemsocket' } },
    ],
  };
}

// With a controller: a tab after the inventory, with the inventory beside it. As wide as the game's own left window; the cells stand where
// Dimentio's controller window has them, so much further up and right than in the window for the mouse.
function charmPad(size) {
  const { cells, grid } = CHARM_SIZES[size], n = charmName, UP = 210, ACROSS = 72;
  const rect = { x: -1366, y: -582, width: 1305, height: 1421 };   // = $ConsoleLeftPanelRect
  return {
    type: 'Panel', name: n('Pad_' + size),
    fields: { priority: 10, rect, anchor: '$LeftPanelAnchor', defaultWidget: n('Grid') },
    children: [
      { type: 'ClickCatcherWidget', name: n('PadCatcher'), fields: { rect: { x: 0, y: 0, width: rect.width, height: rect.height } } },
      { type: 'ImageWidget', name: n('PadBackground'), fields: { rect: { x: 0, y: 0 }, filename: 'PANEL\\SkorbisQol\\Pad_Charms_' + size } },
      { type: 'InventoryGridWidget', name: n('Grid'), fields: { rect: { x: grid.x + ACROSS, y: grid.y - UP }, cellCount: cells,
        cellSize: '$ItemCellSize', gemSocketFilename: 'PANEL\\gemsocket', navigation: { right: { panelBoundary: true } } } },
    ],
  };
}

// The plate behind the controller's windows has a picture for one window and one for two (a post in the middle). The game takes the second only for windows it knows.
// So it hangs on the first, under the tabs and far outside the screen ("visible": false does not hide it); the plugin moves it in while the charms stand beside the inventory (charm_one_tab.inc).
function charmPlate() {
  const path = 'global\\ui\\layouts\\controller\\controlleroverlayhd.json', name = charmName('TwoWindows');
  try {
    const L = D2RMM.readJson(path), back = findChild(findChild(L, 'Anchor') || L, 'Background');
    if (!back || !back.fields || !back.fields.filename || findChild(back, name)) return;
    const frame = L.fields && typeof L.fields.dualPanelBackgroundFrame === 'number' ? L.fields.dualPanelBackgroundFrame : 1;
    back.children = (back.children || []).concat([{ type: 'ImageWidget', name, fields: { rect: { x: -6000, y: 0 }, filename: back.fields.filename, frame } }]);
    D2RMM.writeJson(path, L);
  } catch (e) { console.warn('Charm Inventory: the plate for two windows is not there, a controller has a tab of its own for the charms.'); }
}

function charmInventory() {
  charmPlate();
  Object.keys(CHARM_SIZES).forEach((size) => {
    ['charminv_bg_' + size, 'pad_charms_' + size].forEach(copyArt);
    D2RMM.writeJson(charmFile('charmpanel_' + size), charmPanel(size));
    D2RMM.writeJson(charmFile('charmpad_' + size), charmPad(size));
  });
  copyArt('waypoint_sidebartop');   // the piece above the hinge, the same in every tall window
  addText('skCharmInventory', 'Charm Inventory');
  // the button; the plugin puts it into its slot (charm_button.cpp). Without its picture there is none, the key opens the window.
  const plain = hasArt('charminv_button'), small = hasArt('charminv_button_framed');
  if (!plain) console.warn('Charm Inventory: the picture of its button is not in this mod, so there is no button. The hotkey works.');
  else if (!small) console.warn('Charm Inventory: the smaller picture of its button is not in this mod, the normal one stands in the frame.');
  const one = (name, sprite, visible) => {
    const b = button(name, sprite, 'Charm Inventory', visible);
    b.fields.sound = 'cursor_menu_select_hd';
    return b;
  };
  D2RMM.writeJson(charmFile('SkCharmBtn'), {
    type: 'ImageWidget', name: 'skorbis-qol-bundle/SkCharmBtn',
    fields: { rect: { x: -5000, y: 1526, width: 98, height: 98 }, filename: 'PANEL\\SkorbisQol\\Deposit_ButtonBase', visible: false },
    children: plain ? [one('SkCharmBtnBtn', 'CharmInv_Button', true)].concat(small ? [one('SkCharmBtnFramed', 'CharmInv_Button_Framed', false)] : []) : [],
  });
}
charmInventory();   // always: the plugin decides (Options > Extensions > Charm Inventory)

// ---- carry several unique charms ----
// Rows are found by name (the index column), in both table banks; a name that a bank does not have is skipped.
// Unique charms without a limit (the plain Sunder charms) are not touched.
const UNIQUE_CHARMS = [
  "Gheed's Fortune", 'Annihilus', 'Hellfire Torch',
  'Crafted Cold Rupture', 'Crafted Flame Rift', 'Crafted Crack of the Heavens', 'Crafted Rotting Fissure',
  'Crafted Bone Break', 'Crafted Black Cleft',
];

if (config.carryManyUniqueCharms) {
  ['global\\excel\\uniqueitems.txt', 'global\\excel\\base\\uniqueitems.txt'].forEach((path) => {
    const data = D2RMM.readTsv(path);
    // D2RMM can keep the line end on the last header, so headers are compared trimmed
    const key = (name) => data.headers.find((h) => String(h).trim() === name);
    const nameKey = key('index'), carryKey = key('carry1');
    if (!nameKey || !carryKey) {
      console.warn('Skorbis QoL Bundle: ' + path + ' has no index / carry1 column, skipped.');
      return;
    }
    let changed = 0;
    data.rows.forEach((row) => {
      if (UNIQUE_CHARMS.indexOf(String(row[nameKey]).trim()) < 0 || String(row[carryKey] || '').trim() === '') return;
      row[carryKey] = '';
      changed++;
    });
    D2RMM.writeTsv(path, data);
    console.log('Skorbis QoL Bundle: ' + changed + ' unique charms can be carried more than once (' + path + ').');
  });
}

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
if (config.armoryWindow) skorbisStashRow();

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

// ---- Skip videos ----
// The game plays its films by name (hd\global\video, the list is in the game; the old films of "View Legacy Cinematics" have the same names in global\video
// and are started the same way). An empty film can not start, and the game then goes on as after a film
// you skipped: to the next act. So the only thing to write is an empty file of the same name, and no layout or table changes.
// The credits (creditsloop) and the picture behind the title (logoloop) are not in this list. The two logo films at the start: D2RLoader skips them itself.
const VIDEOS_STORY = ['d2intro', 'act2\\act02start', 'act3\\act03start', 'act4\\act04start', 'act4\\act04end', 'd2x_intro', 'act5\\d2x_out'];
if (config.skipStoryVideos) {
  ['hd\\global\\video\\', 'global\\video\\'].forEach((folder) => VIDEOS_STORY.forEach((name) => D2RMM.writeTxt(folder + name + '.webm', '')));
}

// ---- Act IV town: hall without its roof ----
// The game's own file of the Pandemonium Fortress without the roof of the hall, and without the wall over its pillars: the game itself hides both together
// while you are in the hall (they follow the same FadeTargetComponent). The roof is found by its model, so when it is missing (another mod, a new game version)
// there is simply nothing to remove. One pillar is in the file twice at the same place, only turned: it goes once, or it would look less see-through
// than the others. Only the looks: where you can walk is in the map file, and that stays as it is.
const FORTRESS = 'hd\\env\\preset\\act4\\fort\\fortress.json';
const HALL_ROOF = /\/ext_roof\d*\.model$/i;
function noTownRoofs() {
  let town = null;
  try { town = D2RMM.readJson(FORTRESS); } catch (e) { /* said below */ }
  if (!town || !Array.isArray(town.entities)) { console.warn('Act IV hall without its roof: the file of the town can not be read, nothing changed.'); return; }
  const part = (one, type) => ((one && one.components) || []).find((c) => c && c.type === type);
  const model = (one) => String((part(one, 'ModelDefinitionComponent') || {}).filename || '');
  const follows = (one) => (part(one, 'FadeTargetComponent') || {}).targetId;
  const targets = new Set(town.entities.filter((one) => HALL_ROOF.test(model(one))).map(follows).filter(Boolean));
  const isRoof = (one) => HALL_ROOF.test(model(one)) || targets.has(follows(one));
  if (!town.entities.some(isRoof)) { console.warn('Act IV hall without its roof: no roof found in the file of the town, nothing changed.'); return; }
  const pillars = new Set();
  const twice = (one) => {
    const at = part(one, 'TransformDefinitionComponent');
    if (!at || !part(one, 'WallTransparencyComponent')) return false;
    const key = [model(one)].concat(['x', 'y', 'z'].map((axis) => Math.round(at.position[axis] * 10))).join(' ');
    if (pillars.has(key)) return true;
    pillars.add(key);
    return false;
  };
  town.entities = town.entities.filter((one) => !isRoof(one) && !twice(one));
  D2RMM.writeJson(FORTRESS, town);
}
if (config.noTownRoofs) noTownRoofs();

// ---------------------------------------------------------------------------------------
// Large Font Mode (the game's option): last step, on the finished layouts. How it works and all sizes: the shared block above.
// ---------------------------------------------------------------------------------------
function largeFont() {
  const LF = SkorbisLargeFont;
  let ours = false;
  LF.edit('waypointspaneloriginalhd.json', (L) => { ours = LF.place(L, 'Waypoints', 'left', 'PANEL\\SkorbisQol'); if (ours) LF.text(L); });
  Object.keys(CHARM_SIZES).forEach((size) => LF.edit('skorbis-qol-bundle\\charmpanel_' + size + 'hd.json', (L) => {
    LF.place(L, 'QolCharm', 'left', 'PANEL\\SkorbisQol');   // a name of its own: an older Skorbis UI Bundle has "Charm", with its own art
    LF.rect(findChild(L, charmName('LeftClickCatcher')), 'QolCharmCatcher', { x: 0, width: 1162 });
    LF.text(L);
  }));
  LF.art(ART, [1162]);
  if (ours) LF.edit('waypointspanelexpansionhd.json', (L) => LF.text(L));
  if (ours) LF.edit(COW_ROW, (L) => LF.text(L));
  // the Armory for the mouse; the plugin measures its texts at the size that is drawn (armory_view.cpp Drawn())
  let armory = false;
  LF.edit('skorbis-qol-bundle\\armorypanelhd.json', (L) => {
    armory = LF.place(L, 'Armory', 'left', 'PANEL\\SkorbisQol', 1750);
    if (!armory) return;
    LF.rect((L.children || []).find((w) => w && w.name === 'SkaCatchL'), 'ArmoryCatcher', { x: 0, width: 1750 });
    LF.text(L, { at: [[/^(SkaAsk[LM]\d|SkaNote|SkaBlue|SkaChmB|SkaCoinB|SkaTkB|SkaRowC\d+|Sk(aRowB|mRowB|aStB|aStC)[MS]\d+)_/, 100]] });   // full lines: they only grow with the window
  });
  if (armory) LF.art(ART, [1750]);
  LF.finish();
}
largeFont();

// ---- Difficulty Buttons (character screen): a panel of our own with three buttons. The plugin opens it, puts it beside the game's Play button and binds the clicks. ----
// The menu itself (mainmenupanelhd.json, characterselectpanelhd.json) is D2RLoader's: never write these two, that would throw its buttons away.
// The places here are the ones above Play in D2RLoader's menu; x counts from the middle of the screen.
// The game draws a button that can not be used like any other, so each place has a grey picture of it too (frame 2, dim text). The plugin shows one of the two.
function startDifficulty() {
  const file = 'FrontEnd\\HD\\Final\\FrontEnd_ButtonSmall';
  const place = (id, y) => {
    const text = '@strCreateGame' + id + 'Text';
    return [
      { type: 'ImageWidget', name: 'Grey' + id, fields: { rect: { x: -588, y: y, width: 366, height: 93 }, filename: file, frame: 2 },
        children: [
          { type: 'TextBoxWidget', name: 'Grey' + id + 'Text', fields: { rect: { x: 0, y: 0, width: 366, height: 93 }, text: text,
            style: { fontColor: '$FontColorGray', pointSize: '$MediumLargeFontSize', spacing: '$MinimumSpacing', dropShadow: '$DefaultDropShadow', alignment: { h: 'center', v: 'center' } } } },
        ] },
      { type: 'ButtonWidget', name: 'Start' + id,
        fields: { rect: { x: -588, y: y }, filename: file, hoveredFrame: 3, textString: text, 'text/style': '$StyleFEButtonText', textColor: '$LightButtonTextColor',
          sound: 'cursor_launch_game_hd', visible: false } },
    ];
  };
  D2RMM.writeJson('global\\ui\\layouts\\skorbis-qol-bundle\\StartDifficultyhd.json', {
    type: 'Panel', name: 'skorbis-qol-bundle/StartDifficulty',
    fields: { priority: 1, anchor: { x: 0.5 } },
    children: [...place('Normal', 1558), ...place('Nightmare', 1659), ...place('Hell', 1760)],
  });
}
startDifficulty();
