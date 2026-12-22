// Skorbis Safeguards Bundle - data part (D2RMM mod).
// Options > Extensions: a 5th tab "Extensions" in the game's Options window + its page. The plugin d2rl-skorbis-safeguards-bundle
// (options_tab.cpp) fills and places everything. Put this mod at the TOP of the D2RMM list.
// Every feature EDITS the game files it needs (read -> change -> write), so it also works on top of other D2RMM mods.
// An older Skorbis UI Bundle (with its own Extensions tab) further down the list finds the tab already there and adds no second one;
// it writes the page again (its own art) and its plugin runs the tab - ours then stays out of the way.

// Top-level child of a layout by name (first match).
function findChild(layout, name) {
  return (layout.children || []).find((c) => c && c.name === name);
}

// Art: copy our sprite (+ its .lowend) from the mod folder into the output mod (made by tools/gen_extensions_art.py).
const ART = 'hd\\global\\ui\\panel\\skorbissafeguards\\';
function copyArt(name) {
  D2RMM.copyFile(ART + name + '.sprite', ART + name + '.sprite', true);
  D2RMM.copyFile(ART + name + '.lowend.sprite', ART + name + '.lowend.sprite', true);
}

// ---------------------------------------------------------------------------------------
// Extensions tab in Options: a 5th tab + its page. The plugin (options_tab.cpp) fills and places everything; constants there
// must match the positions here (Safeguards plugin d2rl-skorbis-safeguards-bundle).
// ---------------------------------------------------------------------------------------
const OPTIONS_PATH = 'global\\ui\\layouts\\settingspanelhd.json';
const EXT_PANEL = 'SkorbisExtensionsPanel';
const EXT_PATH = 'global\\ui\\layouts\\skorbisextensionspanelhd.json';

function optionsTabButton() {
  const L = D2RMM.readJson(OPTIONS_PATH);
  const tabs = findChild(L, 'OptionsTabs');
  if (!tabs || !tabs.fields || !Array.isArray(tabs.fields.tabMessages)) {
    console.warn('Extensions tab: no OptionsTabs in settingspanelhd.json - tab not added.');
    return false;
  }
  const f = tabs.fields;
  const msg = 'SettingsPanelMessage:CheckChanges:' + EXT_PANEL;
  if (f.tabMessages.indexOf(msg) < 0) {
    f.tabMessages.push(msg);
    f.textStrings.push('Extensions');
    f.tabCount = f.tabMessages.length;
    if (Array.isArray(f.inactiveFrames)) f.inactiveFrames.push(f.inactiveFrames[0]);
    if (Array.isArray(f.activeFrames)) f.activeFrames.push(f.activeFrames[0]);
  }
  D2RMM.writeJson(OPTIONS_PATH, L);
  return true;
}

