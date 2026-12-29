// Offline tests of vault_in.cpp with a pretend computer: it keeps the files of the game, of the loader and of the vault apart from the memory, writes them
// one after the other as the game does, and can die at every point in between. Item X must be there exactly once afterwards, whoever comes first.
#include "../src/vault_disk.h"
#include "../src/vault_in.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <random>

using namespace VaultIn;

namespace {

long long Checked = 0, Failed = 0;
#define CHECK(what) do { ++Checked; if (!(what)) { ++Failed; std::printf("FAILED line %d: %s\n", __LINE__, #what); } } while (false)

struct Died {};
enum class At { Nowhere, Worn, Bag, Cursor, Corpse, Sold, Parts };   // where a character has X; Sold is saved with him like a place; Parts = its base and its runes, from before they were put in: nobody knows X in them

struct Man {                                              // the memory of one character, and what his two files say
	At                      x = At::Nowhere;
	std::set<std::uint32_t> in, got;
};
struct Files {                                            // the disk
	struct Save { At x = At::Nowhere; std::int64_t time = 0; int number = 0; };
	struct Data { std::set<std::uint32_t> in, got; int save = 0; };   // save: the checksum of the save it belongs to
	std::map<std::string, Save> d2s;
	std::map<std::string, Data> d2rlp;
	bool                        stash = false;             // X lies in the shared stash (.d2i)
	std::map<std::string, std::string> modes;               // who plays in another one than sc3. The shared stash here is that of sc3
	std::optional<std::string>  vault;
};

struct Plan {                                             // what goes wrong, and when
	int  dieAt = -1, saveAt = -1;                          // the point, counted from the start of the scenario
	bool random = false;                                   // everything below only then
	int  dieOne = 0, saveOne = 0, oddOne = 0;             // one in so many points / steps
};

struct Computer final : Disk, Steps, Sight {
	Files        disk;
	std::optional<Store> kept {std::in_place, *this};
#define store (*kept)
	Man          live;
	bool         stash = false, on = false, here = false;   // here = with the bundle
	std::string  who;
	std::int64_t now = 1'800'000'000LL * Second;
	std::int64_t ticked = 0;
	int          points = 0, saves = 1000;
	Plan         plan;
	std::mt19937 rng;
	bool         own = false;                               // the game itself or the player lost or doubled X: nothing to do with the vault
	// The game's list of the item numbers its reader has read in this game: X on it already = the reader makes it and deletes it at once. "empties" = the steps
	// of the vault empty the list before (tools/test_vault_rescue.cpp plays that with the real code); false = they can not, and nothing may be lost then either.
	bool         listed = false, empties = true;
	bool         unwhole = false;                           // it came without a rune and could not be destroyed: nobody says where it is until his next start
	bool         blind = false, corpseBlind = false, dataGone = false;   // in this game
	std::set<std::string> over;                             // dead hardcore characters
	std::string  story, bad;
	int          twice = 0, deaths = 0;

	auto Roll(int n) -> int { return static_cast<int>(rng() % static_cast<unsigned>(n)); }
	auto Odd() -> bool { return plan.random && plan.oddOne > 0 && Roll(plan.oddOne) == 0; }
	void Say(const std::string& text) { story += text + "; "; }

	void Point() {   // the computer can die here, and the game can save here
		const int n = points++;
		if (n == plan.dieAt || (plan.random && plan.dieOne > 0 && Roll(plan.dieOne) == 0)) Die();
		if (on && !saving && (n == plan.saveAt || (plan.random && plan.saveOne > 0 && Roll(plan.saveOne) == 0))) Save();
	}
	int  asked = 0;                                         // questions the player got
	bool tookOut = false;                                   // something was taken out of the vault, or an older save with X was put back
	bool saving = false, savedMan = false;                  // savedMan: his files are new, the shared stash is not
	void Die() {
		++deaths;
		Say("DIES at " + std::to_string(points - 1));
		if (olderOut) own = true;                            // saved once and dead before that start was decided: the save and the data are from the same moment then
		if (saving && savedMan && !away && disk.stash != stash) {    // between .d2s and .d2i the game itself loses or doubles what went between him and the shared stash
			const bool hisNow = disk.d2s[who].x != At::Nowhere;
			if ((disk.stash && hisNow) || (stash && !disk.stash)) { own = true; Say("(the game's own hole)"); }
		}
		on = saving = savedMan = false;
		kept.emplace(*this);                                // the memory is gone
		now += 60 * Second;
		throw Died {};
	}
	void Save() {
		saving = true;
		Say("save");
		++saves;
		const int number = saves;
		Point();
		At x = live.x == At::Cursor ? At::Bag : live.x;
		if (live.x == At::Cursor && Odd()) x = live.x = At::Nowhere, Say("the cursor item is gone");
		disk.d2s[who] = {x, now / Second, number};
		savedMan = true;
		Point();
		Point();                                            // .d2rl
		auto& data = disk.d2rlp[who];
		if (here) { data.in = live.in; data.got = live.got; }
		data.save = number;
		Point();
		if (!away) disk.stash = stash;
		Point();
		saving = savedMan = false;
	}
	void Wait(int seconds) {
		for (int i = 0; i < seconds; ++i) {
			now += Second;
			if (on && here && now - ticked >= AliveEvery) { ticked = now; (void)store.Alive(now); }
		}
	}

	// the vault's own file
	auto Read(std::string& bytes) -> Got override {
		if (!disk.vault) return Got::None;
		bytes = *disk.vault;
		return Got::Data;
	}
	auto Write(const std::string& bytes) -> bool override {
		Point();
		const int odd = Odd() ? 1 + Roll(2) : 0;            // 1 = not written, 2 = written, but the answer is no
		if (odd != 1) disk.vault = bytes;
		if (odd != 0) Say(odd == 1 ? "file not written" : "file written, answer no");
		Point();
		return odd == 0;
	}

