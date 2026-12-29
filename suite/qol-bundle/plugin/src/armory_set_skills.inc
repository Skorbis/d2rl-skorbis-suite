// made by tools/gen_set_skills.py from the tables of the game (3.4.95032), do not edit
constexpr std::array<std::uint8_t, 140> SetOf {0, 0, 0, 1, 1, 1, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6, 6, 7, 7, 7, 7, 7, 8, 8, 8, 8, 8, 9, 9, 9, 9, 9, 9, 10, 10, 10, 11, 11, 11, 12, 12, 12, 13, 13, 13, 13, 14, 14, 14, 14, 15, 15, 15, 15, 16, 16, 16, 16, 17, 17, 17, 17, 18, 18, 18, 18, 18, 18, 19, 19, 19, 19, 19, 20, 20, 20, 20, 21, 21, 21, 21, 21, 22, 22, 22, 22, 22, 23, 23, 23, 23, 23, 24, 24, 24, 24, 25, 25, 25, 25, 26, 26, 26, 26, 27, 27, 27, 28, 28, 29, 29, 29, 30, 30, 30, 31, 31, 31, 31, 32, 32, 32, 32, 32, 33, 33, 33, 34, 34, 34, 34, 34};   // SetItems row -> Sets row
struct SetGift { int set, item, from; SkillGift gives; };   // item -1 = the set itself, else only with this piece; from = so many different pieces are worn
constexpr SetGift SetGifts[] {
	{6, -1, 4, {83, 3, 2}},   // Milabrega's Regalia
	{10, -1, 3, {83, 2, 1}},   // Infernal Tools
	{13, -1, 4, {127, 0, 1}},   // Angelical Raiment
	{15, -1, 4, {127, 0, 1}},   // Arcanna's Tricks
	{16, -1, 4, {83, 6, 3}},   // Natalya's Odium
	{17, -1, 4, {83, 5, 3}},   // Aldur's Watchtower
	{18, -1, 6, {83, 4, 3}},   // Immortal King
	{19, -1, 5, {83, 1, 3}},   // Tal Rasha's Wrappings
	{20, -1, 4, {83, 3, 3}},   // Griswold's Legacy
	{21, -1, 2, {97, 47, 18}},   // Trang-Oul's Avatar
	{21, -1, 3, {97, 51, 13}},   // Trang-Oul's Avatar
	{21, -1, 4, {97, 56, 10}},   // Trang-Oul's Avatar
	{21, -1, 5, {83, 2, 3}},   // Trang-Oul's Avatar
	{21, -1, 5, {97, 61, 3}},   // Trang-Oul's Avatar
	{22, -1, 5, {83, 0, 3}},   // M'avina's Battle Hymn
	{23, -1, 5, {127, 0, 2}},   // The Disciple
	{24, -1, 4, {127, 0, 2}},   // Heaven's Brethren
	{26, -1, 4, {127, 0, 2}},   // Hwanin's Majesty
	{27, -1, 3, {127, 0, 1}},   // Sazabi's Grand Tribute
	{28, -1, 2, {127, 0, 2}},   // Bul-Kathos' Children
	{29, -1, 3, {127, 0, 1}},   // Cow King's Leathers
	{30, -1, 3, {127, 0, 1}},   // Naj's Ancient Set
	{30, -1, 3, {126, 1, 2}},   // Naj's Ancient Set
	{31, -1, 4, {127, 0, 1}},   // McAuley's Folly
	{32, -1, 5, {127, 0, 1}},   // Warlord's Glory
	{33, -1, 3, {127, 0, 1}},   // Bane's Garments
	{34, -1, 5, {83, 7, 3}},   // Horazon's Splendor
	{34, -1, 5, {97, 52, 30}},   // Horazon's Splendor
	{13, 53, 3, {127, 0, 1}},   // Angelic Wings
	{18, 72, 6, {188, 33, 2}},   // Immortal King's Detail
	{18, 74, 3, {188, 32, 2}},   // Immortal King's Pillar
	{19, 78, 2, {83, 1, 1}},   // Tal Rasha's Lidless Eye
	{20, 81, 2, {188, 25, 2}},   // Griswold's Valor
	{20, 83, 2, {188, 24, 2}},   // Griswolds's Redemption
	{22, 90, 2, {127, 0, 1}},   // M'avina's True Sight
	{22, 94, 4, {188, 0, 2}},   // M'avina's Caster
};
// for a loader that does not give the columns: the tree of a skill (0 to 2), + 4 = fire. 30 for each class
constexpr std::array<std::uint8_t, 240> KindOf {0, 4, 1, 1, 2, 0, 0, 1, 2, 2, 4, 1, 1, 2, 2, 0, 0, 1, 2, 2, 0, 4, 1, 1, 2, 0, 1, 1, 2, 2, 4, 4, 1, 2, 2, 4, 1, 1, 2, 2, 4, 4, 1, 1, 2, 4, 4, 1, 1, 2, 4, 1, 1, 2, 2, 4, 4, 1, 2, 2, 0, 1, 1, 2, 2, 0, 0, 1, 5, 2, 0, 0, 1, 2, 2, 0, 0, 1, 1, 2, 0, 0, 1, 2, 2, 0, 1, 1, 6, 2, 0, 0, 1, 2, 2, 0, 5, 1, 2, 2, 0, 0, 1, 2, 2, 0, 0, 1, 1, 2, 0, 0, 1, 1, 2, 0, 1, 1, 2, 2, 0, 1, 1, 1, 2, 2, 0, 0, 1, 1, 1, 2, 2, 0, 0, 1, 2, 0, 0, 1, 2, 0, 1, 2, 2, 0, 0, 1, 2, 2, 0, 0, 1, 1, 6, 0, 0, 1, 6, 2, 0, 1, 1, 6, 2, 0, 0, 1, 5, 2, 0, 1, 1, 6, 2, 0, 0, 1, 6, 2, 4, 1, 1, 2, 2, 0, 0, 1, 6, 2, 0, 4, 1, 1, 2, 0, 1, 1, 2, 6, 0, 4, 1, 2, 2, 0, 0, 1, 1, 2, 0, 0, 0, 4, 0, 0, 0, 4, 0, 0, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 2, 6, 2, 2, 2, 6, 2, 6, 6, 2};
