// ---------- pause_menu.js: the "Wiki" button in both pause menus + the Wiki's root page ----------
// D2RMM reads the VANILLA pause layouts, but D2RLoader ships its own copies (with "Recreate Game") in d2rloader.mpq;
// our file replaces the loader's copy, so we put that row back when it is missing.
// A very old Skorbis UI Bundle adds its own Wiki row (message ...skorbis-ui-bundle/SkorbisWiki): we point that
// row at our pages instead of adding a second one, so the player sees ONE Wiki button.
const WIKI_OPEN = 'PanelManager:OpenPanel:' + NS + '/SkorbisWiki';
const WIKI_OPEN_OLD = 'PanelManager:OpenPanel:skorbis-ui-bundle/SkorbisWiki';
const PAUSE_FILES = ['global\\ui\\layouts\\pauselayouthd.json', 'global\\ui\\layouts\\pauselayoutgardenhd.json'];

function pm_child(layout, name) {
  return (layout.children || []).find((c) => c && c.name === name);
}

function pm_shiftY(widget, dy) {
  const r = widget && widget.fields && widget.fields.rect;
  if (r && typeof r === 'object' && typeof r.y === 'number') r.y += dy;
}

// the first widget (any depth) whose onClickMessage is `message`
function pm_findButton(widget, message) {
  if (!widget) return null;
  if (widget.fields && widget.fields.onClickMessage === message) return widget;
  for (const c of widget.children || []) {
    const r = pm_findButton(c, message);
    if (r) return r;
  }
  return null;
}

// A pause-menu button row, same look as the game's own buttons.
function pauseRow(rowName, buttonName, text, message) {
  return {
    type: 'TableRowWidget',
    name: rowName,
    children: [{
      type: 'ButtonWidget',
      name: buttonName,
      fields: {
        filename: 'PauseMenu\\PauseButton',
        hoveredFrame: 3,
        textString: text,
        onClickMessage: message,
        textColor: '$LightButtonTextColor',
        'text/style': '$StyleFEButtonText',
        acceptsReturnKey: true,
        focusOnMouseOver: true,
        sound: 'select',
      },
    }],
  };
}

function pauseMenu(path) {
  const L = D2RMM.readJson(path);
  const table = pm_child(L, 'PauseTable');
  if (!table || !table.children) {
    console.warn('Skorbis Ingame Wiki: no PauseTable in ' + path + ' - button not added.');
    return;
  }
  const rowH = (table.fields && table.fields.rowHeight) || 140;
  const tableIndex = L.children.indexOf(table);

  // 1) D2RLoader's "Recreate Game" row (only if missing); widgets below the table move down one row.
  if (!pm_findButton(table, 'PausePanelMessage:RecreateGame')) {
    let at = table.children.findIndex((r) => r.name === 'Row Return to Game');
    if (at < 0) at = table.children.length;
    const recreate = pauseRow('Row Recreate Game', 'RecreateGame',
      '@d2rloader:D2RLoaderRecreateGame', 'PausePanelMessage:RecreateGame');
    recreate.children[0].fields.pressLabelOffset = [0, 0]; // exactly the loader's own button
    recreate.children[0].fields.sound = 'cursor_select';
    table.children.splice(at, 0, recreate);
    L.children.slice(tableIndex + 1).forEach((w) => {
      const a = w.fields && w.fields.anchor;
      if (a && a.y === 0.5) pm_shiftY(w, rowH);
    });
  }

  // 2) An older UI Bundle's Wiki button: open our pages from it (one button).
  let old = null;
  for (const w of L.children) {
    let b;
    while ((b = pm_findButton(w, WIKI_OPEN_OLD))) { b.fields.onClickMessage = WIKI_OPEN; old = b; }
  }
  if (old) console.log('Skorbis Ingame Wiki: the Skorbis UI Bundle\'s old Wiki button in ' + path + ' now opens this Wiki.');

  // 3) The Wiki button (once).
  if (L.children.some((w) => pm_findButton(w, WIKI_OPEN))) return D2RMM.writeJson(path, L);
  const wiki = pauseRow('Row Skorbis Wiki', 'SkorbisWiki', 'Wiki', WIKI_OPEN);
  const extra = pm_child(L, 'PauseTableExtra');
  if (extra && extra.children) {
    extra.children.push(wiki); // Loot Filter / Chronicle / Wiki
  } else {
    // Own divider + one-row table under the main table (same spacing as the loader's Loot Filter table).
    const bottom = table.fields.rect.y + table.children.length * rowH;
    const sep = {
      type: 'ImageWidget',
      name: 'SkorbisWiki Separator',
      fields: { rect: { x: -411, y: bottom + 9 }, anchor: { x: 0.5, y: 0.5 }, filename: 'PauseMenu\\Divider_Medium' },
    };
    const own = JSON.parse(JSON.stringify(table));
    own.name = 'SkorbisWikiTable';
    own.fields.rect.y = bottom + 35;
    own.children = [wiki];
    L.children.splice(tableIndex + 1, 0, sep, own);
  }
  D2RMM.writeJson(path, L);
}