// The page: fixed spots only (the game hides table rows that hold a control). Page 1730 x 1284 units. OVERVIEW (Ov*): profile row
// (dropdown in game art), search box, 13 pooled slots (bundle header / module row: name, description, the game's check box,
// "Settings >"). The profile row and the search box are shared by BOTH views; the count right of the search box is the
// overview's, the "Overview" button there the settings view's. SETTINGS VIEW (hidden until "Settings >"): tree (Tr*), divider,
// pane title + 14 pooled rows R<kind><nn> (head + line, label, the game's check box, < value > with PauseMenu arrows, slider = track +
// knob + value, colour swatch + rgb + Reset), wheel scroll knob. Dropdown list (Dd*) + colour palette on top. The plugin (options_tab.cpp)
// fills and places everything; constants there must match these.
function optionsTabPage() {
  const W = 1730, ART = 'PANEL\\SkorbisSafeguards\\';
  const tip = { showAfterDelay: true };
  const text = (name, x, y, w, h, t, style, hidden) => ({ type: 'TextBoxWidget', name: name,
    fields: Object.assign({ rect: { x: x, y: y, width: w, height: h }, style: style }, t ? { text: t } : {}, hidden ? { visible: false } : {}) });
  const st = (size, color, h) => ({ pointSize: size, fontColor: color, alignment: { h: h || 'left', v: 'center' }, dropShadow: '$DefaultDropShadow',
    spacing: '$ReducedSpacing', options: { lineWrap: false } });
  const LBL = st('$MediumFontSize', '$FontColorLightGold'), VAL = st('$MediumFontSize', '$FontColorWhite', 'center');
  const SMALL = st('$SmallFontSize', '$FontColorGray'), SMALLR = st('$SmallFontSize', '$FontColorGray', 'right');
  const HEAD = st('$XLargeFontSize', '$FontColorGoldYellow'), SUB = st('$LargeFontSize', '$FontColorGoldYellow');
  // unsaved changes in purple (module name, setting label, footer line); a module whose data mod part is missing in red;
  // search matches + the typed text in blue (the stash search's + stat book's blue and purple). Own copies of the text boxes
  // (the game draws colour codes literally when a plugin sets a text).
  const BLUE = { r: 130, g: 197, b: 255, a: 255 }, PURPLE = { r: 190, g: 100, b: 255, a: 255 };
  const LBLP = st('$MediumFontSize', PURPLE), LBLR = st('$MediumFontSize', '$FontColorRed');
  const image = (name, x, y, file, hidden) => ({ type: 'ImageWidget', name: name,
    fields: Object.assign({ rect: { x: x, y: y }, filename: file }, hidden ? { visible: false } : {}) });
  const grow = (name, x, y, w, h, base, hidden) => ({ type: 'GrowableImageWidget', name: name,
    fields: Object.assign({ rect: { x: x, y: y, width: w, height: h }, filename: base + '_Center', 'leftCap/filename': base + '_Left',
      'rightCap/filename': base + '_Right' }, hidden ? { visible: false } : {}) });
  const toggle = (name, x, y, hidden) => ({ type: 'ToggleButtonWidget', name: name, fields: Object.assign({
    rect: { x: x, y: y, width: 70, height: 70 }, sound: 'cursor_menu_select_hd', filename: 'Lobby\\CreateGame\\CreateGame_AdvancedCheckbox',
    untoggledFrame: 0, untoggledPressedFrame: 1, untoggledHoveredFrame: 3, untoggledDisabledFrame: 2,
    toggledFrame: 4, toggledPressedFrame: 5, toggledHoveredFrame: 6 }, hidden ? { visible: false } : {}) });
  const button = (name, x, y, file, label, size, color, hidden, extra) => ({ type: 'ButtonWidget', name: name, fields: Object.assign({
    rect: { x: x, y: y }, filename: file, hoveredFrame: 3, sound: 'cursor_menu_select_hd' },
    label ? { textString: label, pointSize: size, textColor: color } : {}, hidden ? { visible: false } : {}, extra || {}) });
  // a search match inside a text (plugin ShowMatch): the text box itself shows the part before it, <name>M / Mx the match (blue, bold
  // = a second copy 2 units right), <name>U the line under it, <name>S<k> the rest in the colours the text can have
  const match = (name, y, h, size, cols) => {
    const m = [text(name + 'M', 0, y, 400, h, '', st(size, BLUE), true), text(name + 'Mx', 0, y, 400, h, '', st(size, BLUE), true),
      { type: 'RectangleWidget', name: name + 'U', fields: { rect: { x: 0, y: y, width: 10, height: 2 }, color: [130 / 255, 197 / 255, 1, 1], visible: false } }];
    cols.forEach((col, k) => m.push(text(name + 'S' + k, 0, y, 400, h, '', st(size, col), true)));
    return m;
  };
  const NAMECOLS = ['$FontColorLightGold', PURPLE, '$FontColorGray', '$FontColorRed'];   // = plugin NameColour()
  const c = [];
  // ---- overview ----
  // the profile row of the game's Loot Filter (vanilla lootfilterprofilepanelhd.json): "Profile:", the dropdown, the "..." / "+" /
  // import buttons at 889 / 1007 / 1095, "?" at 1590, the PauseMenu divider at y 100. Below it the overview search box + a count.
  // All four buttons are handled on the mouse press by the plugin (no click bindings); "?" shows its tooltip on hover.
  c.push(text('OvProfLbl', 16, 15, 240, 85, 'Profile:', '$StyleSettingsTitle'));
  c.push(grow('DdBox', 262, 30, 610, 56, 'PANEL\\DropdownButton'));   // centred on the "Profile:" line
  c.push(text('DdText', 282, 30, 530, 56, '', st('$MediumFontSize', '$FontColorLightGold', 'center')));
  const lfButton = (name, x, file, extra) => ({ type: 'ButtonWidget', name: name, fields: Object.assign({ rect: { x: x, y: 27 },
    filename: 'PANEL\\Loot_Filter\\' + file, acceptsReturnKey: false, focusOnMouseOver: false, sound: 'select',
    normalFrame: 0, pressedFrame: 2, hoveredFrame: 1, disabledFrame: 3 }, extra || {}) });
  c.push(lfButton('ProfOpt', 889, 'Chronicle_Btn_Options', { tooltipString: 'Rename, delete, export or open the profile folder', tooltipStyle: tip }));
  c.push(lfButton('ProfAdd', 1007, 'Chronicle_Btn_Add', { tooltipString: 'New profile from the current settings', tooltipStyle: tip }));
  c.push(lfButton('ProfImp', 1095, 'Chronicle_Btn_Download', { tooltipString: 'Import a profile from the clipboard', tooltipStyle: tip }));
  c.push(lfButton('ProfHelp', 1590, 'Chronicle_Btn_Info', { tooltipString: 'Profiles = saved sets of these settings.\nPick one in the list, then Apply.\n...  rename, delete, export, open folder\n+  save the current settings as a profile\nArrow  import a profile from the clipboard', tooltipStyle: tip }));
  c.push({ type: 'ImageWidget', name: 'OvDivider', fields: { rect: { x: 0, y: 100, scale: 1.05 }, filename: 'PauseMenu\\Divider' } });
  // the search box art of the Loot Filter's name box (an image at its own size); its text is ours (WndProc typing). The plugin
  // centres the text and the count
  // on the art's real screen rect (ReadRects) and takes that rect as the click area, so these rects are only the starting place.
  c.push(image('OvSearchBg', 30, 130, 'PANEL\\Loot_Filter\\LootFilter_InputSlot'));
  c.push(text('OvSearchText', 94, 142, 965, 75, 'Search extensions...', st('$LargeFontSize', '$FontColorGray')));
  c.push(text('OvSearchTyped', 94, 142, 965, 75, '', st('$LargeFontSize', BLUE), true));   // the typed text, blue
  c.push(text('OvCount', 900, 142, 760, 75, '', SMALLR));
  // the scroll groove of BOTH views starts under the profile row (Loot Filter's FriendList_Scrollbar); ScrollTrack (the Options groove
  // from the top of the page) stays hidden - it would run through the profile row
  c.push(image('OvTrack', 1688, 130, 'Lobby\\FriendsList\\FriendList_Scrollbar', true));
  // pooled overview slots. The plugin fills each slot as a bundle header
  // (triangle, name, the bundle's own check box, "Enabled" / "Disabled", line) or a module row (name,
  // description, check box, "Settings >"; dim copies OvNameD / OvDescD when the bundle is off) and scrolls them.
  const DIM = st('$MediumFontSize', '$FontColorGray'), DIMS = st('$SmallFontSize', '$FontColorGray');   // $FontColorDarkGray does not exist (draws white)
  const dimTint = { disabledTint: { r: 0.45, g: 0.45, b: 0.45, a: 1 } };
  // the plugin moves each slot to its line's y (bigger gap before every bundle header after the first), so the y here is only the
  // starting place. 13 slots, pitch 70 = plugin OvSlots / OvY0 / OvPitch (must match, the plugin moves by the difference).
  for (let i = 0; i < 13; i++) {
    const y = 256 + i * 70;
    c.push(image('OvTri' + i, 40, y + 24, ART + 'ext_tri_o', true));
    c.push(text('OvHead' + i, 80, y, 900, 72, '', HEAD, true));
    c.push(text('OvName' + i, 90, y, 410, 72, '', LBL, true));
    c.push(text('OvNameD' + i, 90, y, 410, 72, '', DIM, true));
    c.push(text('OvNameP' + i, 90, y, 410, 72, '', LBLP, true));
    c.push(text('OvNameR' + i, 90, y, 410, 72, '', LBLR, true));
    c.push(text('OvDesc' + i, 500, y, 660, 72, '', SMALL, true));
    c.push(text('OvDescD' + i, 500, y, 660, 72, '', DIMS, true));
    c.push(toggle('OvTog' + i, 1180, y + 1, true));   // no disabledTint here (with it the boxes take no clicks)
    c.push(button('OvSet' + i, 1405, y + 6, ART + 'ext_tr_260x60', 'Settings >', '$MediumFontSize', '$FontColorDarkGold', true,
      Object.assign({ tooltipString: 'Open this module\'s settings', tooltipStyle: tip }, dimTint)));
    c.push(text('OvNote' + i, 1265, y, 400, 72, '', SMALLR, true));
    c.push(image('OvLine' + i, 40, y + 66, ART + 'ext_line_l', true));
    c.push(...match('OvHead' + i, y, 72, '$XLargeFontSize', ['$FontColorGoldYellow']));
    c.push(...match('OvName' + i, y, 72, '$MediumFontSize', NAMECOLS));
    c.push(...match('OvDesc' + i, y, 72, '$SmallFontSize', ['$FontColorGray']));
  }
  // red * after settings that need a restart (like the loader's settings). The game's text boxes draw colour codes
  // literally when a plugin sets their text, so each * is its own red text box, placed by the plugin after the label.
  const STAR = st('$MediumFontSize', '$FontColorRed'), STARL = st('$XLargeFontSize', '$FontColorRed');
  for (let i = 0; i < 12; i++) c.push(text('OvStar' + i, 0, 0, 40, 72, '*', STAR, true));   // 12 (other plugins too)
  c.push(text('OvStarH', 0, 0, 44, 72, '*', STARL, true));
  // orange * after a module whose part of this data mod is missing (the plugin looks for one of its widgets when the tab opens)
  const STARO = st('$MediumFontSize', '$FontColorOrange'), STARLO = st('$XLargeFontSize', '$FontColorOrange');
  for (let i = 0; i < 8; i++) c.push(text('OvStarO' + i, 0, 0, 40, 72, '*', STARO, true));
  // ---- settings view (hidden until "Settings >") ----
  // the settings view keeps the overview's top block (profile row + search box). Right of the search box, where the
  // overview shows its count: "Overview" in the Loot Filter's text button (Btn_Dis_Ennable 329 x 89), scaled 96/88 so its top and
  // bottom meet the search frame (y 135..231); x 1308: its right edge stays left of the scroll groove (x 1688).
  // Handled on the mouse press by the plugin (BackX / BackY / BackW / BackH). Tree from y 270, pane from y 260, 13 rows.
  c.push({ type: 'ButtonWidget', name: 'OvBack', fields: { rect: { x: 1308, y: 135, scale: 96 / 88 },
    filename: 'PANEL\\Loot_Filter\\Btn_Dis_Ennable', textString: 'Overview', textColor: '$LightButtonTextColor',
    'text/style': '$StyleLFButtonText', 'text/useAltStyleIfDoesntFit': true, 'text/altStyle': '$StyleLFButtonTextSmall',
    textMargin: { left: 30, top: 5, right: 30, bottom: 5 }, acceptsReturnKey: false, focusOnMouseOver: false, sound: 'select',
    normalFrame: 0, pressedFrame: 2, hoveredFrame: 1, disabledFrame: 3, tooltipString: 'Back to the overview', tooltipStyle: tip,
    visible: false } });
  const TY = 224, PY = 260;   // tree: row j at TY + j * 46 (row 0 "< Overview" stays hidden, the bundle is row 1 = y 270); pane title
  c.push(image('TrHi', 30, TY, ART + 'ext_hi_tree', true));
  c.push(image('TrTri', 40, TY + 54, ART + 'ext_tri_o', true));
  const tree = [['< Overview', '$FontColorDarkGold', 40], ['Skorbis UI Bundle', '$FontColorGoldYellow', 76]];
  // the headers of the other groups in the tree (other Skorbis bundles, "Other plugins": gold like the bundle row) + their
  // triangles (plugin TrGroups); the plugin sets their text and moves them to their row
  for (let i = 0; i < 4; i++) {
    c.push(image('TrGT' + i, 40, TY + 54, ART + 'ext_tri_o', true));
    c.push(text('TrGH' + i, 76, TY + 46, 440 - 76 + 30, 44, '', st('$SmallFontSize', '$FontColorGoldYellow'), true));
  }
  const MODULES = 20;   // rows of the tree under the bundle row (plugin TrMods); unused rows hidden
  for (let i = 0; i < MODULES; i++) tree.push(['', '$FontColorLightGold', 100]);
  tree.forEach(([t, col, x], j) => c.push(text('Tr' + j, x, TY + j * 46, 440 - x + 30, 44, t, st('$SmallFontSize', col), true)));
  tree.forEach(([t, col, x], j) => {   // purple (unsaved change) / red (data mod part missing) copies of each row
    c.push(text('TrP' + j, x, TY + j * 46, 440 - x + 30, 44, '', st('$SmallFontSize', PURPLE), true));
    c.push(text('TrR' + j, x, TY + j * 46, 440 - x + 30, 44, '', st('$SmallFontSize', '$FontColorRed'), true));
    c.push(text('TrD' + j, x, TY + j * 46, 440 - x + 30, 44, '', st('$SmallFontSize', '$FontColorGray'), true));   // module off
  });
  for (let i = 0; i < 12; i++) c.push(text('TrStar' + i, 0, 0, 30, 44, '*', st('$SmallFontSize', '$FontColorRed'), true));   // 12 (other plugins too)
  for (let i = 0; i < 8; i++) c.push(text('TrStarO' + i, 0, 0, 30, 44, '*', st('$SmallFontSize', '$FontColorOrange'), true));
  c.push({ type: 'ImageWidget', name: 'VDiv', fields: { rect: { x: 492, y: PY, scale: 0.92 }, filename: ART + 'ext_vline', visible: false } });   // 1060 x 0.92 = 975: ends at y 1235, above the footer
  c.push(text('PaneTitle', 520, PY, 1140, 80, '', HEAD, true));
  c.push(image('PaneLine', 520, PY + 72, ART + 'ext_line_s', true));
  c.push(text('PaneStar', 0, PY, 44, 80, '*', STARL, true));
  c.push(text('PaneStarO', 0, PY, 44, 80, '*', STARLO, true));
  const SX = 1130;   // slider origin (vanilla: arrows at SX-60 / SX+482, track SX-70, value right-aligned at SX-159..SX-89)
  for (let r = 0; r < 13; r++) {   // 13 rows = plugin Rows, y 350 .. 1234 (plugin RowY0 / RowPitch)
    const n = String(r).padStart(2, '0'), y = PY + 90 + r * 68;
    c.push(text('RHead' + n, 520, y, 1140, 68, '', SUB, true));
    c.push(image('RLine' + n, 520, y + 58, ART + 'ext_line_s', true));
    c.push(text('RLbl' + n, 540, y, 520, 68, '', LBL, true));
    c.push(text('RLblR' + n, 540, y, 1035, 68, '', st('$MediumFontSize', '$FontColorRed'), true));   // red note rows
    c.push(text('RLblP' + n, 540, y, 520, 68, '', LBLP, true));                                       // changed setting (purple)
    c.push(text('RLblD' + n, 540, y, 520, 68, '', DIM, true));                                        // settings of a module that stands down (grey)
    c.push(text('RStar' + n, 0, y, 40, 68, '*', STAR, true));                                       // restart *
    c.push(...match('RHead' + n, y, 68, '$LargeFontSize', ['$FontColorGoldYellow']));
    c.push(...match('RLbl' + n, y, 68, '$MediumFontSize', ['$FontColorLightGold', PURPLE, '$FontColorGray']));
    c.push(toggle('RTog' + n, 1336, y - 1, true));
    c.push(image('RTrack' + n, SX - 70, y + 4, 'PauseMenu\\HorizontalScroll', true));
    c.push(image('RKnob' + n, SX, y + 14, 'PauseMenu\\HorizontalIndicator', true));
    c.push(text('RNum' + n, SX - 260, y, 170, 68, '', st('$MediumFontSize', '$FontColorWhite', 'right'), true));
    c.push(button('RPrev' + n, SX - 60, y + 14, 'PauseMenu\\LeftArrow', null, null, null, true));
    c.push(button('RNext' + n, SX + 482, y + 14, 'PauseMenu\\RightArrow', null, null, null, true));
    c.push(text('RVal' + n, SX - 10, y, 500, 68, '', VAL, true));
    c.push(image('RSw' + n, SX, y + 14, ART + 'set_sw_00', true));
    c.push(text('RCol' + n, SX + 110, y, 300, 68, '', st('$MediumFontSize', '$FontColorWhite'), true));
    c.push(button('RRst' + n, 1575, y + 4, ART + 'set_tr_90x60', 'Reset', '$SmallFontSize', '$FontColorGray', true));
  }
  c.push(image('RScroll', 1684, 350, 'PauseMenu\\VerticalIndicator', true));
  c.push(text('Foot', 60, 1250, 1610, 34, '', st('$SmallFontSize', '$FontColorGray', 'left')));   // messages
  c.push(text('FootP', 60, 1250, 1610, 34, '', st('$SmallFontSize', PURPLE, 'left')));   // "N unsaved changes - ..." (purple)
  c.push(text('FootStar', 60, 1250, 30, 34, '*', st('$SmallFontSize', '$FontColorRed'), true));   // the loader's restart footer
  c.push(text('FootNote', 86, 1250, 1580, 34, 'Changes require restarting D2R to take effect.', st('$SmallFontSize', '$FontColorGoldYellow'), true));   // gold like the headings (Skorbis)
  // right half of the footer line (the settings rows reach y 1234: no room for a 2nd line): shown while a module's data mod part is missing
  c.push(text('FootStarO', 910, 1250, 30, 34, '*', st('$SmallFontSize', '$FontColorOrange'), true));
  c.push(text('FootNoteO', 936, 1250, 740, 34, 'Data mod part missing: tick it in D2RMM + Install', st('$SmallFontSize', '$FontColorRed'), true));   // red like the module name
  // ---- dropdown list + colour palette (on top) ----
  for (let i = 0; i < 8; i++) c.push(grow('DdRow' + i, 264, 80 + i * 40, 606, 40, 'PANEL\\DropdownTile', true));
  c.push(image('DdHi', 264, 80, ART + 'ext_hi_dd', true));
  for (let i = 0; i < 8; i++) c.push(text('DdRowT' + i, 264, 80 + i * 40, 606, 40, '', st('$SmallFontSize', '$FontColorLightGold', 'center'), true));
  // the "..." menu (4 rows in the dropdown art, parked off-page by the plugin until opened)
  for (let i = 0; i < 4; i++) c.push(grow('PmRow' + i, 889 - 6000, 84 + i * 44, 420, 44, 'PANEL\\DropdownTile', true));
  for (let i = 0; i < 4; i++) c.push(text('PmRowT' + i, 909 - 6000, 84 + i * 44, 400, 44, '', st('$SmallFontSize', '$FontColorLightGold'), true));
  c.push(image('Pal', 1215, 300, ART + 'set_lp_pal', true));
  c.push(image('PalSel', 1215, 300, ART + 'set_lp_palsel', true));
  // the game's "Settings have changed" box (copy of vanilla confirmationmodalhd.json, frame 1254 x 540 centred in the page),
  // on top of everything; shown by the plugin when another tab / close arrives with pending changes. Clicks: plugin (mouse press).
  // every box widget sits 6000 units LEFT of its place (BOX_OFF) until the plugin moves it in - a hidden widget added later
  // still takes the clicks of everything under it. No click catcher: the
  // plugin swallows every press while the box is up.
  // the game draws its Apply / Discard grey (disabledFrame 2) on our page whatever their enabled flag
  // says (setWidgetEnabled works, the look does not follow). While our tab has pending changes the plugin lays these two
  // copies (same art, text, style - frame 0 = the gold "enabled" look) over the game's buttons; parked 6000 units left otherwise.
  // Presses on them are the plugin's (window procedure), like on the game's own buttons.
  const gameButton = (name, label) => ({ type: 'ButtonWidget', name: name, fields: { rect: { x: -6000, y: 1400 },
    filename: 'FrontEnd\\HD\\Final\\FrontEnd_ButtonMed', textString: label, hoveredFrame: 3, sound: 'select',
    'text/style': '$StyleFEButtonText', pointSize: '$MediumLargeFontSize', textColor: '$LightButtonTextColor', visible: false } });
  c.push(gameButton('SkxApplyOn', '@SettingsChangedConfirmationApply'));
  c.push(gameButton('SkxDiscardOn', '@SettingsChangedConfirmationDiscard'));
  const BOX_OFF = -6000, BX = 238 + BOX_OFF, BY = 372;
  c.push({ type: 'RectangleWidget', name: 'BoxDim', fields: { rect: { x: -40 + BOX_OFF, y: -20, width: W + 80, height: 1330 }, color: [0, 0, 0, 0.55], visible: false } });
  c.push(image('BoxFrame', BX, BY, 'Panel\\Modals\\Modal_No_Title_BG', true));
  c.push({ type: 'TextBoxWidget', name: 'BoxText', fields: { rect: { x: BX + 78, y: BY + 85, width: 1076, height: 170 },
    style: '$StyleModalDialogDescription', visible: false } });
  const modalButton = (name, x, label) => ({ type: 'ButtonWidget', name: name, fields: { rect: { x: x, y: BY + 302 },
    filename: 'Panel\\Modals\\ModalButton', hoveredFrame: 3, textString: label, textColor: '$LightButtonTextColor',
    'text/style': '$StyleFEButtonText', sound: 'cursor_menu_select_hd', visible: false } });
  c.push(modalButton('BoxApply', BX + 79, '@SettingsChangedConfirmationApply'));
  c.push(modalButton('BoxDiscard', BX + 625, '@SettingsChangedConfirmationDiscard'));
  const L = {
    type: 'VideoOptionsPanel', name: EXT_PANEL,
    fields: { priority: 9003, rect: '$OptionsPanelRect', anchor: { x: 0.5 }, applySettingsImmediately: false },
    children: [{ type: 'ImageWidget', name: 'ScrollTrack', fields: { rect: '$OptionsScrollBarBackgroundRect', anchor: { x: 1.0 },
      filename: 'PauseMenu\\VerticalScroll', visible: false } }].concat(c),
  };
  // our art: palette, swatches, Reset click area, triangles, highlights, lines (tools/gen_extensions_art.py)
  ['set_lp_pal', 'set_lp_palsel', 'set_tr_90x60', 'ext_tri_o', 'ext_tri_c', 'ext_hi_tree', 'ext_hi_dd',
    'ext_line_l', 'ext_line_s', 'ext_vline', 'ext_tr_260x60'].forEach(copyArt);
  for (let i = 0; i < 40; i++) copyArt('set_sw_' + String(i).padStart(2, '0'));
  D2RMM.writeJson(EXT_PATH, L);
}