	// the steps in the game
	auto Where() -> Look override {
		if (Odd() || unwhole) return Look::Unknown;
		return live.x == At::Worn ? Look::Worn : live.x == At::Nowhere || live.x == At::Sold ? Look::Gone : Look::Elsewhere;
	}
	auto Number(std::uint32_t id, bool put) -> bool override {
		Point();
		if (Odd()) { Say("number refused"); return false; }
		if (put) live.in.insert(id); else live.in.erase(id);
		Point();
		return true;
	}
	void Destroy() override {
		Point();
		if (Odd()) { Say("not taken off"); if (Roll(2) == 0) return; }
		else live.x = At::Cursor;
		Point();
		if (Odd()) { Say("not destroyed"); return; }
		live.x = At::Nowhere;
		Point();
	}
	void Make() override {
		Point();
		CHECK(live.x == At::Nowhere);
		if (Odd()) { Say("not made"); return; }
		if (!Reads()) return;
		live.x = At::Worn;
		Point();
		if (!Odd()) return;
		Say("not whole");                                   // without a rune: destroyed again, if the game does it
		if (Odd()) unwhole = true;
		else live.x = At::Nowhere;
		Point();
	}
	auto Reads() -> bool {
		if (listed && !empties) { Say("deleted by the reader"); return false; }
		return listed = true;
	}
	void PutOn() override {
		Point();
		if (Odd()) { Say("not put on"); return; }
		if (live.x == At::Cursor || live.x == At::Bag) live.x = At::Worn;
		Point();
	}
	void Renew() override {
		Point();
		if (live.x == At::Worn && !Odd()) live.x = At::Cursor;
		Point();
		PutOn();
	}

	// what the start sees
	auto Is(const Piece&) -> There override {
		const bool there = stash || (live.x != At::Nowhere && live.x != At::Sold && live.x != At::Parts && (live.x != At::Corpse || !corpseBlind));
		return !there ? (blind ? There::Blind : There::No) : blind ? There::Blind : There::Yes;
	}
	auto Gone(const std::string& name, const std::string& mode) -> bool override { return disk.d2s.count(name) == 0 || over.count(name) != 0 || ModeOf(name).substr(0, 2) != mode.substr(0, 2); }
	auto ModeOf(const std::string& name) const -> std::string { const auto at = disk.modes.find(name); return at == disk.modes.end() ? "sc3" : at->second; }
	bool away = false;                                      // this one: the stash is not his
	auto Played(const std::string&, std::int64_t alive) -> bool override {
		for (const auto& [name, save] : heads) if (PlayedSince(alive, save.time)) return true;
		return false;
	}
	std::map<std::string, Files::Save> heads;                // the saves before this game wrote anything
	auto Question(const Piece&) -> std::string override { return "?"; }

	auto Copies() const -> int {   // that can be used: X itself, not the vault's
		int n = 0;
		for (const auto& [name, save] : disk.d2s) {
			const At x = on && name == who ? live.x : save.x;
			n += x != At::Nowhere && x != At::Sold ? 1 : 0;
		}
		if (on && disk.d2s.count(who) == 0) n += live.x != At::Nowhere && live.x != At::Sold ? 1 : 0;
		return n + ((on && !away ? stash : disk.stash) ? 1 : 0);
	}
	auto Note(const std::string& name) const -> bool {      // the file has an entry "back" of this one
		Content all;
		return disk.vault && Unpack(*disk.vault, all) && std::any_of(all.pieces.begin(), all.pieces.end(), [&](const Piece& p) { return p.back && p.to == name; });
	}
	void Turned(const std::string& name) {                  // Lord of Destruction into Reign of the Warlock
		Content all;                                        // an older save with X was put back, and the vault could not see it: his own hand
		if (disk.d2s[name].x != At::Nowhere && disk.vault && Unpack(*disk.vault, all)) for (const auto& p : all.pieces) own = own || p.state == State::Here;
		disk.modes[name] = "sc4";
		Say("|| sc4 now: " + name);
	}
	void Deleted(const std::string& name) {                 // and what he has with him. A note "back" goes with him: he had it again, as far as the player knows
		if (Copies() > (disk.stash ? 1 : 0) || Sold() || Note(name)) own = true;
		disk.d2s.erase(name);
		disk.d2rlp.erase(name);
		Say("|| deleted " + name);
	}
	auto Sold() const -> bool { return (on && live.x == At::Sold) || std::any_of(disk.d2s.begin(), disk.d2s.end(), [&](const auto& m) { return m.second.x == At::Sold && !(on && m.first == who); }); }
	auto InFile(bool back = true) const -> int {
		Content all;
		if (disk.vault) CHECK(Unpack(*disk.vault, all));
		return static_cast<int>(std::count_if(all.pieces.begin(), all.pieces.end(), [&](const Piece& p) { return back || !p.back; }));
	}

