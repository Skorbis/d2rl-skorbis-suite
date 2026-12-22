// Copy green notch file for scrollbar
D2RMM.copyFile("hd", "hd", true);

const helpPanelFilename = "global\\ui\\layouts\\helppanelhd.json";
const helpPanelFile     = D2RMM.readJson(helpPanelFilename);

const runewordsFilename = "global\\excel\\runes.txt";
const runewordsFile     = D2RMM.readTsv(runewordsFilename);

const miscFilename = "global\\excel\\misc.txt";
const miscFile     = D2RMM.readTsv(miscFilename);

const propFilename = "global\\excel\\properties.txt";
const propFile     = D2RMM.readTsv(propFilename);

const skillFilename = "global\\excel\\skills.txt";
const skillFile     = D2RMM.readTsv(skillFilename);

const runesFilename = "global\\excel\\gems.txt";
const runesFile     = D2RMM.readTsv(runesFilename);

updatePropTooltips();
sortRunewords();

const runewords = getRunewords();

panelHeader();
panelRunewords();
panelTrailer();

D2RMM.writeJson(helpPanelFilename, helpPanelFile);

//const helpPanelFilenameController = "global\\ui\\layouts\\controller\\helppanelhd.json";
//const helpPanelFileController     = D2RMM.readJson(helpPanelFilenameController);

//helpPanelFileController.children = helpPanelFile.children;

//D2RMM.writeJson(helpPanelFilenameController, helpPanelFileController);


// Get number of runewords for each type to know where green notches should be placed in the scrollbar
// Get runeword information
function getRunewords() { 
    var numWeapons = 0;
    var numTorsos  = 0;
    var numHelmets = 0;
    var numShields = 0;
    
    var wepRunewords  = [];
    var bodyRunewords = [];
    var helmRunewords = [];
    var shldRunewords = [];
  
    runewordsFile.rows.forEach((row) => {
        var wepFlag  = 0;
        var bodyFlag = 0;
        var helmFlag = 0;
        var shldFlag = 0;
        
        var typesString = "";
        
        var wepRunewordAffixes  = [];
        var bodyRunewordAffixes = [];
        var helmRunewordAffixes = [];
        var shldRunewordAffixes = [];
        
        // Only use enabled runewords
        if (row["complete"] == 1) {
            for (let i = 1; i <= 6; i++) {
                const iType = "itype" + i;
                
                if (row[iType] == "tors") {
                    numTorsos  += 1;
                    bodyFlag    = 1;
                    typesString = typesString + "Body Armor, ";
                }
                else if (row[iType] == "helm") {
                    numHelmets += 1;
                    helmFlag    = 1;
                    typesString = typesString + "Helmets, ";
                }
                else if (row[iType] == "shld") {
                    if (!shldFlag) {
                        numShields += 1;
                    }
                    shldFlag    = 1;
                    typesString = typesString + "Shields, ";
                }
                else if (row[iType] == "pala") {
                    if (!shldFlag) {
                        numShields += 1;
                    }
                    shldFlag    = 1;
                    typesString = typesString + "Paladin Shields, ";
                }
                else if (row[iType] == "ashd") {
                    if (!shldFlag) {
                        numShields += 1;
                    }
                    shldFlag    = 1;
                    typesString = typesString + "Auric Shields, ";
                }
                else if (row[iType] == "grim") {
                    if (!shldFlag) {
                        numShields += 1;
                    }
                    shldFlag    = 1;
                    typesString = typesString + "Grimoires, ";
                }
                else if (row[iType] == "head") {
                    if (!shldFlag) {
                        numShields += 1;
                    }
                    shldFlag    = 1;
                    typesString = typesString + "Voodoo Heads, ";
                }
                else if (row[iType] != "") {
                    if (wepFlag == 0) {
                        numWeapons += 1;
                        wepFlag = 1;
                    }
                    
                    if (row[iType] == "miss") {
                        typesString = typesString + "Missile Weapons, ";
                    }
                    else if (row[iType] == "swor") {
                        typesString = typesString + "Swords, ";
                    }
                    else if (row[iType] == "axe") {
                        typesString = typesString + "Axes, ";
                    }
                    else if (row[iType] == "pole") {
                        typesString = typesString + "Polearms, ";
                    }
                    else if (row[iType] == "hamm") {
                        typesString = typesString + "Hammers, ";
                    }
                    else if (row[iType] == "mace") {
                        typesString = typesString + "Maces, ";
                    }
                    else if (row[iType] == "spea") {
                        typesString = typesString + "Spears, ";
                    }
                    else if (row[iType] == "h2h") {
                        typesString = typesString + "Claws, ";
                    }
                    else if (row[iType] == "scep") {
                        typesString = typesString + "Scepters, ";
                    }
                    else if (row[iType] == "staf") {
                        typesString = typesString + "Staves, ";
                    }
                    else if (row[iType] == "mele") {
                        typesString = typesString + "Melee Weapons, ";
                    }
                    else if (row[iType] == "weap") {
                        typesString = typesString + "Weapons, ";
                    }
                    else if (row[iType] == "knif") {
                        typesString = typesString + "Knives, ";
                    }
                    else if (row[iType] == "club") {
                        typesString = typesString + "Clubs, ";
                    }
                    else if (row[iType] == "wand") {
                        typesString = typesString + "Wands, ";
                    }
                    else {
                        typesString = typesString + "Unknown, ";
                    }
                }
            }
            
            // Remove trailing ", " from the string
            typesString = typesString.substring(0, typesString.length-2);
            
            const requirements = getReq(row["Rune1"], row["Rune2"], row["Rune3"], row["Rune4"], row["Rune5"], row["Rune6"]);
            
            if (wepFlag === 1) {
                for (let i = 1; i <= 7; i++) {
                    const code  = "T1Code" + i;
                    const param = "T1Param" + i;
                    const min   = "T1Min" + i;
                    const max   = "T1Max" + i;
                    
                    if (row[code] != "" && row[code] != "ethereal") { // Block ethereal, since Famine has an affix called "Ethereal" for some reason
                        wepRunewordAffixes.push({
                            "code":  row[code],
                            "param": row[param],
                            "min":   row[min],
                            "max":   row[max]
                        });
                    }
                }
                
                var weaponAffixes     = addRunes(wepRunewordAffixes, row["Rune1"], row["Rune2"], row["Rune3"], row["Rune4"], row["Rune5"], row["Rune6"], 0);
                weaponAffixes         = breakoutStatsResists(weaponAffixes);
                weaponAffixes         = reorderAffixes(weaponAffixes);
                const wepAffixStrings = formatAffixes(weaponAffixes);
            
                wepRunewords.push({
                    "name":    row["*Rune Name"],
                    "runes":   getRuneNames(row["Rune1"], row["Rune2"], row["Rune3"], row["Rune4"], row["Rune5"], row["Rune6"]),
                    "types":   typesString,
                    "level":   requirements[0],
                    "sockets": requirements[1],
                    "affix":   wepAffixStrings
                });
            }
            
            if (bodyFlag === 1) {
                for (let i = 1; i <= 7; i++) {
                    const code  = "T1Code" + i;
                    const param = "T1Param" + i;
                    const min   = "T1Min" + i;
                    const max   = "T1Max" + i;
                    
                    if (row[code] != "") {
                        bodyRunewordAffixes.push({
                            "code":  row[code],
                            "param": row[param],
                            "min":   row[min],
                            "max":   row[max]
                        });
                    }
                }
                
                var bodyAffixes       = addRunes(bodyRunewordAffixes, row["Rune1"], row["Rune2"], row["Rune3"], row["Rune4"], row["Rune5"], row["Rune6"], 1);
                bodyAffixes           = breakoutStatsResists(bodyAffixes);
                bodyAffixes           = reorderAffixes(bodyAffixes);
                const bodAffixStrings = formatAffixes(bodyAffixes);
                
                bodyRunewords.push({
                    "name":    row["*Rune Name"],
                    "runes":   getRuneNames(row["Rune1"], row["Rune2"], row["Rune3"], row["Rune4"], row["Rune5"], row["Rune6"]),
                    "types":   typesString,
                    "level":   requirements[0],
                    "sockets": requirements[1],
                    "affix":   bodAffixStrings
                });
            }
            
            if (helmFlag === 1) {
                for (let i = 1; i <= 7; i++) {
                    const code  = "T1Code" + i;
                    const param = "T1Param" + i;
                    const min   = "T1Min" + i;
                    const max   = "T1Max" + i;
                    
                    if (row[code] != "") {
                        helmRunewordAffixes.push({
                            "code":  row[code],
                            "param": row[param],
                            "min":   row[min],
                            "max":   row[max]
                        });
                    }
                }
                
                var helmAffixes        = addRunes(helmRunewordAffixes, row["Rune1"], row["Rune2"], row["Rune3"], row["Rune4"], row["Rune5"], row["Rune6"], 2);
                helmAffixes            = breakoutStatsResists(helmAffixes);
                helmAffixes            = reorderAffixes(helmAffixes);
                const helmAffixStrings = formatAffixes(helmAffixes);
                
                helmRunewords.push({
                    "name":    row["*Rune Name"],
                    "runes":   getRuneNames(row["Rune1"], row["Rune2"], row["Rune3"], row["Rune4"], row["Rune5"], row["Rune6"]),
                    "types":   typesString,
                    "level":   requirements[0],
                    "sockets": requirements[1],
                    "affix":   helmAffixStrings
                });
            }

            if (shldFlag === 1) {
                for (let i = 1; i <= 7; i++) {
                    const code  = "T1Code" + i;
                    const param = "T1Param" + i;
                    const min   = "T1Min" + i;
                    const max   = "T1Max" + i;
                    
                    if (row[code] != "") {
                        shldRunewordAffixes.push({
                            "code":  row[code],
                            "param": row[param],
                            "min":   row[min],
                            "max":   row[max]
                        });
                    }
                }
                
                var shieldAffixes      = addRunes(shldRunewordAffixes, row["Rune1"], row["Rune2"], row["Rune3"], row["Rune4"], row["Rune5"], row["Rune6"], 3);
                shieldAffixes          = breakoutStatsResists(shieldAffixes);
                shieldAffixes          = reorderAffixes(shieldAffixes);
                const shldAffixStrings = formatAffixes(shieldAffixes);
                
                shldRunewords.push({
                    "name":    row["*Rune Name"],
                    "runes":   getRuneNames(row["Rune1"], row["Rune2"], row["Rune3"], row["Rune4"], row["Rune5"], row["Rune6"]),
                    "types":   typesString,
                    "level":   requirements[0],
                    "sockets": requirements[1],
                    "affix":   shldAffixStrings
                });
            }
        }
    });

    return {
        numWeapons: numWeapons,
        numTorsos:  numTorsos,
        numHelmets: numHelmets,
        numShields: numShields,
        
        wepRunewords:  wepRunewords,
        bodyRunewords: bodyRunewords,
        helmRunewords: helmRunewords,
        shldRunewords: shldRunewords,
    };
}