function optionsTab() {
  if (optionsTabButton()) optionsTabPage();
}

if (config.extensionsTab) {
  optionsTab();
}

// ---------------------------------------------------------------------------------------
// The vault window "Safeguarded Items": the plugin's own panel skorbis-safeguards-bundle/VaultPanel in the look of the Skorbis stash. The plugin
// (vault_window.cpp) registers it, opens it beside the inventory and fills, places and shows everything; the constants there must match.
// Panel units: grid x 89 y 229, 16 x 12 cells of 98; page grid from x 1745, 3 x 11 cells of 150 x 131. Art: tools/gen_vault_art.py.
// Always written: the vault is always on.
// ---------------------------------------------------------------------------------------
function vaultWindow() {
  const NAME = 'skorbis-safeguards-bundle/VaultPanel', P = 'PANEL\\SkorbisSafeguards\\';
  const W = 1750, H = 1713, SIDE = 471;
  const rgb = (r, g, b) => ({ r: r, g: g, b: b, a: 255 });
  const st = (size, color, h, face) => ({ pointSize: size, fontColor: color, fontFace: face || 'Exocet', alignment: { h: h || 'center', v: 'center' },
    dropShadow: '$DefaultDropShadow', options: { lineWrap: false } });
  const text = (name, x, y, w, h, t, style, shown) => ({ type: 'TextBoxWidget', name: name,
    fields: Object.assign({ rect: { x: x, y: y, width: w, height: h }, style: style }, t ? { text: t } : {}, shown ? {} : { visible: false }) });
  const img = (name, x, y, file, shown) => ({ type: 'ImageWidget', name: name,
    fields: Object.assign({ rect: { x: x, y: y }, filename: file }, shown ? {} : { visible: false }) });
  const rect = (name, x, y, w, h, color) => ({ type: 'RectangleWidget', name: name,
    fields: { rect: { x: x, y: y, width: w, height: h }, color: color, visible: false } });
  const GOLD = '$FontColorGoldYellow', GREY = rgb(150, 150, 150), HINT = rgb(120, 120, 120), BLUE = rgb(130, 197, 255);
  const c = [
    { type: 'ClickCatcherWidget', name: 'SkvCatchL', fields: { rect: { x: -236, y: 0, width: 740, height: 2160 } } },
    { type: 'ImageWidget', name: 'SkvBorder', fields: { rect: { x: -236, y: 0 }, filename: '$LeftSideSprite' } },
    { type: 'ClickCatcherWidget', name: 'SkvCatch', fields: { rect: { x: 0, y: 0, width: W + SIDE, height: H } } },
    { type: 'ImageWidget', name: 'SkvBg', fields: { rect: { x: 0, y: 0, width: W, height: H }, filename: P + 'vault_bg' } },
    { type: 'ImageWidget', name: 'SkvHinge', fields: { rect: { x: -236, y: 836 }, filename: '$LeftHingeSprite' } },
    img('SkvSide', -236, 0, P + 'vault_side', true),
    { type: 'TextBoxWidget', name: 'SkvTitle', fields: { rect: { x: 95, y: 64, width: 1560, height: 71 }, style: '$StyleTitleBlock', text: 'Safeguarded Items' } },
    { type: 'ButtonWidget', name: 'SkvClose', fields: { rect: { x: 1663, y: 9 }, filename: 'PANEL\\closebtn_4x', hoveredFrame: 3, tooltipString: '@d2r:strClose',
      sound: 'cursor_close_window_hd', onClickMessage: 'PanelManager:ClosePanel:' + NAME } },
    text('SkvWoT', 1230, 66, 330, 70, 'Withdraw only', st('$MediumFontSize', GREY, 'right', 'Formal'), true),
    { type: 'ToggleButtonWidget', name: 'SkvWo', fields: { rect: { x: 1570, y: 66, width: 70, height: 70 }, filename: 'Lobby\\CreateGame\\CreateGame_AdvancedCheckbox',
      untoggledFrame: 4, untoggledPressedFrame: 4, untoggledHoveredFrame: 4, untoggledDisabledFrame: 4, toggledFrame: 4, toggledPressedFrame: 4, toggledHoveredFrame: 4,
      tooltipString: 'You can only take items out of the vault.' } },
  ];
  for (let i = 0; i < 4; i++) c.push(img('SkvTab' + i, 95 + i * 390, 156, P + 'vault_tab', true), img('SkvTabOn' + i, 95 + i * 390, 156, P + 'vault_tab_on'));
  ['Stash', 'Character', 'Mercenary', 'Other'].forEach((t, i) => c.push(text('SkvTabT' + i, 95 + i * 390, 156, 390, 72, t, st(26, rgb(170, 160, 140)), true),
    text('SkvTabTOn' + i, 95 + i * 390, 156, 390, 72, t, st(26, '$FontColorWhite'))));
  // item cells: dark blue ground, green ground under the mouse, picture, stack number, dark layer for what the search does not find
  const CELLS = 192, far = -5000;
  for (let i = 0; i < CELLS; i++) c.push(rect('SkvT' + i, far, 0, 98, 98, [0.09, 0.10, 0.30, 0.55]));
  c.push(rect('SkvHov', far, 0, 98, 98, [0.10, 0.36, 0.10, 0.75]));
  for (let i = 0; i < CELLS; i++) c.push(img('SkvP' + i, far, 0, P + 'vault_cell'));
  for (let i = 0; i < 48; i++) c.push(text('SkvQ' + i, far, 0, 98, 36, '', st(21, '$FontColorWhite', 'right')));
  for (let i = 0; i < CELLS; i++) c.push(rect('SkvD' + i, far, 0, 98, 98, [0, 0, 0, 0.72]));
  c.push(text('SkvEmpty', 189, 560, 1368, 70, '', st('$LargeFontSize', GOLD)), text('SkvEmpty2', 189, 640, 1368, 60, '', st('$MediumFontSize', GREY, 'center', 'Formal')),
    text('SkvEmpty3', 189, 700, 1368, 60, '', st('$MediumFontSize', GREY, 'center', 'Formal')));
  // page bar + gold
  const arrow = (name, x, file) => ({ type: 'ButtonWidget', name: name, fields: { rect: { x: x, y: 1430, width: 64, height: 64 }, filename: 'PANEL\\Stash\\' + file,
    normalFrame: 0, pressedFrame: 2, hoveredFrame: 1, disabledFrame: 3 } });
  c.push(arrow('SkvPrev', 553, 'Stash_LeftArrow'), arrow('SkvNext', 1136, 'Stash_RightArrow'));
  c.push(text('SkvPage', 619, 1430, 515, 64, '', st(26, GOLD), true));
  c.push({ type: 'ButtonWidget', name: 'SkvGoldBtn', fields: { rect: { x: 576, y: 1562 }, filename: 'PANEL\\GoldButton', hoveredFrame: 3 } });
  c.push(text('SkvGold', 636, 1562, 523, 48, '', st(30, GOLD, 'left'), true), text('SkvGoldHint', 836, 1562, 330, 48, 'click: take what fits', st('$SmallFontSize', GREY, 'right', 'Formal')));
  // page grid beside the window: search box, 33 cells, the open page's frame
  c.push(img('SkvBox', 1745, 184, P + 'vault_box', true));
  c.push(text('SkvBoxG', 1763, 184, 420, 70, 'Search vault...', st(26, HINT, 'left'), true), text('SkvBoxT', 1763, 184, 400, 70, '', st(26, BLUE, 'left')),
    text('SkvBoxX', 2164, 184, 40, 70, 'x', st(26, rgb(200, 200, 200))));
  for (let i = 0; i < 33; i++) c.push(img('SkvC' + i, 1745 + (i % 3) * 151, 256 + Math.floor(i / 3) * 132, P + 'vault_cell', true));
  c.push(rect('SkvCHov', far, 0, 138, 119, [1, 0.92, 0.75, 0.10]), img('SkvCur', far, 0, P + 'vault_cur'));
  for (let i = 0; i < 33; i++) c.push(text('SkvCN' + i, 1745 + (i % 3) * 151, 280 + Math.floor(i / 3) * 132, 150, 44, '', st(16, GOLD)),
    text('SkvCC' + i, 1745 + (i % 3) * 151, 326 + Math.floor(i / 3) * 132, 150, 32, '', st(18, GREY)));
  // the message line, and on top of everything the tooltip (a row of text boxes for every colour, sizes = TipPool in vault_window.cpp)
  c.push(rect('SkvMsgBg', far, 0, 1568, 64, [0, 0, 0, 0.88]), text('SkvMsg', far, 0, 1568, 64, '', st('$MediumFontSize', '$FontColorLightGold', 'center', 'Formal')));
  c.push(rect('SkvTipBg', far, 0, 400, 200, [0, 0, 0, 0.88]));
  c.push(rect('SkvTipCut', far, 0, 400, 2, [0.45, 0.42, 0.36, 0.8]));
  const TIP = [['$FontColorWhite', 44], ['$FontColorRed', 12], ['$FontColorGreen', 44], ['$FontColorBlue', 44], [GOLD, 16], [GREY, 16], ['$FontColorOrange', 12], ['$FontColorYellow', 6], [rgb(174, 90, 255), 4]];
  TIP.forEach((one, i) => { for (let k = 0; k < one[1]; k++) c.push(text('SkvTip' + i + '_' + k, far, 0, 400, 42, '', st(30, one[0]))); });
  D2RMM.writeJson('global\\ui\\layouts\\skorbis-safeguards-bundle\\vaultpanelhd.json', {
    type: 'Panel', name: NAME, fields: { priority: 10, rect: { x: 236, y: -857, width: W + SIDE, height: H }, anchor: '$LeftPanelAnchor' }, children: c });
  ['vault_bg', 'vault_side', 'vault_cell', 'vault_cur', 'vault_box', 'vault_tab', 'vault_tab_on'].forEach(copyArt);
}