// ---- with a controller: the same button in the controller's pause menus ----
// They have one button under the other instead of a table, and D2RLoader ships its own copies of them too: its bigger picture, a smaller
// step and "Recreate Game". D2RMM reads the game's files, so all of that is made again here, as in the loader's copies (1.4.2), and one more
// button at the end. The game's own files for mouse and keyboard are not touched by it. 
// The button is there only together with a Skorbis UI Bundle whose plugin turns the pages, scrolls and closes the Wiki with a controller.
// Without it a player would open the Wiki and could not leave it.
// The version number alone can not tell: the numbers of the bundles were counted anew once, so UI 0.11.0 is newer than UI 0.15.1. Asked is an option
// only the newer data mod has. D2RMM keeps the options a player had when another version of a mod is put in, so after a way back to the old 0.15.1 the
// option is still there: that number is named here (and no new UI Bundle may ever get it).
// 0.17 is the old count: these had the controller part, some of them before the option.
function padPlugin() {
  if (typeof D2RMM.getModList !== 'function') return false;
  const ui = D2RMM.getModList().find((m) => m.name === 'Skorbis UI Bundle');
  if (!ui || /^0\.15\.1(?!\d)/.test(ui.version || '')) return false;
  return 'chronicleTab' in (ui.config || {}) || /^0\.17\./.test(ui.version || '');
}
const PAUSE_PAD = {
  files: ['global\\ui\\layouts\\controller\\pauselayouthd.json', 'global\\ui\\layouts\\controller\\pauselayoutgardenhd.json'],
  x: 584, scale: 0.94,
  // [y of the first button, step] by the number of buttons: up to 7 as the loader has them, 8 closer together
  places: (count) => (count <= 6 ? [383, 128] : count === 7 ? [255, 128] : [232, 115]),
};
function pauseMenuPad(path) {
  const L = D2RMM.readJson(path);
  const isButton = (c) => c && c.type === 'ButtonWidget' && c.fields && c.fields.rect;
  const buttons = (L.children || []).filter(isButton);
  const exit = buttons.findIndex((b) => b.fields.onClickMessage === 'PausePanelMessage:ExitGame');
  if (exit < 0 || buttons.length > 7) {
    console.warn('Skorbis Ingame Wiki: another mod changed ' + path + ' - no button with a controller.');
    return;
  }
  if (buttons.some((b) => b.fields.onClickMessage === WIKI_OPEN)) return;
  const like = (name, text, message) => {
    const b = JSON.parse(JSON.stringify(buttons[exit]));
    b.name = name;
    Object.assign(b.fields, { textString: text, onClickMessage: message });
    return b;
  };
  if (!buttons.some((b) => b.fields.onClickMessage === 'PausePanelMessage:RecreateGame')) {
    buttons.splice(exit + 1, 0, like('RecreateGame', '@d2rloader:D2RLoaderRecreateGame', 'PausePanelMessage:RecreateGame'));
  }
  buttons.push(like('SkorbisWiki', 'Wiki', WIKI_OPEN));
  const [top, step] = PAUSE_PAD.places(buttons.length);
  buttons.forEach((b, i) => {
    b.fields.rect = { x: PAUSE_PAD.x, y: top + step * i, scale: PAUSE_PAD.scale };
    b.fields.navigation = {};
    if (i > 0) b.fields.navigation.up = { name: buttons[i - 1].name };
    if (i + 1 < buttons.length) b.fields.navigation.down = { name: buttons[i + 1].name };
  });
  const others = L.children.filter((c) => !isButton(c));
  others.filter((c) => /^EscapeOptionsBG/.test(c.name || '')).forEach((bg) => {
    bg.fields.rect = { x: 54, y: 42, scale: 0.94 };
    bg.fields.filename = 'D2RLoader/Controller/PauseOptionsBG';
  });
  L.children = others.concat(buttons);
  D2RMM.writeJson(path, L);
}

// the Wiki's art: tabs, picture frames, cube signs, notches (the scroll bar handles are copied in main.js, only the heights used)
const WIKI_ART = ['bandbar', 'cubearrow', 'cubeplus', 'cubeportal', 'eth_blade', 'eth_broad_axe', 'eth_glaive', 'eth_shadowkiller',
  'grid_1x1', 'grid_1x2', 'grid_1x3', 'grid_1x4', 'grid_2x1', 'grid_2x2', 'grid_2x3', 'grid_2x4', 'notchgold',
  'subtab', 'subtab2', 'subtab2active', 'subtabactive', 'thirdtab', 'thirdtabactive', 'toptab', 'toptabbtn'];

// the root page (opens the first tab), the art and the pause menu button
function wikiRootAndButton() {
  D2RMM.copyFile(LAYOUT_DIR + 'skorbiswikihd.json', LAYOUT_DIR + 'skorbiswikihd.json', true);
  for (const a of WIKI_ART) for (const e of ['.sprite', '.lowend.sprite']) D2RMM.copyFile(ART_DIR + a + e, ART_DIR + a + e, true);
  PAUSE_FILES.forEach(pauseMenu);
  if (!padPlugin()) { console.log('Skorbis Ingame Wiki: no Wiki button with a controller, that needs the Skorbis UI Bundle of Skorbis Suite 0.2.0 or newer.'); return; }
  D2RMM.copyFile(PAD_DIR + 'skorbiswikihd.json', PAD_DIR + 'skorbiswikihd.json', true);
  PAUSE_PAD.files.forEach(pauseMenuPad);
}
