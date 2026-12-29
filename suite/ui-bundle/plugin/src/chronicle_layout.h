// Skorbis UI Bundle - Chronicle tab: every size and position in ONE place (stash panel units, panel 1750 x 1713).
// The plugin places all widgets from here; tools/gen_chronicle_art.py reads the sprite sizes. A line it reads has the form
// "constexpr int Name = number;". After a change of a sprite size: run the art script again.
#pragma once

namespace ChLayout {
constexpr int TabCount = 5;      // Personal, Shared, Chronicle, Socketables, Materials (mod.js chronicleTab)
constexpr int TabIndex = 2;      // our tab
constexpr int TabW = 312;        // 5 x 312 = 4 x 390
constexpr int TabH = 73;
constexpr int TabsX = 95;        // the tab bar (mod.js STASH_FIELDS)
constexpr int TabsY = 156;
constexpr int PanelH = 1713;
// the plate over the tab's area (hides the game's cube on it)
constexpr int PlateX = 83;
constexpr int PlateY = 229;
constexpr int PlateW = 1578;
constexpr int PlateH = 1214;       // ends above the niches of the stash with the button slots (Stash Buttons)
// below the plate, between the niches: a piece of the stash's own art over the cube's two buttons. Nothing chosen = it is to be seen, with the hint
// in its gold frame; else the box lies on it
constexpr int FootX = 508;
constexpr int FootY = 1443;
constexpr int FootW = 734;
constexpr int FootH = 210;
constexpr int FrameX = 568;
constexpr int FrameY = 1548;
constexpr int FrameW = 614;
constexpr int FrameH = 74;
constexpr int Left = 102;        // everything on the plate lies between these two
constexpr int Right = 1638;
constexpr int BtnGap = 6;
// The frame of buttons and set boxes = a box with a smaller one on it. The game rounds place and size of each on its own: 2 units (1.33 pixels at 2560x1440)
// became 0 pixels on some sides, 3 units are 2 pixels on every side.
constexpr int EdgeW = 3;
// row 1: Uniques / Sets / Runewords, right: All / Have / Missing
constexpr int KindY = 241;
constexpr int KindH = 48;
constexpr int KindRight = 1190;
constexpr int FilterX = 1230;
// row 2: categories, row 3 (uniques only): types
constexpr int CatY = 293;
constexpr int CatH = 46;
constexpr int TypeY = 343;
constexpr int TypeH = 34;
constexpr int TypeCols = 7;      // more types than that: a second row
constexpr int TypePY = 38;
// a place: one size for everything, a 2 x 4 item at its real size (98 units per stash cell) with the name on top
constexpr int TileW = 246;
constexpr int TileH = 456;
constexpr int NameX = 10;        // room left and right of a name
constexpr int NameY = 6;         // always room for two lines (Skorbis)
constexpr int NameH = 50;
constexpr int RunesY = 62;       // runewords: the name as everywhere, below it the runes in one line, the slot starts lower
constexpr int RunesH = 22;
constexpr int RwPicY = 84;
constexpr int RwPicH = 366;
constexpr int AreaX = 6;         // the stone and the empty slots fill the place, the item stands in the middle of it
constexpr int AreaW = 234;
// text sizes (mod.js chronicleTab): a name that needs more than two lines, runes wider than the place = the smaller letters
constexpr int NamePt = 20;
constexpr int RunesPt = 16;
constexpr int PicX = 25;          // the item's area: 2 x 4 cells
constexpr int PicY = 58;
constexpr int PicW = 196;
constexpr int PicH = 392;
constexpr int ItemCell = 98;
constexpr int ReliefRim = 40;    // the stone shape of an item is this much bigger than the item (its shadow), never bigger than the area
constexpr int SocketS = 66;      // runewords: a rune in its ring
constexpr int RuneS = 53;
constexpr int CountW = 64;
constexpr int CountH = 36;
constexpr int CountEdge = 8;     // from the tile's right and bottom edge
// places, plain view: Cols x Rows tiles, below two or three button rows
constexpr int Grid2Y = 345;
constexpr int Grid3Y = 381;
constexpr int Cols = 6;
constexpr int Rows = 2;
constexpr int TilePX = 258;      // pitch
constexpr int TilePY = 458;
// places, set view: a box for each set, its pieces inside
constexpr int SetRows = 2;
constexpr int SetPY = 496;       // pitch of the box rows
constexpr int SetH = 492;
constexpr int SetHeadH = 32;
constexpr int SetGap = 12;       // between two boxes
constexpr int SetPad = 8;        // left and right of the pieces
constexpr int SetFoot = 4;       // below them
constexpr int SetTilePX = 250;
constexpr int SetPerRow = 2;     // most boxes in one row
// search box, page number, total
constexpr int LineY = 1352;
constexpr int LineH = 38;
constexpr int SearchX = 102;
constexpr int SearchW = 460;
constexpr int PageX = 782;
constexpr int PageW = 180;
constexpr int ArrowW = 60;
constexpr int SumX = 1150;
constexpr int SumW = 488;
// box at the bottom, in the look of the colour window: the chosen item and its copies
constexpr int BoxX = 512;
constexpr int BoxY = 1390;
constexpr int BoxW = 726;
constexpr int BoxH = 256;
constexpr int BoxPad = 16;
constexpr int TitleY = 1393;
constexpr int TitleH = 42;
constexpr int BoxLine = 46;      // the thin line under the title, from the top of the box (gen_chronicle_art.py)
constexpr int InfoY = 1440;      // set or runes, level, count
constexpr int InfoH = 28;
constexpr int CopyX = 516;       // one row for each kept copy
constexpr int CopyY = 1470;
constexpr int CopyW = 718;
constexpr int CopyH = 36;
constexpr int CopyRows = 4;
constexpr int HintY = 1615;
constexpr int HintH = 28;
// item text of the copy under the mouse, as in the stash search: above the box, in the middle, grows upward
constexpr int TipLineH = 34;
constexpr int TipPad = 24;
constexpr int TipTextH = 51;
constexpr int TipColours = 8;    // white, grey, blue, yellow, green, gold, orange, red
constexpr int TipTexts = 48;     // text pieces of one colour
// with a controller (mod.js padChronicle): no buttons of the stash below the plate, so it goes down to the frame, and the box is wide and lower:
// left the name, what is known about it and the last message, right the copies
constexpr int PadPlateH = 1332;
constexpr int PadBoxX = 102;
constexpr int PadBoxY = 1396;
constexpr int PadBoxW = 1536;
constexpr int PadBoxH = 158;
constexpr int PadLineX = 806;    // the thin line between the two halves, from the left of the box
constexpr int PadArrowGap = 28;
constexpr int PadTextX = 118;
constexpr int PadTextW = 778;
constexpr int PadTitleY = 1402;
constexpr int PadInfoY = 1442;
constexpr int PadNoteY = 1472;
constexpr int PadNoteH = 76;     // two lines
constexpr int PadCopyX = 916;
constexpr int PadCopyY = 1403;
constexpr int PadCopyW = 716;
// the letters of the name search: places as in the stash search (mod.js PAD.keys)
constexpr int KeysX = 435;
constexpr int KeysY = 1042;
constexpr int KeysW = 880;
constexpr int KeysH = 300;
constexpr int KeyX = 15;
constexpr int KeyY = 14;
constexpr int KeyW = 80;
constexpr int KeyH = 52;
constexpr int KeyStepX = 85;
constexpr int KeyStepY = 57;
constexpr int KeyCols = 10;
constexpr int KeyRows = 4;
constexpr int RuneMax = 6;                          // most runes in a runeword
constexpr int PlaceN = Cols * Rows;                 // widgets for places (both views)
constexpr int BoxN = SetRows * SetPerRow;           // widgets for set boxes
}  // namespace ChLayout
