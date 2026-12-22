// ---------- affixes.js: unique / set / gem / crafting / magic affix lines ----------
// Affix lines, run on Finkster's formatter (finkster.js) instead of a vm.
// FK = finkster_run() result: skillFile, propFile (with Finkster's tooltip changes), formatAffixes.
// Result = items_affixes (an object).

// Skorbis' decision: a property code that gives no text (another mod's new code without a properties.txt
// *Tooltip, or a code properties.txt does not have) is NOT dropped on the unique / set / gem lines: it becomes a grey
// "code: value" line (UNKNOWN_MARK in front = the page draws it grey) + one D2RMM log warning per code.
// Codes that already give no text on vanilla 3.4 stay hidden (AFX_SILENT), so the vanilla pages do not change.
const UNKNOWN_MARK = '⁣';
// found with tools/run_offline.js on vanilla 3.4.95032 (2026-12-04): the game shows no line for these.
// The property GROUPS (magdam-rand, roguesbow-affix1, <Name>-AffixN; propertygroups.txt) are drawn by group_lines() in
// pages_uniques.js ("One of the following:") - silent here only so they get no second, grey line.
// res-all-max is not silent: expanded into the four res-*-max codes = the game's four lines (in-game
// check 2026-12-04: Darkglow "+5% to Maximum Poison / Cold / Lightning / Fire Resist").
const AFX_SILENT = new Set(['state', 'fade', 'bloody', 'cold-len', 'roguesbow-affix1', 'magdam-rand']
  .concat(...['Gelid', 'Incendiary', 'Magnetic', 'Virulent', 'Breaching', 'Mystical'].map(n => [1, 2, 3, 4, 5, 6].map(i => `${n}-Affix${i}`))));
