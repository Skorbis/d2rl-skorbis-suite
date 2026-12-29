// ---------- main.js: what the mod does on Install ----------
// Reads the tables as the mods ABOVE this one left them and writes the Wiki pages into its own layout folder
// (global\ui\layouts\skorbis-ingame-wiki\, no plugin needed), plus the root page, the art and the pause menu button.
// Tabs: Items (33 pages), Recipes (18), Characters (5) + Mercenaries (17), Affixes (17), World (9).
const _t0 = Date.now();
const FK = finkster_run(finkster_d2rmm(), { simple: false, level: 'dis' });
const AFX = build_affixes(FK);
report_unknown_codes();
if (typeof WIKI_DEBUG !== 'undefined') WIKI_DEBUG.affixes = AFX;      // tools/run_offline.js only
// each tab in its own try - a table another mod changed in a way the Wiki does not expect stops only that part
// (D2RMM log error; its pages not written yet are missing, their tabs do nothing), never the other tabs.
const _tab = (what, f) => { try { f(); } catch (e) { console.error(`Skorbis Ingame Wiki: ${what} stopped - pages not written yet are missing (${e && e.message ? e.message : e})`); } };
_tab('Pause menu button + root page', wikiRootAndButton);
_tab('Weapon / Equipment Bases', build_bases);
init_items(AFX);
_tab('Unique items', build_uniques);
_tab('Sets', build_sets);
_tab('Runewords', build_runewords);
_tab('Miscellaneous items', build_misc);
_tab('Affixes tab', () => build_affix_pages(AFX));
_tab('Recipes tab', build_recipe_pages);
_tab('Characters tab', build_character_pages);
_tab('World tab', build_world_pages);
_tab('Mercenaries tab', build_mercenary_pages);
report_pictures();
if (padPlugin()) _tab('Page list for a controller', () => D2RMM.writeTxt(PAD_DIR + 'pages.txt', PAD_PAGES.join('\n') + '\n'));
SkorbisLargeFont.finish();
tabs_with_controller();
// the handle pictures the pages use (made by tools/make_scrollhandle_sprites.py, shipped with this mod)
const HANDLE_ART = ART_DIR + 'scrollhandle';
_tab('Scroll bar handles', () => { for (const h of Object.keys(HANDLES_USED)) for (const e of ['.sprite', '.lowend.sprite']) D2RMM.copyFile(HANDLE_ART + h + e, HANDLE_ART + h + e, true); });
console.log('Skorbis Ingame Wiki ' + WIKI_VERSION + ': wrote ' + WRITTEN.length + ' pages in ' + (Date.now() - _t0) + ' ms');