vaultWindow();

// ---------------------------------------------------------------------------------------
// Stand-in mercenaries. The Skorbis Merc Bundle adds mercenary types of its own (hireling.txt Ids 230-248). A save keeps only the
// mercenary's Id: without those rows the game refuses the character ("bad hireables"). So this mod adds a plain row for each of
// those Ids, made from the game's own row the type was built from, and nobody can hire them (DefaultChance 0):
//   230-232 the Rogue with Magic Arrow and Strafe  -> the game's Rogue with Fire Arrow (Act 1)
//   233-235 the Barbarian who throws              -> the game's Barbarian with Frenzy (Act 5)
//   240-248 the Act 4 mercenary (3 types)          -> the game's Iron Wolf with fire (Act 3), with his own name
// Same level and experience columns, so he keeps his level. With the Merc Bundle installed (below this mod) it removes these rows
// (the mark in *SubType) and adds its real ones; without it the mercenary is a plain one of the game and keeps his gear where he can
// hold it. NEVER change the Ids or the order of the names: they are the Merc Bundle's (suite\merc-bundle\d2rmm\mod.js).
// Always written, whatever the settings say.
// ---------------------------------------------------------------------------------------
const STAND_IN = 'Safeguards stand-in';   // the mark the Merc Bundle looks for (*SubType starts with it)
const ACT4_NAMES = ['Amon', 'Kalan', 'Nereth', 'Orlan', 'Sethis', 'Varek', 'Zareth', 'Morthan', 'Isran', 'Theron'];
const act4NameKey = (i) => 'SkorbisAct4Merc' + String(i + 1).padStart(2, '0');

