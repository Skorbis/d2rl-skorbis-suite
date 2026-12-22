// ---------- pause_menu.js: the "Wiki" button in both pause menus + the Wiki's root page ----------
// D2RMM reads the VANILLA pause layouts, but D2RLoader ships its own copies (with "Recreate Game") in d2rloader.mpq;
// our file replaces the loader's copy, so we put that row back when it is missing.
// An older Skorbis UI Bundle (0.12.0 and older) adds its own Wiki row (message ...skorbis-ui-bundle/SkorbisWiki): we point that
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

// the Wiki's art: tabs, picture frames, cube signs, notches (the scroll bar handles are copied in main.js, only the heights used)
const WIKI_ART = ['bandbar', 'cubearrow', 'cubeplus', 'cubeportal', 'eth_blade', 'eth_broad_axe', 'eth_glaive', 'eth_shadowkiller',
  'grid_1x1', 'grid_1x2', 'grid_1x3', 'grid_1x4', 'grid_2x1', 'grid_2x2', 'grid_2x3', 'grid_2x4', 'notchgold',
  'subtab', 'subtab2', 'subtab2active', 'subtabactive', 'thirdtab', 'thirdtabactive', 'toptab', 'toptabbtn'];

// the root page (opens the first tab), the art and the pause menu button
function wikiRootAndButton() {
  D2RMM.copyFile(LAYOUT_DIR + 'skorbiswikihd.json', LAYOUT_DIR + 'skorbiswikihd.json', true);
  for (const a of WIKI_ART) for (const e of ['.sprite', '.lowend.sprite']) D2RMM.copyFile(ART_DIR + a + e, ART_DIR + a + e, true);
  PAUSE_FILES.forEach(pauseMenu);
}