// Put Panel information up to the point where the runewords info begins
function panelHeader() {
    
    // Shift green notch Y position in scrollbar depending on mode
    if (config.simple) {
        var armorNotchY  = 1050;
        var shieldNotchY = 1325;
        var HelmNotchY   = 1435;
    }
    else {
        var armorNotchY  = 1090;
        var shieldNotchY = 1325;
        var HelmNotchY   = 1435;
    }
    
    helpPanelFile.type = "HelpPanel";
    helpPanelFile.name = "HelpPanel";
    
    helpPanelFile.fields = {
        "priority": 300,
        "fitToParent": true
    }
    
    helpPanelFile.children = [
        {
            "type": "RectangleWidget", "name": "TransparentBG",
            "fields": {
                "fitToScreen": true,
                "color": [ 0.0, 0.0, 0.0, 0.0 ],
            },
            "children": [
                {
                    "type": "ClickCatcherWidget", "name": "catcher",
                    "fields": {
                        "fitToParent": true
                    }
                },
            ]
        },
        {
            "type": "ImageWidget", "name": "ScrollBarBackground",
            "fields": {
                "rect": {"x": 2800, "y": 350 },
                "filename": "PANEL\\AdvancedCharacterSheet\\AdvancedCharacterSheet_ScrollBar",
            },
        },
        {
            "type": "ScrollControllerWidget", "name": "ScrollController",
            "fields": {
                "rect": { "x": 2800, "y": 360, "width": 36, "height": 1233 },
                "upArrowFilepath": "",
                "downArrowFilepath": "",
                "barFilepath": "PANEL\\AdvancedCharacterSheet\\AdvancedCharacterSheet_ScrollIndicator",
                "viewName": "ScrollView",
            },
        },
        {
            "type": "ImageWidget", "name": "IndicatorArmor",
            "fields": {
                "rect": {"x": 2805, "y": armorNotchY },
                "filename": "PANEL\\options\\RunewordsScrollNotch",
            },
        },
        {
            "type": "ImageWidget", "name": "IndicatorShield",
            "fields": {
                "rect": {"x": 2805, "y": shieldNotchY },
                "filename": "PANEL\\options\\RunewordsScrollNotch",
            },
        },
        {
            "type": "ImageWidget", "name": "IndicatorHelmets",
            "fields": {
                "rect": {"x": 2805, "y": HelmNotchY },
                "filename": "PANEL\\options\\RunewordsScrollNotch",
            },
        },
        {
            "type": "Widget", "name": "CenterSection",
            "fields": {
                "anchor": { "x": 0.5, "y": 0.5 },
                "rect": { "x": -45, "y": -785 },
            },
            "children": [
                {
                    "type": "TextBoxWidget", "name": "Title",
                    "fields": {
                        "rect": { "x": 0, "y": -200 },
                        "text": "Runewords",
                        "style": {
                            "fontColor": "$FontColorGold",
                            "pointSize": "$ExtraLargeFontSize",
                            "alignment": { "v": "center", "h": "center" }
                        }
                    }
                },
                {
                    "type": "ScrollViewWidget", "name": "ScrollView",
                    "fields": {
                        "rect": { "x": -850, "y": -100, "width": 1800, "height": 1600 },
                        "scrollControllerName": "ScrollController",
                    },
                    "children": [
                        {
                            "type": "TextBoxWidget", "name": "Category",
                            "fields": {
                                "rect": { "x": 850, "y": 50 },
                                "text": "Weapons",
                                "style": {
                                    "fontColor": "$FontColorGold",
                                    "pointSize": "$ExtraLargeFontSize",
                                    "alignment": { "v": "center", "h": "center" }
                                }
                            }
                        },
                    ]
                }
            ]
        }
    ]                        
}