const AFX_UNKNOWN = {};          // code -> [item names]
function unknown_text(a) {
  const s = v => (v === undefined || v === null) ? '' : String(v).trim();
  const lo = s(a.min), hi = s(a.max), par = s(a.param);
  const v = lo && hi && lo !== hi ? lo + '-' + hi : (lo || hi);
  return a.code + ': ' + ([v, par && (v ? '(' + par + ')' : par)].filter(x => x).join(' ') || '-');
}
function report_unknown_codes() {
  for (const c of Object.keys(AFX_UNKNOWN)) {
    const ns = AFX_UNKNOWN[c].filter((n, i, l) => l.indexOf(n) === i);
    const list = ns.slice(0, 8).join(', ') + (ns.length > 8 ? ` and ${ns.length - 8} more` : '');
    console.warn(`Skorbis Ingame Wiki: property code "${c}" has no tooltip text (properties.txt *Tooltip) - shown as a grey "${c}: value" line on: ${list}`);
  }
}
function build_affixes(FK) {
  const skillFile = FK.skillFile, propFile = FK.propFile, formatAffixes = FK.formatAffixes;
  // skill ids -> skill names for every skill-carrying property (Finkster converts only skill/gethit-skill/aura/charged)
  const SK={}; skillFile.rows.forEach(r=>{ SK[r['*Id']]=r['skill']; });
  const SKCODES=['hit-skill','att-skill','kill-skill','death-skill','levelup-skill','gethit-skill','charged','aura','skill','oskill'];
  function fix(g){ g.forEach(a=>{ if(SKCODES.includes(a.code) && /^[0-9]+$/.test(String(a.param)) && SK[a.param]) a.param=SK[a.param]; if(SKILLNAME[a.param]) a.param=SKILLNAME[a.param]; }); return g; }
  // ---- formatter for uniques/sets: keeps EVERY property, game order (itemstatcost descpriority), game-style merges ----
  const PROP={}; propFile.rows.forEach(r=>{ PROP[r.code]=r; });
  const PRI={}; tsvFile('itemstatcost').rows.forEach(r=>{ PRI[r.Stat]=+(r.descpriority||0); });
  const STATFIX={'dmg%':'item_maxdamage_percent','dmg-max':'maxdamage','dmg-min':'mindamage','indestruct':'item_indesctructible'};
  function pri(a){ const p=PROP[a.pcode||a.code]; const st=STATFIX[a.code]||(p&&p.stat1)||''; return PRI[st]||0; }
  const CUSTOM={'skilltab-war':a=>'+'+a.min+' to a Random Warlock Skill Tab',
    'randclassskill':a=>'+'+(PROP['randclassskill'].val1||3)+' to Random Class Skill Levels',
    'red-dmg%':a=>(+a.max<0)?'Physical Damage Received Increased by '+(-a.max==-a.min?-a.max:(-a.max)+'-'+(-a.min))+'%':null};
  const SKILLNAME={'DiabWall':'Firestorm'};
  // Finkster's mod.js predates the Warlock: no class name ("undefined only") and no names for skill tabs 21-23.
  // tab = class*3 + tab-1 (charstats.txt StrSkillTab1..3): Warlock 21 Demon, 22 Eldritch, 23 Chaos (item-modifiers StrSklTabItem24/22/23)
  const WARTAB={21:'Demon Skills',22:'Eldritch Skills',23:'Chaos Skills'};
  const CLASSN={ama:'Amazon',ass:'Assassin',nec:'Necromancer',bar:'Barbarian',sor:'Sorceress',pal:'Paladin',dru:'Druid',war:'Warlock'};
  const SKROW={}, SKROW_ID={}; tsvFile('skills').rows.forEach(r=>{ if(r.skill) SKROW[r.skill.toLowerCase()]=r; SKROW_ID[+r['*Id']]=r; });
  CUSTOM['skilltab']=a=>WARTAB[+a.param]?'+'+(a.min==a.max?a.min:a.min+'-'+a.max)+' to '+WARTAB[+a.param]+' (Warlock Only)':null;
  CUSTOM['skill-rand']=a=>'+'+a.param+' to a Random '+(CLASSN[(SKROW_ID[+a.min]||{}).charclass]||'Class')+' Skill';
  function merge(g){
    // res-all-max = four stats in properties.txt; the game shows four lines (sorted by descpriority below)
    g=[].concat(...g.map(a=>a.code=='res-all-max'?['res-pois-max','res-cold-max','res-ltng-max','res-fire-max'].map(c=>Object.assign({},a,{code:c})):[a]));
    const by=c=>g.filter(a=>a.code==c);
    const same=cs=>{ const xs=cs.map(c=>by(c)); if(xs.some(x=>x.length!=1)) return null;
      const a=xs[0][0]; return xs.every(x=>x[0].min==a.min && x[0].max==a.max) ? a : null; };
    let a=same(['str','dex','vit','enr']);
    if(a){ g=g.filter(x=>!['str','dex','vit','enr'].includes(x.code)); g.push({code:'all-stats',param:'',min:a.min,max:a.max}); }
    a=same(['res-fire','res-cold','res-ltng','res-pois']);
    if(a){ g=g.filter(x=>!['res-fire','res-cold','res-ltng','res-pois'].includes(x.code)); g.push({code:'res-all',param:'',min:a.min,max:a.max}); }
    return g; }
  const SAVEBITS={}; tsvFile('itemstatcost').rows.forEach(r=>{ if(r.Stat) SAVEBITS[r.Stat.toLowerCase()]=+(r['Save Bits']||0); });
  function perlevel(a){            // "+# to Life (Based on Character Level)" -> "+(1-148) to Life (+1.5 per Character Level)"
    const p=PROP[a.code]; if(!p || !a.code.includes('/lvl')) return null;
    const m=/#\/(\d+)/.exec(p['*Parameter']||''); const div=m?+m[1]:8; const v=+(a.param||a.min);   // Griswold's Valor puts the value in min/max, not param
    // the game keeps the per-level value in the stat's Save Bits (itemstatcost.txt) -> a bigger table value is cut
    // (3.4 Swordguard ac/lvl 64 with 6 bits = 63 -> 779 Defense at level 99, as in game)
    const sb=SAVEBITS[(p.stat1||'').toLowerCase()]; const vv=(sb>0 && v>(1<<sb)-1)?(1<<sb)-1:v;
    const lo=Math.floor(vv/div), hi=Math.floor(vv*99/div);
    if(!p['*Tooltip']) return null;
    const inc=vv/div, pct=p['*Tooltip'].includes('#%')?'%':'';   // exact increment, e.g. 1.5 or 0.375
    let tt=p['*Tooltip']; if(!tt.includes('#')) tt=tt.replace(/^Absorbs /,'Absorbs # ');      // "Absorbs Cold Damage" has no number
    return tt.replace('#','('+lo+'-'+hi+')').replace('(Based on Character Level)','(+'+inc+pct+' per Character Level)'); }
  function tidy(t,a){
    if(!a.min && !a.max && a.param && /(^|\s)\+ /.test(t)) t=t.replace(/(^|\s)\+ /,'$1+'+a.param+' ');   // value written in par instead of min/max (Warlord's Lust 'att' 25)
    if(a.code=='dmg-pois' && +a.param>0){ const L=+a.param, lo=Math.round(+a.min*L/256), hi=Math.round(+a.max*L/256);   // game rounds the total, whole seconds
      t='Adds '+(lo==hi?lo:lo+'-'+hi)+' Poison Damage Over '+Math.floor(L/25)+' Seconds'; }
    if(a.code=='sock' && !a.min && !a.max && a.param) t='Socketed ('+a.param+')';   // sock with the count in par (The Ward, Griswold's Honor ...) gave "Socketed ()"
    if(a.code=='pierce-mag') t=t.replace('Enemy Fire Resistance','Enemy Magic Resistance');   // properties.txt has a copy-paste tooltip for pierce-mag
    t=t.replace(/\+?-(\d+)--(\d+)/,(m,x,y)=>'-'+y+' to -'+x);     // "+-90--70" -> "-70 to -90"
    if(a.code=='red-dmg%'||a.code=='red-dmg') t=t.replace('Damage Reduced by','Physical Damage Received Reduced by');
    if(t.includes('(undefined only)')){        // skill unknown to Finkster (Warlock skills, lower-case "feral rage"): name + class from skills.txt
      const r=SKROW[String(a.param).toLowerCase()];
      if(r){ const k=t.toLowerCase().indexOf(String(a.param).toLowerCase());
        if(k>=0) t=t.slice(0,k)+r.skill+t.slice(k+String(a.param).length);
        t=t.replace('(undefined only)','('+(CLASSN[r.charclass]||'?')+' only)'); } }
    // rolled values in brackets like the game's Ctrl view: "+(60-70)% Enhanced Damage". min-max of the "Adds x-y" damage
    // codes is the fixed damage, not a roll; per-level lines already carry their own brackets.
    const lo=+a.min, hi=+a.max;
    if(!DMGPAIR.has(a.code) && !a.code.includes('/lvl') && lo>=0 && hi>lo && !t.includes('('+lo+'-'+hi+')')) t=t.replace(lo+'-'+hi,'('+lo+'-'+hi+')');
    return t; }
  const DMGPAIR=new Set(['dmg-fire','dmg-cold','dmg-ltng','dmg-pois','dmg-mag','dmg-norm','dmg-throw']);
  // element damage given as separate min / max (/ len) codes -> ONE line like the game: "Adds 6-8 Fire Damage",
  // "Adds 6-(20-40) Fire Damage" (rolled bound in brackets), poison "Adds 38 Poison Damage Over 3 Seconds" (game rounding).
  // Only when both min and max exist (Cathan's Rule has fire-max alone -> stays "+10 to Maximum Fire Damage").
  const ELN={fire:'Fire',ltng:'Lightning',cold:'Cold',pois:'Poison'};
  function elem(g){
    for(const e of Object.keys(ELN)){
      const mn=g.find(a=>a.code==e+'-min'), mx=g.find(a=>a.code==e+'-max'), ln=g.find(a=>a.code==e+'-len');
      if(!mn || !mx) continue;
      const L=ln?+(ln.min||ln.param):0;
      const val=v=>e=='pois'&&L?Math.round(+v*L/256):+v;
      const b=a=>{ const lo=val(a.min||a.param), hi=val(a.max||a.min||a.param); return lo==hi?String(lo):'('+lo+'-'+hi+')'; };
      const lo=b(mn), hi=b(mx);
      let t='Adds '+(lo==hi?lo:lo+'-'+hi)+' '+ELN[e]+' Damage';
      if(e=='pois' && L) t+=' Over '+Math.floor(L/25)+' Seconds';
      g=g.filter(a=>![mn,mx,ln].includes(a)); g.push({code:'_elem',pcode:e+'-min',param:'1',min:'',max:'',text:t}); }
    return g; }
  CUSTOM['_elem']=a=>a.text;
  // "howl" is stored in 1/128 (properties.txt "%/128", itemstatcost descfunc 5) -> the game shows floor(v*100/128) as a whole number;
  // Finkster kept the decimals and only the min ("Flee 3.90625%" for the Hit Power Amulet's 5-15)
  CUSTOM['howl']=a=>{ const f=v=>Math.floor(+v*100/128); const lo=f(a.min), hi=f(a.max||a.min); return 'Hit Causes Monster to Flee '+(lo==hi?lo:'('+lo+'-'+hi+')')+'%'; };
  // who = item / affix / recipe name for the unknown-code warning (magic affixes + crafting too); null = drop such a code silently
  function fmtU(g,who){
    g=elem(merge(fix(g))).filter(a=>a.code!='ethereal' && a.code!='dur' && !a.code.startsWith('*') && !(+a.min===0 && +a.max===0 && !a.param));
    const out=g.map(a=>{ let pl=CUSTOM[a.code]?CUSTOM[a.code](a):null; if(pl===null) pl=perlevel(a); const t=pl!==null?pl:(formatAffixes([Object.assign({},a)])[0]||'');
      const tt=tidy(t,a);
      if(!tt && who && !AFX_SILENT.has(a.code)){ (AFX_UNKNOWN[a.code]=AFX_UNKNOWN[a.code]||[]).push(who); return {t:UNKNOWN_MARK+unknown_text(a),p:pri(a),code:a.code}; }
      return {t:tt,p:pri(a),code:a.code}; }).filter(x=>x.t);
    out.sort((x,y)=>y.p-x.p); return out.map(x=>x.t); }
  function props(row,n,pre){ const g=[]; pre=pre||'';
    for(let i=1;i<=n;i++){ const c=row[pre+'prop'+i]; if(c && c!=''){ const cc=(!PROP[c] && PROP[c.toLowerCase()])?c.toLowerCase():c; g.push({code:cc,param:row[pre+'par'+i],min:row[pre+'min'+i],max:row[pre+'max'+i]}); } }
    return g; }
  function fmt(row,n){ return fmtU(props(row,n),row.index); }
  const u=tsvFile('uniqueitems').rows.filter(r=>r.code && r.disabled!='1' && (r.spawnable=='1' || r.index.startsWith('Crafted ') || r.code=='cjw'));   // + RotW Renewed sunder charms (crafted) and Colossal Jewels (dropped by the enhanced Ancients)
  const uniques=u.map(r=>({name:r.index,code:r.code,lvl:r.lvl,lvlreq:r['lvl req'],affix:fmt(r,12),props:props(r,12)}));
  const s=tsvFile('setitems').rows.filter(r=>r.item && r.disabled!='1');
  const sets=s.map(r=>{ const parts={}; // partial bonuses aprop1a..5b: shown per number of items worn
      const extra=[]; for(let i=1;i<=5;i++){ for(const ab of ['a','b']){ const c=r['aprop'+i+ab]; if(c) extra.push({n:i+1,g:fix([{code:c,param:r['apar'+i+ab],min:r['amin'+i+ab],max:r['amax'+i+ab]}])}); } }
      return {name:r.index,set:r.set,code:r.item,lvl:r.lvl,lvlreq:r['lvl req'],affix:fmt(r,9),props:props(r,9),
              partial:extra.map(e=>({n:e.n,text:fmtU(e.g,r.index)}))}; });
  const st=tsvFile('sets').rows.filter(r=>r.index && r.index!='Expansion');
  const sets_info=st.map(r=>{ const p=[]; for(let i=2;i<=5;i++) for(const ab of ['a','b']){ const c=r['PCode'+i+ab]; if(c) p.push({n:i,g:fix([{code:c,param:r['PParam'+i+ab],min:r['PMin'+i+ab],max:r['PMax'+i+ab]}])}); }
      const f=[]; for(let i=1;i<=8;i++){ const c=r['FCode'+i]; if(c) f.push({code:c,param:r['FParam'+i],min:r['FMin'+i],max:r['FMax'+i]}); }
      return {name:r.index,version:r.version,uiclass:r.UIClass,
        partial:p.map(e=>({n:e.n,text:fmtU(e.g,r.index)})),
        full:fmtU(f,r.index)}; });
  // socketables (gems.txt): what a rune / gem gives in weapons, helms + armor, shields
  const gm=(r,slot)=>{ let g=[]; for(let i=1;i<=3;i++){ const c=r[slot+'Mod'+i+'Code']; if(c) g.push({code:c,param:r[slot+'Mod'+i+'Param'],min:r[slot+'Mod'+i+'Min'],max:r[slot+'Mod'+i+'Max']}); }
      // gems give element damage as separate min / max / length codes -> one "Adds x-y <Element> Damage" line like the game
      for(const [e,dm] of [['fire','dmg-fire'],['ltng','dmg-ltng'],['cold','dmg-cold'],['pois','dmg-pois']]){
        const mn=g.find(a=>a.code==e+'-min'), mx=g.find(a=>a.code==e+'-max'), ln=g.find(a=>a.code==e+'-len');
        if(mn && mx){ g=g.filter(a=>![mn,mx,ln].includes(a)); g.push({code:dm,param:ln?ln.min:'',min:mn.min,max:mx.min}); } }
      return fmtU(g,r.name); };
  const gems=tsvFile('gems').rows.filter(r=>r.code).map(r=>({name:r.name,code:r.code,weapon:gm(r,'weapon'),helm:gm(r,'helm'),shield:gm(r,'shield')}));
  // crafting recipes (cubemain rows with output "usetype,crf"): fixed bonuses "mod 1..5" in the same game format
  const crafting=tsvFile('cubemain').rows.filter(r=>r.enabled=='1' && /crf/.test(r.output)).map(r=>{ const g=[];
      for(let i=1;i<=5;i++){ const c=r['mod '+i]; if(c) g.push({code:c,param:r['mod '+i+' param'],min:r['mod '+i+' min'],max:r['mod '+i+' max']}); }
      const ins=[]; for(let i=1;i<=7;i++){ const v=(r['input '+i]||'').replace(/"/g,''); if(v) ins.push(v); }
      return {description:r.description,inputs:ins,mods:fmtU(g,'recipe '+r.description)}; });   // unknown code = grey line + warning
  // magic prefixes / suffixes (Affixes tab): every row with its index, mods in the same game format
  const mag=f=>tsvFile(f).rows.map((r,i)=>{ const g=[];
      for(let k=1;k<=3;k++){ const c=r['mod'+k+'code']; if(c) g.push({code:c,param:r['mod'+k+'param'],min:r['mod'+k+'min'],max:r['mod'+k+'max']}); }
      return {i,name:r.Name,mods:r.spawnable=='1'?fmtU(g,'affix '+r.Name):[],codes:g.map(a=>a.code)}; });   // unknown code = grey line + warning
  const magic={prefix:mag('magicprefix'),suffix:mag('magicsuffix')};
  return {uniques,sets,sets_info,gems,crafting,magic};
}