	void Start(const std::string& name, bool with) {
		if (over.count(name) != 0) return;
		Say("|| " + name + (with ? "" : " WITHOUT"));
		now += 90 * Second;
		who = name; here = with; on = true;
		const bool fresh = disk.d2s.count(name) == 0;
		live = {};
		listed = unwhole = false;
		live.x = fresh ? At::Nowhere : disk.d2s[name].x;
		if (!fresh && disk.d2rlp.count(name) != 0) { live.in = disk.d2rlp[name].in; live.got = disk.d2rlp[name].got; }
		if (live.x == At::Corpse && Roll(3) == 0) {}          // still lies there
		away  = ModeOf(name) != "sc3";
		stash = !away && disk.stash;
		heads = disk.d2s;
		if (!with) { own = own || olderOut; return; }        // after a game without the bundle nobody can see that any more
		blind = plan.random && Roll(12) == 0; corpseBlind = plan.random && Roll(2) == 0; dataGone = plan.random && Roll(15) == 0;
		if (olderOut && dataGone) own = true;   // his data can not be read in that very game: the loader does not say then that it is from another moment
		store.Open();
		Comer c;
		c.who = name; c.mode = ModeOf(name); c.fresh = fresh; c.now = now; c.in = live.in; c.got = live.got;
		c.corpse = live.x == At::Corpse && corpseBlind;
		c.inKnown = c.gotKnown = !dataGone;
		c.apart = !fresh && disk.d2rlp[name].save != disk.d2s[name].number;
		if (dataGone) { c.in.clear(); c.got.clear(); }
		ticked = now;
		for (const auto& d : AtStart(store, c, *this)) {
			Say(std::string(d.what == Do::End ? "end" : d.what == Do::Here ? "HERE" : d.what == Do::Ask ? "ask" : "ask all") + (d.written ? "" : " (not written)"));
		}
		std::erase_if(live.in, [&](std::uint32_t id) { const Piece* p = store.Find(id); return !dataGone && (p == nullptr || p->state != State::Coming); });
		if (!dataGone) live.got.clear();                     // the file without them is on the disk already
		for (const auto& piece : std::vector<Piece>(store.All())) if (piece.state == State::Waiting && piece.mode == c.mode && (piece.to.empty() || piece.to == who)) {
			// the player tells the truth: he knows where X is, and what he sold
			if (blind || (corpseBlind && live.x == At::Corpse)) continue;
			const bool lost = Copies() == 0 && !Sold();
			++asked;
			Say(lost ? "I lost it" : "I did not lose it");
			if (!lost) (void)store.Erase(piece.id);
			else { Piece next = piece; next.state = State::Here; next.to.clear(); (void)store.Set(next); }
		}
		Look2("after the start");
	}
	auto Unasked() const -> int {   // a question in a version of the game that nobody plays (any more): no second item, and nobody can make one of it
		Content all;
		if (disk.vault) (void)Unpack(*disk.vault, all);
		return static_cast<int>(std::count_if(all.pieces.begin(), all.pieces.end(), [&](const Piece& p) { return p.state == State::Waiting && std::none_of(disk.d2s.begin(), disk.d2s.end(), [&](const auto& m) { return ModeOf(m.first) == p.mode; }); }));
	}
	bool olderOut = false;                                  // an older save without X was put back while X was taken out
	bool restored = false;                                  // an older save has X, and the vault too: until its character comes
	void Look2(const char* when) {   // never two that can be used
		restored = restored && Copies() > 0 && InFile() > 0;
		if (own || !here || restored || blind || (live.x == At::Corpse && corpseBlind)) return;
		int usable = Copies();
		for (const auto& p : store.All()) usable += p.state == State::Here ? 1 : 0;
		if (usable > 1 && bad.empty()) { ++twice; bad = std::string("TWO that can be used ") + when; }
	}
	void Leave() {
		Say("leaves");
		if (here) { Point(); (void)store.Alive(now); }
		Save();
		on = false;
	}

