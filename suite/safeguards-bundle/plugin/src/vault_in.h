// Skorbis Safeguards Bundle - the vault takes a worn piece in while the character is not saved without it yet (the Armory's Equip, when everything is full).
//
// No SDK and no game in here: tests/vault_in_tests.cpp plays all of it with a pretend computer that dies after every single write.
//
// The game writes a character into several files, one after the other, and by itself seconds after a gear move. The loader's shared data comes up to five
// seconds later. So these entries have a file of their own that is written at once (Store), and an entry stays in it all its life:
//   Coming    in, but nobody knows yet that the character was saved without it. Not in the list, nobody can take it out
//   Here      as every other entry: it can be taken out
//   Out       taken out; written BEFORE the item is made
//   Waiting   "Not sure": the player says what happened
//   Coming + "back"   Equip was taken back and he has it again, but the game can have saved him while it was gone. So the entry stays until his next start
//             finds out which save counts. Nobody sees it, and it is in nobody's way
// What is true is found out when a character comes (AtStart): what lies somewhere is not in the vault. The number of the entry stands in the character's own
// data ("in", when it was put in, "got", when it was taken out), which is saved with him.
#pragma once

#include <cstdint>
#include <functional>
#include <set>
#include <string>
#include <vector>

namespace VaultIn {

constexpr std::uint32_t First = 1'000'000;                // numbers of this file; the loader's shared data has the ones below
constexpr auto Ours(std::uint32_t id) -> bool { return id >= First; }

enum class State : std::uint32_t { Here = 0, Out = 1, Waiting = 2, Coming = 3 };   // the numbers of Vault::State
struct Piece {
	std::uint32_t id = 0;
	State         state = State::Here;
	bool          doubt = false;                           // Coming, Out: somebody played without this bundle since then, or saw one like it that can not be read
	bool          back = false;                            // Coming: he has it again, see above
	std::string   mode, to;                                // which vault; the character who must be saved (Coming, Out) or is asked (Waiting, "" = every one)
	std::string   ask, item;                               // packed by the vault, never looked into here
};

// ---- the file ------------------------------------------------------------------------------------------------------------------------------------------------

struct Disk {
	enum class Got { None, Data, Failed };                 // None = there is no such file
	virtual ~Disk() = default;
	virtual auto Read(std::string& bytes) -> Got = 0;
	virtual auto Write(const std::string& bytes) -> bool = 0;   // the whole file or nothing of it; true = it is on the disk for good
};

struct Content { std::uint32_t next = First; std::int64_t alive = 0; std::vector<Piece> pieces; };
auto Pack(const Content& content) -> std::string;
auto Unpack(const std::string& bytes, Content& content) -> bool;   // false = damaged or from a newer version

// A change that could not be written did not happen, with two exceptions that every later write takes along: an entry that must go (it is somewhere else)
// is gone from the memory at once, and "doubt" and "back" are not forgotten.
class Store {
public:
	explicit Store(Disk& disk) : disk_(disk) {}
	void Open();                                           // reads the file, also a second time
	auto Good() const -> bool { return good_; }             // false = never written
	auto All() const -> const std::vector<Piece>& { return now_.pieces; }
	auto Find(std::uint32_t id) const -> const Piece*;
	// Its number, 0 = could not be written. again = an entry with "back" that is the same piece of the same character: this one takes its place and its
	// number, because that number can stand in his last save: then that one is true for the new entry as well
	auto Add(Piece piece, std::int64_t now, std::uint32_t again = 0) -> std::uint32_t;
	auto Set(const Piece& piece, std::int64_t now = 0) -> bool;   // now: "alive" in the same write, 0 = as it was
	auto Erase(std::uint32_t id) -> bool;                  // true = it is not in the file either
	void NotBefore(std::uint32_t id);                      // a character's data knows this number already (the file was deleted once)
	void Back(std::uint32_t id);                           // the mark "back"
	// "alive": this bundle is here now (100 ns since 1970). Written only while something is Coming or Out. doubt = these get the mark, in the same write
	auto Alive(std::int64_t now, const std::set<std::uint32_t>& doubt = {}) -> bool;
	void Doubt(std::uint32_t id) { (void)Alive(now_.alive, {id}); }
	auto LastAlive() const -> std::int64_t { return now_.alive; }
	auto Waits() const -> bool;                            // something is Coming or Out, "back" does not count
private:
	auto Write(Content next) -> bool;
	Disk&   disk_;
	Content now_;
	bool    good_ = false;
	std::set<std::uint32_t> gone_;                         // erased, but perhaps still in the file
	bool    late_ = false;                                 // a mark is not in the file yet
};

// ---- putting one in, and back ----------------------------------------------------------------------------------------------------------------------------------

enum class Look { Gone, Worn, Elsewhere, Unknown };       // Worn = at its own place on the body; Elsewhere = the character has it, but not there
struct Steps {                                            // the game. Nothing here is believed without a look
	virtual ~Steps() = default;
	virtual auto Where() -> Look = 0;
	virtual auto Number(std::uint32_t id, bool on) -> bool = 0;   // into / out of the character's own data ("in")
	virtual void Destroy() = 0;                            // onto the cursor, then away with all that is in it
	virtual void Make() = 0;                               // from its bytes, at its place on the body
	virtual void PutOn() = 0;                              // from where it is to its place on the body, by the loader's own step
	virtual void Renew() = 0;                              // off and on again, so that what it gives counts
};
enum class Went { No, In, Unknown };                      // Unknown: the next start decides
auto In(Store& store, const Piece& piece, std::int64_t now, Steps& steps, std::uint32_t& id, std::string& why, std::uint32_t again = 0) -> Went;   // again: see Store::Add
auto Back(Store& store, std::uint32_t id, Steps& steps) -> bool;   // may be called again and again until it is true: he wears it, and only the mark "back" stays

// ---- taking one out ----------------------------------------------------------------------------------------------------------------------------------------------

enum class Taken { NotWritten, NotMade, Made };
auto TakeOut(Store& store, std::uint32_t id, const std::string& who, std::int64_t now, const std::function<bool()>& make) -> Taken;   // make: true = the item lies there

// ---- a character comes --------------------------------------------------------------------------------------------------------------------------------------------

enum class There { No, Yes, Blind };                      // Blind = one like it is there but can not be read
struct Facts {
	State state = State::Coming;
	bool  mine = false;                                    // he is the one it waits for
	There there = There::No;                               // with him, in the shared stash, on his mercenary, on his corpse
	bool  corpse = false;                                  // he has one that can not be read
	bool  known = true;                                    // his own data can be read
	bool  number = false;                                  // and has the number
	bool  apart = false;                                   // his save and his data are not from the same moment
	bool  doubt = false;                                   // Piece::doubt
	bool  back = false;                                    // Piece::back
	bool  gone = false;                                    // the one it waits for has no save any more, or can never play again
	bool  other = false;                                   // he plays another version of the game now (turned into it), or a hardcore character has the name of a softcore one: he never comes in the entry's own mode again
};
enum class Do { Leave, End, Here, Ask, AskAll };          // End = it goes out of the vault
auto Decide(const Facts& facts) -> Do;

constexpr std::int64_t Second = 10'000'000, AliveEvery = 10 * Second, Slack = 5 * Second;
// A save (seconds since 1970, -1 = not known) that this bundle did not see: it says that it is here every ten seconds, and the game can save in between.
constexpr auto PlayedSince(std::int64_t alive, std::int64_t save) -> bool { return save < 0 || save * Second > alive + AliveEvery + Slack; }

struct Comer {
	std::string             who, mode;
	bool                    fresh = false;                 // a new character: whoever had this name before is gone
	bool                    corpse = false, apart = false; // as in Facts
	bool                    inKnown = true, gotKnown = true;
	std::set<std::uint32_t> in, got;                       // the numbers in his own data
	std::int64_t            now = 0;
};
struct Sight {
	virtual ~Sight() = default;
	virtual auto Is(const Piece& piece) -> There = 0;
	virtual auto Gone(const std::string& who, const std::string& mode) -> bool = 0;
	virtual auto Played(const std::string& mode, std::int64_t alive) -> bool = 0;
	virtual auto Question(const Piece& piece) -> std::string = 0;   // Piece::ask
};
struct Decision { Piece before; Do what = Do::Leave; bool written = true; };
auto AtStart(Store& store, const Comer& comer, Sight& sight) -> std::vector<Decision>;   // what was not left as it was

}  // namespace VaultIn