// a new row like another one; keeps the line end D2RMM may leave on the last column
function rowLike(data, row, values) {
  const out = Object.assign({}, row);
  Object.keys(values).forEach((name) => {
    const k = data.headers.find((h) => String(h).trim() === name);
    if (k === undefined) console.warn('Safeguards stand-in mercenaries: the table has no column "' + name + '".');
    else out[k] = String(values[name]) + (/\r$/.test(String(row[k] || '')) ? '\r' : '');
  });
  return out;
}

function addStandInRows(bank) {
  const hire = D2RMM.readTsv(bank + 'hireling.txt');
  const taken = new Set(hire.rows.map((r) => Number(r.Id)));
  const skipped = [];
  const like = (act, type) => hire.rows.filter((r) => String(r.Act).trim() === act && type.test(r['*SubType']));
  const add = (rows, firstId, extra) => {
    const out = [];
    rows.forEach((row) => {
      const id = firstId + Number(row.Difficulty) - 1;
      if (taken.has(id)) { if (!skipped.includes(id)) skipped.push(id); return; }   // the Merc Bundle ran first (wrong order): keep its rows
      out.push(rowLike(hire, row, Object.assign({ Id: id, '*SubType': STAND_IN + ' ' + String(row['*SubType']).trim(), DefaultChance: 0 }, extra)));
    });
    return out;
  };
  const rogue = like('1', /^Fire -/), wolf = like('3', /^Fire-/), frenzy = like('5', /^1hs-/);
  const rows = [].concat(
    add(rogue, 230, {}),
    add(frenzy, 233, {}),
    ...[0, 1, 2].map((t) => add(wolf, 240 + t * 3, { NameFirst: act4NameKey(0), NameLast: act4NameKey(ACT4_NAMES.length - 1) })));
  hire.rows.push(...rows);
  D2RMM.writeTsv(bank + 'hireling.txt', hire);
  if (skipped.length) console.warn('Safeguards stand-in mercenaries: ' + bank + 'hireling.txt has Ids ' + skipped.join(', ') + ' already (Skorbis Merc Bundle above this mod?), left as they are.');
  return rows.length;
}

// the Act 4 mercenary's names, so a stand-in keeps his name (the game looks up the first and the last key while it reads the tables).
// Added only when they are missing; the Merc Bundle 0.9.0 and newer adds them only when they are missing too.
function addAct4Names() {
  const file = 'local\\lng\\strings\\mercenaries.json';
  const strings = D2RMM.readJson(file);
  ACT4_NAMES.forEach((name, i) => {
    if (strings.some((s) => s && s.Key === act4NameKey(i))) return;
    const entry = { id: D2RMM.getNextStringID(), Key: act4NameKey(i) };
    ['enUS', 'zhTW', 'deDE', 'esES', 'frFR', 'itIT', 'koKR', 'plPL', 'esMX', 'jaJP', 'ptBR', 'ruRU', 'zhCN'].forEach((lang) => { entry[lang] = name; });
    strings.push(entry);
  });
  D2RMM.writeJson(file, strings);
}

addAct4Names();
const standIns = ['global\\excel\\', 'global\\excel\\base\\'].map(addStandInRows);
console.log('Safeguards stand-in mercenaries: ' + standIns.join(' + ') + ' rows.');