	auto PutIn() -> std::uint32_t {
		if (!here || unwhole || live.x != At::Worn || dataGone || blind || !store.Good() || Copies() != 1 || std::any_of(store.All().begin(), store.All().end(), [](const Piece& p) { return !p.back; })) return 0;
		std::uint32_t again = 0;
		for (const auto& p : store.All()) if (p.to == who) again = p.id;
		Piece piece;
		piece.mode = ModeOf(who); piece.to = who; piece.item = "X";
		std::uint32_t id = 0;
		std::string   why;
		Say("PUT IN");
		const auto r = In(store, piece, now, *this, id, why, again);
		Say(r == Went::In ? "in" : r == Went::No ? "no: " + why : "unknown");
		return r == Went::No && live.x == At::Worn ? 0 : id;
	}
	void GoBack(std::uint32_t id) {
		if (id == 0) return;
		Say("back");
		bool good = false;
		for (int i = 0; i < 3 && !good && !unwhole; ++i) good = Back(store, id, *this);
		Say(good ? "worn again" : "NOT worn again");
		if (good) CHECK(live.x == At::Worn);
	}
	void TryEquip() {   // refused at a later step
		GoBack(PutIn());
	}
	void TakeOutX() {
		if (!here || dataGone) return;
		for (const auto& piece : std::vector<Piece>(store.All())) if (piece.state == State::Here && piece.mode == ModeOf(who)) {
			if (Copies() > 0) own = true;                     // an older save with X was put back and its character was not here yet
			Say("take out");
			tookOut = true;
			const auto r = VaultIn::TakeOut(store, piece.id, who, now, [&] {
				Point();
				if (Odd()) { Say("not made"); return false; }
				if (!Reads()) return false;
				live.x = At::Bag;
				Point();
				return true;
			});
			if (r == Taken::Made) { live.got.insert(piece.id); Point(); }
			else CHECK(live.x != At::Bag || Copies() > 0);
			break;
		}
	}
	void Restore(const std::string& name, const Files& old, bool data) {
		if (on || old.d2s.count(name) == 0) return;
		Say("|| older save of " + name + (data ? " and its data" : " alone") + " put back");
		disk.d2s[name] = old.d2s.at(name);
		if (data && old.d2rlp.count(name) != 0) disk.d2rlp[name] = old.d2rlp.at(name);
		over.erase(name);
		if (old.modes.count(name) != 0) disk.modes[name] = old.modes.at(name); else disk.modes.erase(name);
		const int n = Copies();
		tookOut = tookOut || n > 0;
		deaths += n > 0 ? 1 : 0;                            // a second X by the player's own hand: he can sell that one
		if (n > 1) own = true;
		else if (disk.d2s[name].x == At::Parts) {             // can it be asked about? Only while it waits for his next save
			Content all;
			if (disk.vault && Unpack(*disk.vault, all)) for (const auto& p : all.pieces) own = own || p.state != State::Coming || p.to != name;
		} else if (n == 1) {
			restored = true;
			Content all;                                    // it can be taken out in another version than the one he has X in now: nobody sees that
			if (disk.vault && Unpack(*disk.vault, all)) for (const auto& p : all.pieces) own = own || (p.state == State::Here && p.mode != ModeOf(name));
		}
		else if (n == 0) {   // X was with him and is not in the older save: gone by the player's own hand, whatever the vault still has of it
			own = own || InFile(false) == 0;
			Content all;
			if (disk.vault && Unpack(*disk.vault, all)) for (const auto& p : all.pieces) if (p.state == State::Out) {
				if (p.to == name) olderOut = true;              // his next start asks
				else own = true;                                // another one took it out and gave it to him
			}
		}
	}
};

#undef store

// ---- histories ---------------------------------------------------------------------------------------------------------------------------------------------------------------

using Story = std::function<void(Computer&)>;

void Safely(Computer& c, const Story& part) {
	try { part(c); } catch (const Died&) {}
}
// everybody comes once more, answers and leaves: then X is there once, wherever
void End(Computer& c) {
	c.plan = {};
	c.plan.random = false;
	for (const char* name : {"A", "B", "C", "A"}) if (c.disk.d2s.count(name) != 0) Safely(c, [&](Computer& k) { k.blind = k.corpseBlind = k.dataGone = false; k.Start(name, true); if (k.on) { k.Wait(12); k.Leave(); } });
	for (const char* name : {"B"}) if (c.disk.d2s.count(name) != 0) Safely(c, [&](Computer& k) { k.Start(name, true); k.Leave(); });   // one who is asked for a character who is gone
}
auto Good(Computer& c) -> bool {
	if (!c.bad.empty()) return false;
	if (c.own) return true;
	const int there = c.Copies() + c.InFile() - (c.Copies() > 0 ? c.Unasked() : 0);
	// Sold right after it was taken out, dead between his save and his data: the vault has it again. Only one that can be used, so that is allowed; without
	// a death nothing that was sold comes back.
	if (there == 1 && c.Sold() && (c.deaths == 0 || !c.tookOut)) { c.bad = "X was SOLD and is there again"; return false; }
	if (there == 1) return true;
	if (there == 0 && c.Sold()) return true;
	c.bad = there == 0 ? "X is LOST" : "X is there " + std::to_string(there) + " times";
	return false;
}

void Begin(Computer& c) {
	c.disk.d2s["A"] = {At::Worn, c.now / Second, 1};
	c.disk.d2s["B"] = {At::Nowhere, c.now / Second, 2};
	c.disk.d2s["C"] = {At::Nowhere, c.now / Second, 3};
}

const std::vector<std::pair<const char*, Story>>& Firsts() {   // what the game dies in, or not
	static const std::vector<std::pair<const char*, Story>> list {
		{"Equip into the vault, play on, leave", [](Computer& c) { c.Start("A", true); c.Wait(20); (void)c.PutIn(); c.Point(); c.Wait(4); c.Save(); c.Wait(15); c.Save(); c.Leave(); }},
		{"Equip into the vault, then all back", [](Computer& c) { c.Start("A", true); c.Wait(20); c.TryEquip(); c.Point(); c.Save(); c.Wait(15); c.Leave(); }},
		{"all back, sold, saved, leave", [](Computer& c) { c.Start("A", true); c.Wait(20); c.TryEquip(); c.Point(); c.Wait(5); if (c.live.x == At::Worn) c.live.x = At::Sold; c.Point(); c.Save(); c.Wait(15); c.Leave(); }},
		{"all back, saved, sold, leave", [](Computer& c) { c.Start("A", true); c.TryEquip(); c.Save(); c.Wait(5); if (c.live.x == At::Worn) c.live.x = At::Sold; c.Point(); c.Wait(15); c.Leave(); }},
		{"all back, into the shared stash, leave", [](Computer& c) { c.Start("A", true); c.TryEquip(); c.Wait(5); if (c.live.x == At::Worn) { c.live.x = At::Nowhere; c.stash = true; } c.Point(); c.Wait(15); c.Leave(); }},
		{"all back, once more all back, sold, leave", [](Computer& c) { c.Start("A", true); c.TryEquip(); c.Wait(5); c.TryEquip(); c.Point(); c.Wait(5); if (c.live.x == At::Worn) c.live.x = At::Sold; c.Point(); c.Leave(); }},
		{"in, leave, come back, take out, leave, in and back three times", [](Computer& c) { c.Start("A", true); (void)c.PutIn(); c.Leave(); c.Start("A", true); c.TakeOutX(); c.Leave(); c.Start("A", true); if (c.live.x == At::Bag) c.live.x = At::Worn; for (int i = 0; i < 3; ++i) { c.TryEquip(); c.Point(); c.Wait(3); } c.Leave(); }},
		{"all back, then into the vault, leave", [](Computer& c) { c.Start("A", true); c.TryEquip(); c.Point(); c.Wait(5); (void)c.PutIn(); c.Point(); c.Wait(5); c.Leave(); }},
		{"X from the shared stash, worn, then into the vault", [](Computer& c) {
			c.disk.d2s["A"].x = At::Nowhere; c.disk.stash = true;
			c.Start("A", true); c.Wait(20); c.stash = false; c.live.x = At::Worn; (void)c.PutIn(); c.Point(); c.Save(); c.Wait(15); c.Leave(); }},
		{"in, leave, come back, take out, wear, leave", [](Computer& c) { c.Start("A", true); (void)c.PutIn(); c.Leave(); c.Start("A", true); c.Wait(3); c.TakeOutX(); c.Point(); c.Wait(3); c.live.x = c.live.x == At::Bag ? At::Worn : c.live.x; c.Save(); c.Leave(); }},
		{"in, leave, come back, take out, back in at once", [](Computer& c) { c.Start("A", true); (void)c.PutIn(); c.Leave(); c.Start("A", true); c.TakeOutX(); if (c.live.x == At::Bag) c.live.x = At::Worn; (void)c.PutIn(); c.Point(); c.Leave(); }},
		{"in, B takes it out and sells it", [](Computer& c) { c.Start("A", true); (void)c.PutIn(); c.Leave(); c.Start("A", true); c.Leave(); c.Start("B", true); c.TakeOutX(); c.Point(); if (c.live.x == At::Bag) c.live.x = At::Sold; c.Save(); c.Leave(); }},
		{"in, B takes it out and it goes into the shared stash", [](Computer& c) { c.Start("A", true); (void)c.PutIn(); c.Leave(); c.Start("A", true); c.Leave(); c.Start("B", true); c.TakeOutX(); c.Wait(5); if (c.live.x == At::Bag) { c.live.x = At::Nowhere; c.stash = true; } c.Point(); c.Save(); c.Leave(); }},
		{"in, B comes first, then A", [](Computer& c) { c.Start("A", true); (void)c.PutIn(); c.Save(); c.Leave(); c.Start("B", true); c.TakeOutX(); c.Wait(20); c.Leave(); c.Start("A", true); c.Leave(); }},
	};
	return list;
}
void Move(Computer& c, bool sell) {   // whoever has X does something with it
	const bool has = c.live.x != At::Nowhere && c.live.x != At::Sold;
	if (c.away || (c.live.x == At::Parts && !sell)) return;
	if (has && sell) c.live.x = At::Sold;
	else if (has) { c.live.x = At::Nowhere; c.stash = true; }
	else if (c.stash) { c.stash = false; c.live.x = At::Bag; }
}
const std::vector<std::pair<const char*, Story>>& Seconds() {   // who comes after that
	const auto play = [](const char* name, bool with, int move) { return [=](Computer& c) { if (c.disk.d2s.count(name) == 0) return; c.Start(name, with); c.Wait(30); if (move != 0) Move(c, move == 2); c.Wait(20); c.Leave(); }; };
	static const std::vector<std::pair<const char*, Story>> list {
		{"nobody", [](Computer&) {}},
		{"B", play("B", true, 0)},
		{"B moves it", play("B", true, 1)},
		{"C without", play("C", false, 0)},
		{"C without, moves it", play("C", false, 1)},
		{"C without, moves it, then B", [=](Computer& c) { play("C", false, 1)(c); play("B", true, 0)(c); }},
		{"A without", play("A", false, 0)},
		{"A without, moves it", play("A", false, 1)},
		{"A without, sells it", play("A", false, 2)},
		{"A without, moves it, C without takes it, then B", [=](Computer& c) { play("A", false, 1)(c); play("C", false, 1)(c); play("B", true, 0)(c); }},
		{"C without, moves it, sells it", [=](Computer& c) { play("C", false, 1)(c); play("C", false, 2)(c); }},
		{"A is deleted", [](Computer& c) { c.Deleted("A"); }},
		{"A is deleted, a new A", [=](Computer& c) { c.Deleted("A"); c.Start("A", true); c.Leave(); }},
		{"A is turned into another version", [=](Computer& c) { if (c.disk.d2s.count("A") == 0) return; c.Turned("A"); c.Start("A", true); c.Wait(12); c.Leave(); }},
		{"A is turned into another version, B first", [=](Computer& c) { if (c.disk.d2s.count("A") == 0) return; c.Turned("A"); play("B", true, 0)(c); }},
		{"A is turned into another version, without", [=](Computer& c) { if (c.disk.d2s.count("A") == 0) return; c.Turned("A"); play("A", false, 0)(c); }},
		{"A is deleted, a hardcore A", [=](Computer& c) { c.Deleted("A"); c.disk.modes["A"] = "hc4"; c.Start("A", true); c.Leave(); }},
		{"A is deleted, a hardcore A without, B first", [=](Computer& c) { c.Deleted("A"); c.disk.modes["A"] = "hc4"; c.Start("A", false); c.Leave(); play("B", true, 0)(c); }},
	};
	return list;
}

void EveryDeath() {   // each scenario, dead at every point, alone and with a save at every point before it, and everybody who can come first
	long long histories = 0, ordinary = 0;
	std::map<std::string, int> found;
	for (const bool empties : {true, false}) for (const auto& [name, first] : Firsts()) {
		int points = 0;
		{ Computer c; Begin(c); c.empties = empties; Safely(c, first); points = c.points; }
		for (int die = -1; die < points + 12; ++die) for (int save = -1; save < (die < 0 ? points : die); ++save) for (const auto& [after, second] : Seconds()) {
			Computer c;
			Begin(c);
			c.empties = empties;
			c.plan.dieAt = die; c.plan.saveAt = save;
			Safely(c, first);
			c.plan = {};
			Safely(c, second);
			End(c);
			++histories;
			if (die < 0 && !c.own && (std::string(after) == "nobody" || std::string(after) == "B" || std::string(after) == "B moves it") && c.bad.empty()) { ++ordinary; if (c.asked != 0) c.bad = "a question for nothing"; }
			if (!Good(c) && found[c.bad]++ < 2) std::printf("%s, then %s, death %d, save %d: %s\n   %s\n", name, after, die, save, c.bad.c_str(), c.story.c_str());
		}
	}
	int bad = 0;
	for (const auto& [text, n] : found) { bad += n; std::printf("  %d x %s\n", n, text.c_str()); }
	std::printf("every death: %lld histories (%lld ordinary ones, no question in them), %d bad\n", histories, ordinary, bad);
	CHECK(bad == 0 && ordinary > 500);
}

void OldSaves() {   // after every scenario an older save of A is put back, with or without its data
	int bad = 0, n = 0;
	for (const auto& [name, first] : Firsts()) for (const bool data : {true, false}) for (const At x : {At::Worn, At::Nowhere, At::Corpse, At::Parts}) for (const auto& [after, second] : Seconds()) {
		Computer c;
		Begin(c);
		Files old = c.disk;
		old.d2s["A"].x = x;
		Safely(c, first);
		c.Restore("A", old, data);
		Safely(c, second);
		End(c);
		++n;
		if (!Good(c) && bad++ < 3) std::printf("%s, older save (X %d, data %d), %s: %s\n   %s\n", name, static_cast<int>(x), data, after, c.bad.c_str(), c.story.c_str());
	}
	std::printf("older saves: %d histories, %d bad\n", n, bad);
	CHECK(bad == 0);
}

void Random(int rounds) {
	std::mt19937               dice(20261227);
	std::map<std::string, int> found;
	int own = 0, vaulted = 0, sold = 0;
	for (int round = 0; round < rounds; ++round) {
		Computer c;
		c.rng.seed(dice());
		Begin(c);
		if (c.Roll(4) == 0) { c.disk.d2s["A"].x = At::Nowhere; c.disk.stash = true; }
		std::vector<Files> older {c.disk};
		c.plan.random = true;
		c.empties = c.Roll(3) != 0;
		c.plan.dieOne = c.Roll(3) == 0 ? 0 : 15 + c.Roll(60);
		c.plan.saveOne = c.Roll(2) == 0 ? 0 : 8 + c.Roll(30);
		c.plan.oddOne = c.Roll(2) == 0 ? 0 : 5 + c.Roll(40);
		const int games = 1 + c.Roll(7);
		for (int g = 0; g < games; ++g) {
			static constexpr const char* names[] = {"A", "A", "A", "B", "C"};
			const char* const name = names[c.Roll(5)];
			if (c.Roll(12) == 0) c.Restore(name, older[static_cast<std::size_t>(c.Roll(static_cast<int>(older.size())))], c.Roll(3) != 0);
			if (c.Roll(40) == 0 && c.disk.d2s.count(name) != 0) {
				const int what = c.Roll(3);
				if (what != 0 && (c.disk.d2s[name].x != At::Nowhere || c.Note(name))) c.own = true;
				if (what == 0) { if (c.disk.modes.count(name) == 0) c.Turned(name); }
				else if (what == 1) { c.Deleted(name); if (c.Roll(2) == 0) c.disk.modes[name] = "hc4"; }
				else { c.over.insert(name); c.Say(std::string("|| dead for ever ") + name); }
			}
			const bool with = c.Roll(4) != 0;
			Safely(c, [&](Computer& k) {
				k.Start(name, with);
				if (!k.on) return;
				for (int i = k.Roll(9); i > 0; --i) {
					k.Wait(k.Roll(14));
					switch (k.Roll(9)) {
					case 0: case 1: case 2: vaulted += k.PutIn() != 0; break;
					case 3: k.TryEquip(); break;
					case 4: k.TakeOutX(); break;
					case 5: k.Save(); break;
					case 6: if (k.live.x != At::Corpse) Move(k, k.Roll(3) == 0); break;
					case 7: if (k.live.x == At::Bag || k.live.x == At::Corpse) k.live.x = At::Worn; break;
					default: if (k.live.x == At::Worn && k.Roll(4) == 0) k.live.x = At::Corpse; break;
					}
					k.Look2("in a game");
				}
				k.Leave();
			});
			c.on = false;
			older.push_back(c.disk);
		}
		End(c);
		own += c.own; sold += c.Sold();
		if (!Good(c) && found[c.bad]++ < 2) std::printf("round %d: %s\n   %s\n", round, c.bad.c_str(), c.story.c_str());
	}
	int bad = 0;
	for (const auto& [text, n] : found) { bad += n; std::printf("  %d x %s\n", n, text.c_str()); }
	std::printf("random: %d histories (%d times into the vault, sold in %d, not judged in %d), %d bad\n", rounds, vaulted, sold, own, bad);
	CHECK(bad == 0 && vaulted > rounds / 4 && own < rounds / 3);
}

// ---- the file and the rules by themselves ---------------------------------------------------------------------------------------------------------------------------------------

void Format() {
	Content all;
	all.next = First + 7; all.alive = 123456789;
	all.pieces = {{First + 1, State::Coming, true, true, "sc3", "A", "", std::string("by\0tes", 6)}, {First + 6, State::Waiting, false, false, "hc2", "", "ask", "x"}};
	const std::string text = Pack(all);
	Content           read;
	CHECK(Unpack(text, read) && Pack(read) == text && read.pieces.size() == 2 && read.pieces[0].doubt && read.pieces[0].back && !read.pieces[1].back && read.pieces[0].item.size() == 6 && read.pieces[1].ask == "ask");
	int taken = 0;
	for (std::size_t i = 0; i < text.size(); ++i) {
		std::string one = text;
		one[i] = static_cast<char>(one[i] ^ 0x10);
		taken += Unpack(one, read) ? 1 : 0;
		taken += Unpack(text.substr(0, i), read) ? 1 : 0;
	}
	CHECK(taken == 0 && !Unpack(text + "x", read));
}
struct Paper final : Disk {
	std::optional<std::string> file;
	Got                        got = Got::Data;
	bool                       writes = true;
	int                        wrote = 0;
	auto Read(std::string& bytes) -> Got override { if (got == Got::Failed) return got; if (!file) return Got::None; bytes = *file; return Got::Data; }
	auto Write(const std::string& bytes) -> bool override { if (!writes) return false; file = bytes; ++wrote; return true; }
};
void Stores() {
	Paper paper;
	Store store(paper);
	CHECK(!store.Good() && store.Add({}, 1) == 0 && !paper.file);   // never before it was read
	store.Open();
	Piece one;
	one.state = State::Coming; one.mode = "sc3"; one.to = "A";
	const auto a = store.Add(one, 5), b = store.Add(one, 6);
	CHECK(a == First && b == First + 1 && store.LastAlive() == 6 && store.Waits());
	CHECK(store.Erase(b) && store.Erase(b) && store.Add(one, 7) == First + 2);   // a number is never used twice
	paper.writes = false;
	CHECK(!store.Set(*store.Find(a), 8) && store.LastAlive() == 7 && store.Add(one, 8) == 0 && store.All().size() == 2);
	CHECK(!store.Alive(9, {a}) && store.Find(a)->doubt);           // not written, but not forgotten
	paper.writes = true;
	store.Open();
	CHECK(store.Find(a)->doubt && store.LastAlive() == 7);
	Store other(paper);
	other.Open();
	CHECK(!other.Find(a)->doubt && other.Set(*store.Find(a)) && other.Find(a)->doubt);
	{   // it must go, and that can not be written: gone from the memory, and from the file with the next write that works
		const auto c = store.Add(one, 10);
		paper.writes = false;
		CHECK(c != 0 && !store.Erase(c) && store.Find(c) == nullptr);
		store.Open();
		CHECK(store.Find(c) == nullptr);
		paper.writes = true;
		CHECK(store.Alive(11));
		other.Open();
		CHECK(other.Find(c) == nullptr);
	}
	{   // "back": nobody waits for it, also not written it is not forgotten, and a new put of the same one takes its place and its number in one write
		Paper sheet;
		Store book(sheet);
		book.Open();
		const auto x = book.Add(one, 20);
		sheet.writes = false;
		book.Back(x);
		CHECK(book.Find(x)->back && !book.Waits());
		book.Open();
		CHECK(book.Find(x)->back);
		sheet.writes = true;
		CHECK(book.Alive(21) && sheet.wrote == 2 && book.Alive(22) && sheet.wrote == 2);
		Store second(sheet);
		second.Open();
		CHECK(second.Find(x)->back && !second.Waits());
		Piece his = one; his.to = "B";
		CHECK(book.Add(his, 23, x) == x + 1 && book.Find(x)->back);   // another character's is another entry
		CHECK(book.Add(one, 24, x) == x && sheet.wrote == 4 && !book.Find(x)->back && book.Waits() && book.All().size() == 2);
		CHECK(book.Add(one, 25, x) == x + 2);                         // that one is no longer "back"
		struct Refuses final : Steps {
			auto Where() -> Look override { return Look::Worn; }
			auto Number(std::uint32_t, bool) -> bool override { return false; }
			void Destroy() override { CHECK(false); }
			void Make() override { CHECK(false); }
			void PutOn() override {}
			void Renew() override {}
		} refuses;
		book.Back(x);
		std::uint32_t id = 0;
		std::string   why;
		CHECK(In(book, one, 26, refuses, id, why, x) == Went::No && id == x && book.Find(x)->back);
		CHECK(In(book, one, 27, refuses, id, why) == Went::No && book.Find(id) == nullptr);
		CHECK(Back(book, x, refuses) && Back(book, 77, refuses));       // done already: never made again
	}
	// damaged, newer, not readable: never written
	const std::string good = *paper.file;
	for (int how = 0; how < 3; ++how) {
		paper.file = good; paper.got = Disk::Got::Data;
		if (how == 0) (*paper.file)[20] ^= 1;
		if (how == 1) (*paper.file)[4] = 2;
		if (how == 2) paper.got = Disk::Got::Failed;
		const auto before = *paper.file;
		other.Open();
		CHECK(!other.Good() && other.All().empty() && other.Add(one, 1) == 0 && !other.Erase(a) && *paper.file == before);
	}
	// the file was deleted, but his data knows the number
	Paper empty;
	Store fresh(empty);
	fresh.Open();
	fresh.NotBefore(First + 40); fresh.NotBefore(7);
	CHECK(fresh.Add(one, 1) == First + 41);
	// nothing Coming or Out: "alive" writes nothing
	Paper quiet;
	Store calm(quiet);
	calm.Open();
	Piece here; here.state = State::Here;
	(void)calm.Add(here, 1);
	CHECK(calm.Alive(50) && quiet.wrote == 1);
}
void Rules() {
	const auto of = [](State state, bool mine, There there, bool number, bool doubt = false, bool gone = false, bool corpse = false, bool known = true, bool apart = false) { return Decide({state, mine, there, corpse, known, number, apart, doubt, false, gone}); };
	for (const auto state : {State::Coming, State::Here, State::Out}) for (const bool mine : {true, false}) for (const bool number : {true, false}) CHECK(of(state, mine, There::Yes, number) == Do::End);
	CHECK(of(State::Waiting, true, There::Yes, true) == Do::Leave && of(State::Waiting, false, There::No, false, false, true) == Do::AskAll);
	CHECK(of(State::Coming, true, There::No, true) == Do::Here && of(State::Coming, true, There::No, true, true) == Do::Ask && of(State::Coming, true, There::No, false) == Do::Ask);
	CHECK(of(State::Coming, true, There::Blind, true) == Do::Leave && of(State::Coming, true, There::No, false, false, false, true) == Do::Leave && of(State::Coming, false, There::No, true) == Do::Leave);
	CHECK(of(State::Coming, true, There::No, true, false, false, true) == Do::Here && of(State::Coming, true, There::No, true, false, false, true, true, true) == Do::Leave);
	CHECK(of(State::Coming, false, There::No, false, false, true) == Do::AskAll && of(State::Coming, true, There::No, false, false, false, false, false) == Do::Leave);
	CHECK(of(State::Out, true, There::No, true) == Do::End && of(State::Out, true, There::No, false) == Do::Here && of(State::Out, true, There::No, false, true) == Do::Ask && of(State::Out, false, There::No, false) == Do::Leave);
	for (const bool number : {true, false}) CHECK(of(State::Out, true, There::No, number, false, false, false, true, true) == Do::Ask);   // taken out, then only the older character was put back
	CHECK(Decide({State::Out, true, There::No, false, true, true, true, false, false, false, true}) == Do::AskAll);
	const auto back = [](bool mine, There there, bool number, bool apart, bool doubt = false, bool gone = false, bool corpse = false, bool known = true) { return Decide({State::Coming, mine, there, corpse, known, number, apart, doubt, true, gone}); };
	for (const bool number : {true, false}) for (const bool apart : {true, false}) for (const bool doubt : {true, false}) {
		CHECK(back(true, There::Yes, number, apart, doubt) == Do::End && back(false, There::Yes, number, apart, doubt) == Do::End);
		CHECK(back(true, There::No, number, apart, doubt, true) == Do::End && back(false, There::No, number, apart, doubt, true) == Do::End);
		CHECK(back(false, There::No, number, apart, doubt) == Do::Leave && back(true, There::No, number, apart, doubt, false, false, false) == Do::Leave);
		CHECK(back(true, There::No, number, apart, doubt) == (!number && !apart ? Do::End : number && !apart && !doubt ? Do::Here : Do::Ask));
		CHECK(back(true, There::Blind, number, apart, doubt) == (!number && !apart ? Do::End : Do::Leave) && back(true, There::No, number, apart, doubt, false, true) == (!number && !apart ? Do::End : Do::Leave));
	}
	CHECK(of(State::Coming, true, There::No, true, false, false, false, true, true) == Do::Ask);   // an older save: the piece can have been changed since
	const auto other = [](State state, There there, bool number, bool back = false, bool corpse = false, bool known = true) { return Decide({state, true, there, corpse, known, number, false, false, back, false, true}); };
	for (const auto state : {State::Coming, State::Out, State::Waiting}) CHECK(other(state, There::Yes, false) == Do::End && other(state, There::No, false) == Do::AskAll);
	CHECK(other(State::Coming, There::No, true) == Do::AskAll && other(State::Out, There::No, true) == Do::End && other(State::Coming, There::No, false, true) == Do::End && other(State::Coming, There::No, true, true) == Do::AskAll);
	for (const auto state : {State::Coming, State::Out}) CHECK(other(state, There::Blind, false) == Do::Leave && other(state, There::No, false, false, true) == Do::Leave && other(state, There::No, false, false, false, false) == Do::Leave);
	CHECK(of(State::Here, false, There::No, false) == Do::Leave && of(State::Here, false, There::Blind, false) == Do::Leave);
	CHECK(!PlayedSince(1000 * Second, 1014) && PlayedSince(1000 * Second, 1016) && PlayedSince(1000 * Second, -1));
}
void Real() {   // the file on the real disk
	const auto folder = std::filesystem::temp_directory_path() / "skorbis-vault-tests";
	std::error_code none;
	std::filesystem::create_directories(folder, none);
	const auto path = folder / "armory.skvault";
	std::filesystem::remove(path, none);
	RealDisk    disk;
	std::string bytes;
	CHECK(disk.Read(bytes) == Disk::Got::Failed && !disk.Write("x"));
	disk.At(path.wstring());
	CHECK(disk.Read(bytes) == Disk::Got::None);
	std::ofstream(path.wstring() + L".new") << "left over";
	CHECK(disk.Read(bytes) == Disk::Got::None && disk.Write(std::string("one\0two", 7)) && disk.Read(bytes) == Disk::Got::Data && bytes.size() == 7);
	CHECK(disk.Write("three") && disk.Read(bytes) == Disk::Got::Data && bytes == "three" && !std::filesystem::exists(path.wstring() + L".new"));
	{
		std::ifstream open(path);                            // somebody reads it (a virus scanner): not written, the old one stays, or written: never half
		const bool wrote = disk.Write("four");
		CHECK(disk.Read(bytes) == Disk::Got::Data && bytes == (wrote ? "four" : "three"));
	}
	std::filesystem::remove_all(folder, none);
}

}  // namespace

int main(int argc, char** argv) {
	Format(); Stores(); Rules(); Real(); EveryDeath(); OldSaves(); Random(argc > 1 ? std::atoi(argv[1]) : 250'000);
	std::printf("%lld checks, %lld failed\n", Checked, Failed);
	return Failed == 0 ? 0 : 1;
}