function panelRunewords() {
    var namePosY  = 150;
    var affixPosY = 200;
    var index     = 0;   // Use this high level index to keep track of how many runeword-level children we have
    
    // WEAPONS
    for (let i = 0; i < runewords.numWeapons; i++) {
        affixPosY = 200;
        
        helpPanelFile.children[6].children[1].children = [
            ...helpPanelFile.children[6].children[1].children,
            {
                "type": "TextBoxWidget", "name": "RunewordName",
                "fields": {
                    "rect": { "x": 850, "y": namePosY },
                    "text": runewords.wepRunewords[i].name,
                    "style": {
                        "fontColor": "$FontColorGold",
                        "pointSize": "$MediumFontSize",
                        "alignment": { "v": "center", "h": "center" }
                    }
                },
                "children": [
                    {
                        "type": "TextBoxWidget", "name": "RunewordBases",
                        "fields": {
                            "rect": { "x": 0, "y": 50 },
                            "text": runewords.wepRunewords[i].types,
                            "style": {
                                "fontColor": "$FontColorGrey",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        },
                    },
                    {
                        "type": "TextBoxWidget", "name": "Runeword",
                        "fields": {
                            "rect": { "x": 0, "y": 100 },
                            "text": runewords.wepRunewords[i].runes,
                            "style": {
                                "fontColor": "$FontColorGold",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        },
                    },
                    {
                        "type": "TextBoxWidget", "name": "Level",
                        "fields": {
                            "rect": { "x": 0, "y": 150 },
                            "text": "Required Level: " + runewords.wepRunewords[i].level,
                            "style": {
                                "fontColor": "$FontColorWhite",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        }
                    },
                ]
            }
        ]
        
        index++;
        
        // Display runeword affixes when simplified mode is off
        if (!config.simple) {
            for (let y = 0; y < runewords.wepRunewords[i].affix.length; y++) {
                helpPanelFile.children[6].children[1].children[i+1].children = [
                    ...helpPanelFile.children[6].children[1].children[i+1].children,
                    {
                        "type": "TextBoxWidget", "name": "RunewordAffix",
                        "fields": {
                            "rect": { "x": 0, "y": affixPosY },
                            "text": runewords.wepRunewords[i].affix[y],
                            "style": {
                                "fontColor": "$FontColorBlue",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        }
                    },
                ]
                
                affixPosY += 50;
            }
            
            helpPanelFile.children[6].children[1].children[i+1].children = [
                ...helpPanelFile.children[6].children[1].children[i+1].children,
                {
                    "type": "TextBoxWidget", "name": "RunewordAffix",
                    "fields": {
                        "rect": { "x": 0, "y": affixPosY },
                        "text": "socketed (" + runewords.wepRunewords[i].sockets + ")",
                        "style": {
                            "fontColor": "$FontColorBlue",
                            "pointSize": "$MediumFontSize",
                            "alignment": { "v": "center", "h": "center" }
                        }
                    }
                },
            ]
            
            affixPosY += 50;
        }
        
        namePosY = namePosY + affixPosY + 50;
    }
    
    helpPanelFile.children[6].children[1].children = [
        ...helpPanelFile.children[6].children[1].children,
        {
            "type": "TextBoxWidget", "name": "Category",
            "fields": {
                "rect": { "x": 850, "y": namePosY },
                "text": "Body Armor",
                "style": {
                    "fontColor": "$FontColorGold",
                    "pointSize": "$ExtraLargeFontSize",
                    "alignment": { "v": "center", "h": "center" }
                }
            }
        },
    ]
    
    namePosY = namePosY + 100;
    index++;
    
    
    // BODY ARMORS
    for (let i = 0; i < runewords.numTorsos; i++) {
        affixPosY = 200;
        
        helpPanelFile.children[6].children[1].children = [
            ...helpPanelFile.children[6].children[1].children,
            {
                "type": "TextBoxWidget", "name": "RunewordName",
                "fields": {
                    "rect": { "x": 850, "y": namePosY },
                    "text": runewords.bodyRunewords[i].name,
                    "style": {
                        "fontColor": "$FontColorGold",
                        "pointSize": "$MediumFontSize",
                        "alignment": { "v": "center", "h": "center" }
                    }
                },
                "children": [
                    {
                        "type": "TextBoxWidget", "name": "RunewordBases",
                        "fields": {
                            "rect": { "x": 0, "y": 50 },
                            "text": runewords.bodyRunewords[i].types,
                            "style": {
                                "fontColor": "$FontColorGrey",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        },
                    },
                    {
                        "type": "TextBoxWidget", "name": "Runeword",
                        "fields": {
                            "rect": { "x": 0, "y": 100 },
                            "text": runewords.bodyRunewords[i].runes,
                            "style": {
                                "fontColor": "$FontColorGold",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        },
                    },
                    {
                        "type": "TextBoxWidget", "name": "Level",
                        "fields": {
                            "rect": { "x": 0, "y": 150 },
                            "text": "Required Level: " + runewords.bodyRunewords[i].level,
                            "style": {
                                "fontColor": "$FontColorWhite",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        }
                    },
                ]
            }
        ]
        
        index++;
        
        // Display runeword affixes when simplified mode is off
        if (!config.simple) {
            for (let y = 0; y < runewords.bodyRunewords[i].affix.length; y++) {
                helpPanelFile.children[6].children[1].children[index].children = [
                    ...helpPanelFile.children[6].children[1].children[index].children,
                    {
                        "type": "TextBoxWidget", "name": "RunewordAffix",
                        "fields": {
                            "rect": { "x": 0, "y": affixPosY },
                            "text": runewords.bodyRunewords[i].affix[y],
                            "style": {
                                "fontColor": "$FontColorBlue",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        }
                    },
                ]
                
                affixPosY += 50;
            }
            
            helpPanelFile.children[6].children[1].children[index].children = [
                ...helpPanelFile.children[6].children[1].children[index].children,
                {
                    "type": "TextBoxWidget", "name": "RunewordAffix",
                    "fields": {
                        "rect": { "x": 0, "y": affixPosY },
                        "text": "socketed (" + runewords.bodyRunewords[i].sockets + ")",
                        "style": {
                            "fontColor": "$FontColorBlue",
                            "pointSize": "$MediumFontSize",
                            "alignment": { "v": "center", "h": "center" }
                        }
                    }
                },
            ]
            
            affixPosY += 50;
        }
        
        namePosY = namePosY + affixPosY + 50;
    }
    
    
    helpPanelFile.children[6].children[1].children = [
        ...helpPanelFile.children[6].children[1].children,
        {
            "type": "TextBoxWidget", "name": "Category",
            "fields": {
                "rect": { "x": 850, "y": namePosY },
                "text": "Shields",
                "style": {
                    "fontColor": "$FontColorGold",
                    "pointSize": "$ExtraLargeFontSize",
                    "alignment": { "v": "center", "h": "center" }
                }
            }
        },
    ]
    
    namePosY = namePosY + 100;
    index++;
    
    
    // SHIELDS
    for (let i = 0; i < runewords.numShields; i++) {
        affixPosY = 200;
        
        helpPanelFile.children[6].children[1].children = [
            ...helpPanelFile.children[6].children[1].children,
            {
                "type": "TextBoxWidget", "name": "RunewordName",
                "fields": {
                    "rect": { "x": 850, "y": namePosY },
                    "text": runewords.shldRunewords[i].name,
                    "style": {
                        "fontColor": "$FontColorGold",
                        "pointSize": "$MediumFontSize",
                        "alignment": { "v": "center", "h": "center" }
                    }
                },
                "children": [
                    {
                        "type": "TextBoxWidget", "name": "RunewordBases",
                        "fields": {
                            "rect": { "x": 0, "y": 50 },
                            "text": runewords.shldRunewords[i].types,
                            "style": {
                                "fontColor": "$FontColorGrey",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        },
                    },
                    {
                        "type": "TextBoxWidget", "name": "Runeword",
                        "fields": {
                            "rect": { "x": 0, "y": 100 },
                            "text": runewords.shldRunewords[i].runes,
                            "style": {
                                "fontColor": "$FontColorGold",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        },
                    },
                    {
                        "type": "TextBoxWidget", "name": "Level",
                        "fields": {
                            "rect": { "x": 0, "y": 150 },
                            "text": "Required Level: " + runewords.shldRunewords[i].level,
                            "style": {
                                "fontColor": "$FontColorWhite",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        }
                    },
                ]
            }
        ]
        
        index++;
        
        // Display runeword affixes when simplified mode is off
        if (!config.simple) {
            for (let y = 0; y < runewords.shldRunewords[i].affix.length; y++) {
                helpPanelFile.children[6].children[1].children[index].children = [
                    ...helpPanelFile.children[6].children[1].children[index].children,
                    {
                        "type": "TextBoxWidget", "name": "RunewordAffix",
                        "fields": {
                            "rect": { "x": 0, "y": affixPosY },
                            "text": runewords.shldRunewords[i].affix[y],
                            "style": {
                                "fontColor": "$FontColorBlue",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        }
                    },
                ]
                
                affixPosY += 50;
            }
            
            helpPanelFile.children[6].children[1].children[index].children = [
                ...helpPanelFile.children[6].children[1].children[index].children,
                {
                    "type": "TextBoxWidget", "name": "RunewordAffix",
                    "fields": {
                        "rect": { "x": 0, "y": affixPosY },
                        "text": "socketed (" + runewords.shldRunewords[i].sockets + ")",
                        "style": {
                            "fontColor": "$FontColorBlue",
                            "pointSize": "$MediumFontSize",
                            "alignment": { "v": "center", "h": "center" }
                        }
                    }
                },
            ]
            
            affixPosY += 50;
        }
        
        namePosY = namePosY + affixPosY + 50;
    }
    
    
    helpPanelFile.children[6].children[1].children = [
        ...helpPanelFile.children[6].children[1].children,
        {
            "type": "TextBoxWidget", "name": "Category",
            "fields": {
                "rect": { "x": 850, "y": namePosY },
                "text": "Helmets",
                "style": {
                    "fontColor": "$FontColorGold",
                    "pointSize": "$ExtraLargeFontSize",
                    "alignment": { "v": "center", "h": "center" }
                }
            }
        },
    ]
    
    namePosY = namePosY + 100;
    index++;
     
    // HELMETS
    for (let i = 0; i < runewords.numHelmets; i++) {
        affixPosY = 200;
        
        helpPanelFile.children[6].children[1].children = [
            ...helpPanelFile.children[6].children[1].children,
            {
                "type": "TextBoxWidget", "name": "RunewordName",
                "fields": {
                    "rect": { "x": 850, "y": namePosY },
                    "text": runewords.helmRunewords[i].name,
                    "style": {
                        "fontColor": "$FontColorGold",
                        "pointSize": "$MediumFontSize",
                        "alignment": { "v": "center", "h": "center" }
                    }
                },
                "children": [
                    {
                        "type": "TextBoxWidget", "name": "RunewordBases",
                        "fields": {
                            "rect": { "x": 0, "y": 50 },
                            "text": runewords.helmRunewords[i].types,
                            "style": {
                                "fontColor": "$FontColorGrey",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        },
                    },
                    {
                        "type": "TextBoxWidget", "name": "Runeword",
                        "fields": {
                            "rect": { "x": 0, "y": 100 },
                            "text": runewords.helmRunewords[i].runes,
                            "style": {
                                "fontColor": "$FontColorGold",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        },
                    },
                    {
                        "type": "TextBoxWidget", "name": "Level",
                        "fields": {
                            "rect": { "x": 0, "y": 150 },
                            "text": "Required Level: " + runewords.helmRunewords[i].level,
                            "style": {
                                "fontColor": "$FontColorWhite",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        }
                    },
                ]
            }
        ]
        
        index++;
        
        // Display runeword affixes when simplified mode is off
        if (!config.simple) {
            for (let y = 0; y < runewords.helmRunewords[i].affix.length; y++) {
                helpPanelFile.children[6].children[1].children[index].children = [
                    ...helpPanelFile.children[6].children[1].children[index].children,
                    {
                        "type": "TextBoxWidget", "name": "RunewordAffix",
                        "fields": {
                            "rect": { "x": 0, "y": affixPosY },
                            "text": runewords.helmRunewords[i].affix[y],
                            "style": {
                                "fontColor": "$FontColorBlue",
                                "pointSize": "$MediumFontSize",
                                "alignment": { "v": "center", "h": "center" }
                            }
                        }
                    },
                ]
                
                affixPosY += 50;
            }
            
            helpPanelFile.children[6].children[1].children[index].children = [
                ...helpPanelFile.children[6].children[1].children[index].children,
                {
                    "type": "TextBoxWidget", "name": "RunewordAffix",
                    "fields": {
                        "rect": { "x": 0, "y": affixPosY },
                        "text": "socketed (" + runewords.helmRunewords[i].sockets + ")",
                        "style": {
                            "fontColor": "$FontColorBlue",
                            "pointSize": "$MediumFontSize",
                            "alignment": { "v": "center", "h": "center" }
                        }
                    }
                },
            ]
            
            affixPosY += 50;
        }
        
        namePosY = namePosY + affixPosY + 50;
    }
    
    namePosY += 50;
    
    // Add a blank spacer at the end so no text is cut off at the end of the scrollbar
    helpPanelFile.children[6].children[1].children = [
        ...helpPanelFile.children[6].children[1].children,
        {
            "type": "TextBoxWidget", "name": "Spacer",
            "fields": {
                "rect": { "x": 850, "y": namePosY },
                "text": "",
                "style": {
                    "fontColor": "$FontColorGold",
                    "pointSize": "$ExtraLargeFontSize",
                    "alignment": { "v": "center", "h": "center" }
                }
            }
        },
    ]
}



// Put final panel info after the runeword information
function panelTrailer() {
    helpPanelFile.children = [
        ...helpPanelFile.children,
        {
            "type": "Widget", "name": "RightSection",
            "fields": {
                "anchor": { "x": 1.0, "y": 1.0 },
                "rect": { "x": -230, "y": -2000 },
            },
            "children": [
                {
                    "type": "ButtonWidget", "name": "Close",
                    "fields": {
                        "rect": { "x": 95, "y": -100 },
                        "tooltipString": "@strClose",
                        "sound": "cursor_close_window_hd",
                        "onClickMessage": "PanelManager:ClosePanel:HelpPanel",
                        "filename": "PANEL/closebtn_4x",
                    }
                }
            ]
        }
    ]
}



// Return level & socket requirements
function getReq(rune1, rune2, rune3, rune4, rune5, rune6) {
    var levelReq = 1;
    var sockets  = 0;
    
    // Set level requirement of highest rune
    miscFile.rows.forEach((row) => {
        if (row["code"] == rune1 || row["code"] == rune2 || row["code"] == rune3 || row["code"] == rune4 || row["code"] == rune5 || row["code"] == rune6) {
            if (row["levelreq"] > levelReq) {
                levelReq = row["levelreq"];
            }
        }
    });
    
    if (rune1 != "") { sockets += 1; }
    if (rune2 != "") { sockets += 1; }
    if (rune3 != "") { sockets += 1; }
    if (rune4 != "") { sockets += 1; }
    if (rune5 != "") { sockets += 1; }
    if (rune6 != "") { sockets += 1; }
    
    return [levelReq, sockets];
}



// Convert the affix code, param, min, and max values into a string to be displayed
function formatAffixes(affixGroup) {
    var affixStrings = [];
    var classSkill   = [];
    
    // Convert skill ID to skill name if necessary and capture character class or skill tab
    for (let i = 0; i < affixGroup.length; i++) {
        skillFile.rows.forEach((row) => {
            if (affixGroup[i].param == row["*Id"] && (affixGroup[i].code == "skill" || affixGroup[i].code == "gethit-skill" || affixGroup[i].code == "aura" || affixGroup[i].code == "charged")) {
                affixGroup[i].param = row["skill"];
            }
            else if (affixGroup[i].code == "skilltab") {
                classSkill[i] = getSkillTab(affixGroup[i].param);
            }
            
            if (affixGroup[i].param == row["skill"]) {
                classSkill[i] = getChar(row["charclass"]);
                
                if (affixGroup[i].param == "Shape Shifting") {
                    affixGroup[i].param = "Lycanthropy";
                }
                else if (affixGroup[i].param == "BloodGolem" || affixGroup[i].param == "IronGolem") {
                    affixGroup[i].param = affixGroup[i].param.replace("Golem", " Golem");
                }
            }
        });
    }
    
    // Format strings based on properties.txt *Tooltip column
    propFile.rows.forEach((row) => {
        for (let i = 0; i < affixGroup.length; i++) {
            if (affixGroup[i].code == row["code"]) {
                affixStrings[i] = row["*Tooltip"];
                
                // Defense per level, divide min by 8
                if (affixGroup[i].code == "ac/lvl") {
                    affixGroup[i].min = +(affixGroup[i].min) / 8;
                    affixStrings[i]   = affixStrings[i].replace("#", affixGroup[i].min);
                }
                // Health per level, divide min/max by 8
                else if (affixGroup[i].code == "hp/lvl") {
                    affixGroup[i].min = +(affixGroup[i].min) / 8;
                    affixGroup[i].max = +(affixGroup[i].max) / 8;
                    affixStrings[i]   = affixStrings[i].replace("#", affixGroup[i].min + "-" + affixGroup[i].max);
                }
                // Attack Rating per level, divide param by 2
                else if (affixGroup[i].code == "att/lvl" || affixGroup[i].code == "att%/lvl" || affixGroup[i].code == "att-dem/lvl" || affixGroup[i].code == "att-und/lvl") {
                    affixGroup[i].param = +(affixGroup[i].param) / 2;
                    affixStrings[i]     = affixStrings[i].replace("#", affixGroup[i].param);
                }
                // Chance to flee
                else if (affixGroup[i].code == "howl") {
                    affixGroup[i].min = (+(affixGroup[i].min) * 100) / 128;
                    affixStrings[i]     = affixStrings[i].replace("#", affixGroup[i].min);
                }
                // Poison damage over x seconds
                else if (affixGroup[i].code == "dmg-pois") {
                    affixGroup[i].min   = Math.floor(+(affixGroup[i].min) * +(affixGroup[i].param) / 256);
                    affixGroup[i].param = +(affixGroup[i].param) / 25; // Convert to seonds for poison duration
                    affixStrings[i]     = affixStrings[i].replace("#-#", affixGroup[i].min);
                    affixStrings[i]     = affixStrings[i].replace("#", affixGroup[i].param);
                }
                // Any other "based on character level" affix, divide param by 8
                else if (affixGroup[i].code.includes("/lvl")) {
                    affixGroup[i].param = +(affixGroup[i].param) / 8;
                    affixStrings[i]     = affixStrings[i].replace("#", affixGroup[i].param);
                }
                // Format all other strings
                else {
                    affixStrings[i] = affixStrings[i].replace("[Class Skill Tab] Skills", classSkill[i]);
                    affixStrings[i] = affixStrings[i].replace("durability in #", "durability in 4");
                    affixStrings[i] = affixStrings[i].replace("#% Chance to cast level # [Skill]", affixGroup[i].min + "% Chance to cast level " + affixGroup[i].max + " " + affixGroup[i].param);
                    affixStrings[i] = affixStrings[i].replace("# [Skill] (#/#", affixGroup[i].max + " " + affixGroup[i].param + " (" + affixGroup[i].min + "/" + affixGroup[i].min);
                    affixStrings[i] = affixStrings[i].replace("[Skill]", affixGroup[i].param);
                    affixStrings[i] = affixStrings[i].replace("[Class]", classSkill[i]);
                    
                    if (affixGroup[i].min == affixGroup[i].max) {
                        affixStrings[i] = affixStrings[i].replace("Level #-# [Skill]", "Level " + affixGroup[i].min + " " + affixGroup[i].param);
                        affixStrings[i] = affixStrings[i].replace("#-#", affixGroup[i].min);
                        
                        if (affixGroup[i].min < 0) {
                            affixStrings[i] = affixStrings[i].replace("+#", affixGroup[i].min);
                            affixStrings[i] = affixStrings[i].replace("-#", affixGroup[i].min);
                            affixStrings[i] = affixStrings[i].replace("#% Extra Gold", affixGroup[i].min + "% Extra Gold");
                            affixStrings[i] = affixStrings[i].replace("#", affixGroup[i].min);
                        }
                        else {
                            affixStrings[i] = affixStrings[i].replace("#", affixGroup[i].min);
                        }
                    }
                    else {
                        affixStrings[i] = affixStrings[i].replace("Level #-# [Skill]", "Level " + affixGroup[i].min + "-" + affixGroup[i].max + " " + affixGroup[i].param);
                        affixStrings[i] = affixStrings[i].replace("#-#", affixGroup[i].min + "-" + affixGroup[i].max);
                        affixStrings[i] = affixStrings[i].replace("#", affixGroup[i].min + "-" + affixGroup[i].max);
                    }
                }
            }
        }
    });
    
    return affixStrings;
}



function getSkillTab(skillTabID){
    if      (skillTabID == 0)  { return "Bow and Crossbow Skills (Amazon Only)"; }
    else if (skillTabID == 1)  { return "Passive and Magic Skills (Amazon Only)"; }
    else if (skillTabID == 2)  { return "Spear and Javelin Skills (Amazon Only)"; }
    else if (skillTabID == 3)  { return "Fire Skills (Sorceress Only)"; }
    else if (skillTabID == 4)  { return "Lightning Skills (Sorceress Only)"; }
    else if (skillTabID == 5)  { return "Cold Skills (Sorceress Only)"; }
    else if (skillTabID == 6)  { return "Curse Skills (Necromancer Only)"; }
    else if (skillTabID == 7)  { return "Poison and Bone Skills (Necromancer Only)"; }
    else if (skillTabID == 8)  { return "Summoning Skills (Necromancer Only)"; }
    else if (skillTabID == 9)  { return "Defensive Auras (Paladin Only)"; }
    else if (skillTabID == 10) { return "Offensive Auras (Paladin Only)"; }
    else if (skillTabID == 11) { return "Combat Skills (Paladin Only)"; }
    else if (skillTabID == 12) { return "Combat Skills (Barbarian Only)"; }
    else if (skillTabID == 13) { return "Mastery Skills (Barbarian Only)"; }
    else if (skillTabID == 14) { return "Warcry Skills (Barbarian Only)"; }
    else if (skillTabID == 15) { return "Summoning Skills (Druid Only)"; }
    else if (skillTabID == 16) { return "Shape Shifting Skills (Druid Only)"; }
    else if (skillTabID == 17) { return "Elemental Skills (Druid Only)"; }
    else if (skillTabID == 18) { return "Traps (Assassin Only)"; }
    else if (skillTabID == 19) { return "Shadow Disciplines (Assassin Only)"; }
    else if (skillTabID == 20) { return "Martial Arts (Assassin Only)"; }
}



function getChar(charClass){
    if      (charClass == "ama")  { return "Amazon"; }
    else if (charClass == "ass")  { return "Assassin"; }
    else if (charClass == "nec")  { return "Necromancer"; }
    else if (charClass == "bar")  { return "Barbarian"; }
    else if (charClass == "sor")  { return "Sorceress"; }
    else if (charClass == "pal")  { return "Paladin"; }
    else if (charClass == "dru")  { return "Druid"; }
}



// Add the rune affixes to the runewords
function addRunes(runeAffixes, rune1, rune2, rune3, rune4, rune5, rune6, iType) {
    const runeArray = [rune1, rune2, rune3, rune4, rune5, rune6];
    
    for (let x = 0; x <= 5; x++) {
        runesFile.rows.forEach((row) => {
            var mod1Inserted = false;
            var mod2Inserted = false;
            
            if (runeArray[x] == row["code"] && row["code"] != "") {
                
                if (iType === 0) { // Weapons
                    
                    // If the rune affix already exists in the runeword, then add the rune affix to the pre-existing runeword affix
                    for (let i = 0; i < runeAffixes.length; i++) {
                        if (runeAffixes[i].code == row["weaponMod1Code"]) {
                            runeAffixes[i].min   = +(runeAffixes[i].min) + +(row["weaponMod1Min"]);
                            runeAffixes[i].max   = +(runeAffixes[i].max) + +(row["weaponMod1Max"]);
                            
                            if (row["weaponMod1Code"] == "dmg-pois" || row["weaponMod1Code"] == "dmg-cold") {
                                // Frame length is ((runeword length + rune length) / 2) for Tal rune and Thul rune
                                runeAffixes[i].param = ((+(runeAffixes[i].param) + +(row["weaponMod1Param"])) / 2);
                            }
                            
                            if (row["weaponMod1Code"] == "dmg-cold") {
                                // Convert to seconds for cold length
                                runeAffixes[i].param = (+(runeAffixes[i].param) / 25);
                            }
                            
                            mod1Inserted = true;
                        }
                        // Account for Shael rune having "swing2" code and the runeword having "swing1" or "swing3"
                        else if (runeAffixes[i].code.includes("swing") && row["weaponMod1Code"].includes("swing")) {
                            runeAffixes[i].min = +(runeAffixes[i].min) + +(row["weaponMod1Min"]);
                            runeAffixes[i].max = +(runeAffixes[i].max) + +(row["weaponMod1Max"]);
                            
                            mod1Inserted = true;
                        }
                        else if (runeAffixes[i].code == row["weaponMod2Code"] && runeAffixes[i].code != ""){
                            runeAffixes[i].min = +(runeAffixes[i].min) + +(row["weaponMod2Min"]);
                            runeAffixes[i].max = +(runeAffixes[i].max) + +(row["weaponMod2Max"]);
                            
                            mod2Inserted = true;
                        }
                    }
                    
                    // If rune affix does not exist already, then push rune affix as a new runeword affix
                    if (mod1Inserted == false) {
                        
                        runeAffixes.push({
                            "code":  row["weaponMod1Code"],
                            "param": row["weaponMod1Param"],
                            "min":   row["weaponMod1Min"],
                            "max":   row["weaponMod1Max"]
                        });
                    }
                        
                    if (mod2Inserted == false && row["weaponMod2Code"] != "") {
                        runeAffixes.push({
                            "code":  row["weaponMod2Code"],
                            "param": row["weaponMod2Param"],
                            "min":   row["weaponMod2Min"],
                            "max":   row["weaponMod2Max"]
                        });
                    }
                }
                else if (iType === 1 || iType === 2) { // Body Armor and Helmets
                    
                    // If the rune affix already exists in the runeword, then add the rune affix to the pre-existing runeword affix
                    for (let i = 0; i < runeAffixes.length; i++) {
                        if (runeAffixes[i].code == row["helmMod1Code"]) {
                            runeAffixes[i].min = +(runeAffixes[i].min) + +(row["helmMod1Min"]);
                            runeAffixes[i].max = +(runeAffixes[i].max) + +(row["helmMod1Max"]);
                            
                            mod1Inserted = true;
                        }
                        else if (runeAffixes[i].code == row["helmMod2Code"] && runeAffixes[i].code != ""){
                            runeAffixes[i].min = +(runeAffixes[i].min) + +(row["helmMod2Min"]);
                            runeAffixes[i].max = +(runeAffixes[i].max) + +(row["helmMod2Max"]);
                            
                            mod2Inserted = true;
                        }                    
                    }
                    
                    // If rune affix does not exist already, then push rune affix as a new runeword affix
                    if (mod1Inserted == false) {
                        
                        runeAffixes.push({
                            "code":  row["helmMod1Code"],
                            "param": row["helmMod1Param"],
                            "min":   row["helmMod1Min"],
                            "max":   row["helmMod1Max"]
                        });
                    }
                        
                    if (mod2Inserted == false && row["helmMod2Code"] != "") {
                        runeAffixes.push({
                            "code":  row["helmMod2Code"],
                            "param": row["helmMod2Param"],
                            "min":   row["helmMod2Min"],
                            "max":   row["helmMod2Max"]
                        });
                    }
                }
                else if (iType === 3) { // Shields
                    // If the rune affix already exists in the runeword, then add the rune affix to the pre-existing runeword affix
                    for (let i = 0; i < runeAffixes.length; i++) {
                        if (runeAffixes[i].code == row["shieldMod1Code"]) {
                            runeAffixes[i].min = +(runeAffixes[i].min) + +(row["shieldMod1Min"]);
                            runeAffixes[i].max = +(runeAffixes[i].max) + +(row["shieldMod1Max"]);
                            
                            mod1Inserted = true;
                        }
                        else if (runeAffixes[i].code == row["shieldMod2Code"] && runeAffixes[i].code != "") {
                            runeAffixes[i].min = +(runeAffixes[i].min) + +(row["shieldMod2Min"]);
                            runeAffixes[i].max = +(runeAffixes[i].max) + +(row["shieldMod2Max"]);
                            
                            mod2Inserted = true;
                        }                    
                    }
                    
                    // If rune affix does not exist already, then push rune affix as a new runeword affix
                    if (mod1Inserted == false) {
                        
                        runeAffixes.push({
                            "code":  row["shieldMod1Code"],
                            "param": row["shieldMod1Param"],
                            "min":   row["shieldMod1Min"],
                            "max":   row["shieldMod1Max"]
                        });
                    }
                        
                    if (mod2Inserted == false && row["shieldMod2Code"] != "") {
                        runeAffixes.push({
                            "code":  row["shieldMod2Code"],
                            "param": row["shieldMod2Param"],
                            "min":   row["shieldMod2Min"],
                            "max":   row["shieldMod2Max"]
                        });
                    }
                }
            }
        });
    }
    
    return runeAffixes;
}


// Re-order affixes so they are displayed in the same order that the game would display them
function reorderAffixes(affixArray) {
    
    // Sort affixes by priority
    const priorityArray = [
        "levelup-skill", "gethit-skill", "hit-skill", "death-skill", "att-skill", "kill-skill", "charge-noconsume", "aura", "indestruct", "explosivearrow", "allskills",
        "ama", "ass", "nec", "bar", "pal", "sor", "dru", "war","fireskill", "move3", "move2", "move1", "skilltab", "cast3", "cast2", "cast1", "swing3", "swing2", "swing1",
        "balance3", "balance2", "balance1", "block3", "block2", "block1", "block", "pierce", "dmg%", "dmg", "dmg-max", "dmg-min", "ignore-ac", "reduce-ac", "att%", "att",
        "dmg-dem/lvl", "dmg-demon", "att-demon", "dmg-undead", "att-undead", "dmg-mag", "dmg-elem", "dmg-fire", "dmg-ltng", "dmg-cold", "dmg-pois",
        "extra-cold", "extra-ltng", "extra-fire", "extra-pois", "manasteal", "pierce-fire", "pierce-ltng", "pierce-cold", "pierce-pois", "lifesteal", "rip", "crush",
        "deadly/lvl", "deadly", "openwounds", "oskill", "skill", "noheal", "stupidity", "howl", "freeze", "ac%", "ac", "knock", "dmg-ac", "slow", "ac-miss", "ac/lvl", "hp/lvl",
        "str/lvl", "dex/lvl", "vit/lvl", "enr/lvl", "str", "dex", "vit", "enr", "all-stats", "hp", "hp%", "mana/lvl", "mana", "abs-mag%", "regen", "mana%", "regen-mana",
        "demon-heal", "stam", "stamdrain", "res-cold-max", "res-ltng-max", "res-fire-max", "res-pois-max", "res-cold", "res-ltng", "res-fire", "res-pois", "res-all",
        "abs-fire%", "abs-fire", "abs-cold%", "abs-cold", "abs-ltng%", "abs-ltng", "abs-mag", "nofreeze", "thorns", "half-freeze", "res-pois-len", "red-dmg%", "red-dmg",
        "red-mag", "mana-kill", "heal-kill", "reanimate", "dmg-to-mana", "gold%/lvl", "gold%", "mag%/lvl", "mag%", "light", "rep-dur", "cheap", "charged", "ease"
    ];
    
    var tmpArray = [];
    var tmpIndex = 0;
    
    for (let i = 0; i < priorityArray.length; i++) {

        // Don't sort more than the expected max number of affixes
        if (tmpIndex < affixArray.length) {            
            for (let x = 0; x < affixArray.length; x++) {
                if (affixArray[x].code == priorityArray[i]) {
                    
                    // Remove affix if the min and max values are both 0
                    if (!(affixArray[x].min === 0 && affixArray[x].max === 0)) {
                        tmpArray[tmpIndex] = affixArray[x];
                        tmpIndex++;
                    }
                }
            }
        }
    }
    
    return tmpArray;
}



// Update any tooltips in the properties.txt that do not have the ideal formatting or has mistakes
function updatePropTooltips() {
    propFile.rows.forEach((row) => {
        if (row["code"] == "abs-mag") {
            row["*Tooltip"] = "+# Magic Absorb";
        }
        else if (row["code"] == "abs-fire") {
            row["*Tooltip"] = "+# Fire Absorb";
        }
        else if (row["code"] == "abs-cold") {
            row["*Tooltip"] = "+# Cold Absorb";
        }
        else if (row["code"] == "abs-ltng") {
            row["*Tooltip"] = "+# Lightning Absorb";
        }
        else if (row["code"] == "abs-mag%") {
            row["*Tooltip"] = "Magic Absorb #%";
        }
        else if (row["code"] == "abs-fire%") {
            row["*Tooltip"] = "Fire Absorb #%";
        }
        else if (row["code"] == "abs-cold%") {
            row["*Tooltip"] = "Cold Absorb #%";
        }
        else if (row["code"] == "abs-ltng%") {
            row["*Tooltip"] = "Lightning Absorb #%";
        }
        else if (row["code"] == "reanimate") {
            row["*Tooltip"] = "#% Reanimate As: Returned";
        }
        else if (row["code"] == "aura") {
            row["*Tooltip"] = "Level #-# [Skill] Aura When Equipped";
        }
        else if (row["code"] == "pierce") {
            row["*Tooltip"] = "+#% Piercing Attack";
        }
        else if (row["code"] == "bar") {
            row["*Tooltip"] = "+# to Barbarian Skill Levels";
        }
    });
    
    D2RMM.writeTsv(propFilename, propFile);
}


// Sort runewords alphabetically or numerically by level requirement
function sortRunewords() {
    var unsortedArray = [];
    var idx = 0;
    
    // Store an array of runeword names or level requirements
    runewordsFile.rows.forEach((row) => {
        if (config.level == "dis") {
            unsortedArray[idx] = row["*Rune Name"];
        }
        else {
            const requirements = getReq(row["Rune1"], row["Rune2"], row["Rune3"], row["Rune4"], row["Rune5"], row["Rune6"]);
            unsortedArray[idx] = requirements[0]; // Level Requirement
        }
        idx++;
    });
    
    if (config.level == "dis") {
        var sortedArray = unsortedArray.sort();
    }
    else if (config.level == "asc") {
        var sortedArray = unsortedArray.sort((a, b) => (a - b));
        sortedArray = [...new Set(sortedArray)];
    }
    else if (config.level == "des") {
        var sortedArray = unsortedArray.sort((a, b) => (b - a));
        sortedArray = [...new Set(sortedArray)];
    }
    
    var sortedRunewords = [];
    
    idx = 0;

    // Store runewords in the runeword file in the sorted order
    for (let i = 0; i < sortedArray.length; i++) {
        runewordsFile.rows.forEach((row) => {
            if (config.level == "dis") {
                if (sortedArray[i] == row["*Rune Name"]) {
                    sortedRunewords[idx] = row;
                    idx++;
                }
            }
            else {
                const requirements = getReq(row["Rune1"], row["Rune2"], row["Rune3"], row["Rune4"], row["Rune5"], row["Rune6"]);
                
                if (sortedArray[i] == requirements[0]) {
                    sortedRunewords[idx] = row;
                    idx++;
                }
            }
        });
    }
    
    // Give the sorted rows back to the file
    runewordsFile.rows = sortedRunewords;
    
    D2RMM.writeTsv(runewordsFilename, runewordsFile);
}


// Break out all-res and all-attributes when paired with another res or attribute
// Example: 10% All Res and 10% Cold Res becomes 20% Cold Res, 10% Fire Res, 10% Lightning Res, 10% Poison Res
function breakoutStatsResists(affixGroup) {
    var fireFlag = 0;
    var coldFlag = 0;
    var ltngFlag = 0;
    var poisFlag = 0;
    
    var allResFlag = 0;
    
    var strFlag = 0;
    var dexFlag = 0;
    var vitFlag = 0;
    var enrFlag = 0;
    
    var allStatFlag = 0;
    
    var allResReplaced  = 0;
    var allStatReplaced = 0;
    
    var allResValueMin  = 0;
    var allResValueMax  = 0;
    var allStatValueMin = 0;
    var allStatValueMax = 0;
    
    for (let i = 0; i < affixGroup.length; i++) {
        if (affixGroup[i].code == "res-fire") { fireFlag = 1; }
        else if (affixGroup[i].code == "res-cold") { coldFlag = 1; }
        else if (affixGroup[i].code == "res-ltng") { ltngFlag = 1; }
        else if (affixGroup[i].code == "res-pois") { poisFlag = 1; }
        else if (affixGroup[i].code == "res-all")  { allResFlag = 1; allResValueMin = +(affixGroup[i].min); allResValueMax = +(affixGroup[i].max); }
        else if (affixGroup[i].code == "str") { strFlag = 1; }
        else if (affixGroup[i].code == "dex") { dexFlag = 1; }
        else if (affixGroup[i].code == "vit") { vitFlag = 1; }
        else if (affixGroup[i].code == "enr") { enrFlag = 1; }
        else if (affixGroup[i].code == "all-stats") { allStatFlag = 1; allStatValueMin = +(affixGroup[i].min); allStatValueMax = +(affixGroup[i].max); }
    }
    
    // All Resistances breakout condition
    if (allResFlag && (fireFlag || coldFlag || ltngFlag || poisFlag)) {
        for (let i = 0; i < affixGroup.length; i++) {
            // Add all-res value to pre-existing resistances
            if (affixGroup[i].code == "res-fire" && fireFlag == 1) {
                affixGroup[i].min = +(affixGroup[i].min) + allResValueMin;
                affixGroup[i].max = +(affixGroup[i].max) + allResValueMax;
            }
            else if (affixGroup[i].code == "res-cold" && coldFlag == 1) {
                affixGroup[i].min = +(affixGroup[i].min) + allResValueMin;
                affixGroup[i].max = +(affixGroup[i].max) + allResValueMax;
            }
            else if (affixGroup[i].code == "res-ltng" && ltngFlag == 1) {
                affixGroup[i].min = +(affixGroup[i].min) + allResValueMin;
                affixGroup[i].max = +(affixGroup[i].max) + allResValueMax;
            }
            else if (affixGroup[i].code == "res-pois" && poisFlag == 1) {
                affixGroup[i].min = +(affixGroup[i].min) + allResValueMin;
                affixGroup[i].max = +(affixGroup[i].max) + allResValueMax;
            }
        }
            
        for (let i = 0; i < affixGroup.length; i++) {
            if (affixGroup[i].code == "res-all") {
                
                // If we already have all 4 resistances, then remove all-res affix from array
                if (allResFlag && fireFlag && coldFlag && ltngFlag && poisFlag) {
                    affixGroup.splice(i, 1);
                    allResReplaced = 1;
                }
                // Replace all-res affix with one of the missing resistance affixes
                else if (fireFlag == 0 && allResReplaced == 0) {
                    affixGroup[i].code = "res-fire";
                    allResReplaced = 1;
                    fireFlag = 1;
                }
                else if (coldFlag == 0 && allResReplaced == 0) {
                    affixGroup[i].code = "res-cold";
                    allResReplaced = 1;
                    coldFlag = 1;
                }
                else if (ltngFlag == 0 && allResReplaced == 0) {
                    affixGroup[i].code = "res-ltng";
                    allResReplaced = 1;
                    ltngFlag = 1;
                }
                else if (poisFlag == 0 && allResReplaced == 0) {
                    affixGroup[i].code = "res-pois";
                    allResReplaced = 1;
                    poisFlag = 1;
                }
                
                // Push any remaining missing resistance affixes
                if (fireFlag == 0 && allResReplaced == 1) {
                    affixGroup.push({
                        "code":  "res-fire",
                        "param": "",
                        "min":   allResValueMin,
                        "max":   allResValueMax
                    });
                }
                if (coldFlag == 0 && allResReplaced == 1) {
                    affixGroup.push({
                        "code":  "res-cold",
                        "param": "",
                        "min":   allResValueMin,
                        "max":   allResValueMax
                    });
                }
                if (ltngFlag == 0 && allResReplaced == 1) {
                    affixGroup.push({
                        "code":  "res-ltng",
                        "param": "",
                        "min":   allResValueMin,
                        "max":   allResValueMax
                    });
                }
                if (poisFlag == 0 && allResReplaced == 1) {
                    affixGroup.push({
                        "code":  "res-pois",
                        "param": "",
                        "min":   allResValueMin,
                        "max":   allResValueMax
                    });
                }
            }
        }
    }
    
    
    // All Attributes breakout condition
    if (allStatFlag && (strFlag || dexFlag || vitFlag || enrFlag)) {
        for (let i = 0; i < affixGroup.length; i++) {
            // Add all-attributes value to pre-existing stats
            if (affixGroup[i].code == "str" && strFlag == 1) {
                affixGroup[i].min = +(affixGroup[i].min) + allStatValueMin;
                affixGroup[i].max = +(affixGroup[i].max) + allStatValueMax;
            }
            else if (affixGroup[i].code == "dex" && dexFlag == 1) {
                affixGroup[i].min = +(affixGroup[i].min) + allStatValueMin;
                affixGroup[i].max = +(affixGroup[i].max) + allStatValueMax;
            }
            else if (affixGroup[i].code == "vit" && vitFlag == 1) {
                affixGroup[i].min = +(affixGroup[i].min) + allStatValueMin;
                affixGroup[i].max = +(affixGroup[i].max) + allStatValueMax;
            }
            else if (affixGroup[i].code == "enr" && enrFlag == 1) {
                affixGroup[i].min = +(affixGroup[i].min) + allStatValueMin;
                affixGroup[i].max = +(affixGroup[i].max) + allStatValueMax;
            }
        }
            
        for (let i = 0; i < affixGroup.length; i++) {
            if (affixGroup[i].code == "all-stats") {
                
                // If we already have all 4 stats, then remove all-stats affix from array
                if (allStatFlag && strFlag && dexFlag && vitFlag && enrFlag) {
                    affixGroup.splice(i, 1);
                    allStatReplaced = 1;
                }
                // Replace all-stats affix with one of the missing stat affixes
                else if (strFlag == 0 && allStatReplaced == 0) {
                    affixGroup[i].code = "str";
                    allStatReplaced = 1;
                    strFlag = 1;
                }
                else if (dexFlag == 0 && allStatReplaced == 0) {
                    affixGroup[i].code = "dex";
                    allStatReplaced = 1;
                    dexFlag = 1;
                }
                else if (vitFlag == 0 && allStatReplaced == 0) {
                    affixGroup[i].code = "vit";
                    allStatReplaced = 1;
                    vitFlag = 1;
                }
                else if (enrFlag == 0 && allStatReplaced == 0) {
                    affixGroup[i].code = "enr";
                    allStatReplaced = 1;
                    enrFlag = 1;
                }
                
                // Push any remaining missing stat affixes
                if (strFlag == 0 && allStatReplaced == 1) {
                    affixGroup.push({
                        "code":  "str",
                        "param": "",
                        "min":   allStatValueMin,
                        "max":   allStatValueMax
                    });
                }
                if (dexFlag == 0 && allStatReplaced == 1) {
                    affixGroup.push({
                        "code":  "dex",
                        "param": "",
                        "min":   allStatValueMin,
                        "max":   allStatValueMax
                    });
                }
                if (vitFlag == 0 && allStatReplaced == 1) {
                    affixGroup.push({
                        "code":  "vit",
                        "param": "",
                        "min":   allStatValueMin,
                        "max":   allStatValueMax
                    });
                }
                if (enrFlag == 0 && allStatReplaced == 1) {
                    affixGroup.push({
                        "code":  "enr",
                        "param": "",
                        "min":   allStatValueMin,
                        "max":   allStatValueMax
                    });
                }
            }
        }
    }
    
    return affixGroup;
}


function getRuneNames(rune1, rune2, rune3, rune4, rune5, rune6) {
    runeNameArray = [
        ["r01", "El"],
        ["r02", "Eld"],
        ["r03", "Tir"],
        ["r04", "Nef"],
        ["r05", "Eth"],
        ["r06", "Ith"],
        ["r07", "Tal"],
        ["r08", "Ral"],
        ["r09", "Ort"],
        ["r10", "Thul"],
        ["r11", "Amn"],
        ["r12", "Sol"],
        ["r13", "Shael"],
        ["r14", "Dol"],
        ["r15", "Hel"],
        ["r16", "Io"],
        ["r17", "Lum"],
        ["r18", "Ko"],
        ["r19", "Fal"],
        ["r20", "Lem"],
        ["r21", "Pul"],
        ["r22", "Um"],
        ["r23", "Mal"],
        ["r24", "Ist"],
        ["r25", "Gul"],
        ["r26", "Vex"],
        ["r27", "Ohm"],
        ["r28", "Lo"],
        ["r29", "Sur"],
        ["r30", "Ber"],
        ["r31", "Jah"],
        ["r32", "Cham"],
        ["r33", "Zod"] 
    ];
    
    runeArray = [rune1, rune2, rune3, rune4, rune5, rune6];
    
    runeString = '';
    
    for (let i = 0; i < 6; i++) {
        
        if (runeArray[i] != '') {
            
            for (let y = 0; y < 33; y++) {
                
                if (runeArray[i] == runeNameArray[y][0]) {
                    runeString = runeString + runeNameArray[y][1];
                }
            }
        }
    }
    
    return runeString;
}

