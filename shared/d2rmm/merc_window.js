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
