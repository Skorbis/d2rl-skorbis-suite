// Skorbis Safeguards Bundle - a worn piece goes into the vault (see vault_in.h).

#include "vault_in.h"

#include <algorithm>
#include <cstring>

namespace VaultIn {

namespace {

constexpr char          Mark[4] = {'S', 'K', 'V', 'A'};
constexpr std::uint32_t Format  = 1;
constexpr std::uint32_t Most    = 64U * 1024 * 1024;
struct Top { char mark[4]; std::uint32_t format, size, crc; };

auto Crc(const char* data, std::size_t size) -> std::uint32_t {
	std::uint32_t crc = 0xFFFFFFFFU;
	for (std::size_t i = 0; i < size; ++i) {
		crc ^= static_cast<unsigned char>(data[i]);
		for (int bit = 0; bit < 8; ++bit) crc = (crc >> 1) ^ (0xEDB88320U & (0U - (crc & 1U)));
	}
	return ~crc;
}
template <typename T> void Put(std::string& to, const T& value) { to.append(reinterpret_cast<const char*>(&value), sizeof(value)); }
void Put(std::string& to, const std::string& text) {
	Put(to, static_cast<std::uint32_t>(text.size()));
	to += text;
}
struct Reader {
	const std::string& bytes;
	std::size_t        at = 0;
	template <typename T> auto Take(T& value) -> bool {
		if (bytes.size() - at < sizeof(value)) return false;
		std::memcpy(&value, bytes.data() + at, sizeof(value));
		at += sizeof(value);
		return true;
	}
	auto Take(std::string& text) -> bool {
		std::uint32_t size = 0;
		if (!Take(size) || bytes.size() - at < size) return false;
		text = bytes.substr(at, size);
		at += size;
		return true;
	}
};

}  // namespace

// ---- the file: mark, format, size and checksum of the rest | next number, "alive", count | number, state, 1 = doubt + 2 = back, four texts of each ----------------------------------

auto Pack(const Content& content) -> std::string {
	std::string body, out;
	Put(body, content.next);
	Put(body, content.alive);
	Put(body, static_cast<std::uint32_t>(content.pieces.size()));
	for (const auto& one : content.pieces) {
		Put(body, one.id);
		Put(body, static_cast<std::uint32_t>(one.state));
		Put(body, (one.doubt ? 1U : 0U) | (one.back ? 2U : 0U));
		for (const auto* text : {&one.mode, &one.to, &one.ask, &one.item}) Put(body, *text);
	}
	Put(out, Top {{Mark[0], Mark[1], Mark[2], Mark[3]}, Format, static_cast<std::uint32_t>(body.size()), Crc(body.data(), body.size())});
	return out + body;
}

auto Unpack(const std::string& bytes, Content& content) -> bool {
	Reader  in {bytes};
	Top     top {};
	Content out;
	if (bytes.size() > Most || !in.Take(top) || std::memcmp(top.mark, Mark, sizeof(Mark)) != 0 || top.format != Format || top.size != bytes.size() - in.at || top.crc != Crc(bytes.data() + in.at, bytes.size() - in.at)) return false;
	std::uint32_t count = 0;
	if (!in.Take(out.next) || !in.Take(out.alive) || !in.Take(count) || !Ours(out.next)) return false;
	std::set<std::uint32_t> ids;
	for (std::uint32_t i = 0; i < count; ++i) {
		Piece         one;
		std::uint32_t state = 0, marks = 0;
		if (!in.Take(one.id) || !in.Take(state) || !in.Take(marks) || !in.Take(one.mode) || !in.Take(one.to) || !in.Take(one.ask) || !in.Take(one.item) || state > 3 || marks > 3 || (marks > 1 && state != 3) || !Ours(one.id) || one.id >= out.next || !ids.insert(one.id).second) return false;
		one.state = static_cast<State>(state);
		one.doubt = (marks & 1) != 0;
		one.back  = (marks & 2) != 0;
		out.pieces.push_back(std::move(one));
	}
	if (in.at != bytes.size()) return false;
	content = std::move(out);
	return true;
}

void Store::Open() {
	std::string bytes;
	Content     read;
	const auto  got = disk_.Read(bytes);
	good_ = got == Disk::Got::None || (got == Disk::Got::Data && Unpack(bytes, read));
	// what could not be written the last time is still known
	std::erase_if(read.pieces, [&](const Piece& p) { return gone_.count(p.id) != 0; });
	if (good_) for (auto& one : read.pieces) if (const Piece* old = Find(one.id); old != nullptr) {
		one.doubt = one.doubt || old->doubt;
		one.back  = one.state == State::Coming && (one.back || (late_ && old->back));
	}
	now_ = good_ ? std::move(read) : Content {};
}

auto Store::Find(std::uint32_t id) const -> const Piece* {
	const auto at = std::find_if(now_.pieces.begin(), now_.pieces.end(), [&](const Piece& p) { return p.id == id; });
	return at == now_.pieces.end() ? nullptr : &*at;
}

auto Store::Write(Content next) -> bool {
	if (!good_ || !disk_.Write(Pack(next))) return false;
	now_ = std::move(next);
	gone_.clear();
	late_ = false;
	return true;
}

auto Store::Add(Piece piece, std::int64_t now, std::uint32_t again) -> std::uint32_t {
	Content next = now_;
	for (auto& one : next.pieces) if (one.id == again && one.state == State::Coming && one.back && one.to == piece.to) {   // also from before he was turned into another version of the game
		piece.id   = again;
		one        = std::move(piece);
		next.alive = now;
		return Write(std::move(next)) ? again : 0;
	}
	if (next.next == UINT32_MAX) return 0;
	const auto id = piece.id = next.next++;
	next.alive    = now;
	next.pieces.push_back(std::move(piece));
	return Write(std::move(next)) ? id : 0;
}

auto Store::Set(const Piece& piece, std::int64_t now) -> bool {
	Content next = now_;
	if (now != 0) next.alive = now;
	for (auto& one : next.pieces) if (one.id == piece.id) {
		one = piece;
		return Write(std::move(next));
	}
	return false;
}

auto Store::Erase(std::uint32_t id) -> bool {
	if (std::erase_if(now_.pieces, [&](const Piece& p) { return p.id == id; }) != 0) gone_.insert(id);
	return good_ && (gone_.count(id) == 0 || Write(now_));
}

void Store::NotBefore(std::uint32_t id) { if (Ours(id) && id < UINT32_MAX && now_.next <= id) now_.next = id + 1; }   // written with the next entry

auto Store::Waits() const -> bool { return std::any_of(now_.pieces.begin(), now_.pieces.end(), [](const Piece& p) { return (p.state == State::Coming && !p.back) || p.state == State::Out; }); }

void Store::Back(std::uint32_t id) {
	for (auto& one : now_.pieces) if (one.id == id && one.state == State::Coming) {
		one.back = late_ = true;                               // in memory in any case, as "doubt"
		(void)Write(now_);
	}
}

auto Store::Alive(std::int64_t now, const std::set<std::uint32_t>& doubt) -> bool {
	for (auto& one : now_.pieces) if (doubt.count(one.id) != 0) one.doubt = true;   // in memory in any case: every later write takes it along
	if (!Waits() && gone_.empty() && !late_) return true;     // what could not be written is tried again too
	Content next = now_;
	next.alive   = now;
	return Write(std::move(next));
}

// ---- in and back -------------------------------------------------------------------------------------------------------------------------------------------------------

auto In(Store& store, const Piece& piece, std::int64_t now, Steps& steps, std::uint32_t& id, std::string& why, std::uint32_t again) -> Went {
	Piece coming = piece;
	coming.state = State::Coming;
	coming.doubt = coming.back = false;
	const Piece* const at  = again != 0 ? store.Find(again) : nullptr;
	const Piece        old = at != nullptr ? *at : Piece {};
	id           = store.Add(std::move(coming), now, again);   // 1. first of all: from here on it can not be lost
	if (id == 0) {
		why = "the vault can not be written now";
		return Went::No;
	}
	if (!steps.Number(id, true)) {                             // 2. saved together with the character who does not wear it any more
		if (old.id == id) (void)store.Set(old);                // as before. Not written: the next start asks at the worst
		else (void)store.Erase(id);
		why = "the loader did not take the note for your character";
		return Went::No;
	}
	steps.Destroy();                                           // 3.
	const Look look = steps.Where();                           // 4. what the game answered does not count
	if (look == Look::Gone) return Went::In;
	if (look == Look::Unknown) {
		(void)store.Alive(now, {id});                          // it may still be there: the number alone proves nothing then
		why = "nobody can see now whether it is gone";
		return Went::Unknown;
	}
	why = "the game did not give it away";
	return Back(store, id, steps) ? Went::No : Went::Unknown;   // not worn: the vault keeps its note of it
}

auto Back(Store& store, std::uint32_t id, Steps& steps) -> bool {
	Look look = steps.Where();
	if (const Piece* const at = store.Find(id); at == nullptr || at->state != State::Coming || at->back) return look == Look::Worn;   // never made from an entry that is done
	if (look == Look::Gone) {
		steps.Make();
		look = steps.Where();
		if (look == Look::Worn) {
			steps.Renew();
			look = steps.Where();
		}
	}
	if (look == Look::Elsewhere) {
		steps.PutOn();
		look = steps.Where();
	}
	if (look == Look::Unknown) (void)store.Alive(store.LastAlive(), {id});   // may be there: then the number proves nothing
	if (look == Look::Gone || look == Look::Unknown) return false;   // stays Coming: not lost, the next start decides
	// It is there. Without the number the next start asks when it is gone then; with it the vault would give it back by itself.
	if (!steps.Number(id, false)) (void)store.Alive(store.LastAlive(), {id});
	if (look != Look::Worn) return false;
	store.Back(id);                                            // not erased: his last save can be one without it
	return true;
}

// ---- out ------------------------------------------------------------------------------------------------------------------------------------------------------------------

auto TakeOut(Store& store, std::uint32_t id, const std::string& who, std::int64_t now, const std::function<bool()>& make) -> Taken {
	const Piece* const at = store.Find(id);
	if (at == nullptr || at->state != State::Here) return Taken::NotWritten;
	const Piece here = *at;
	Piece       out  = here;
	out.state = State::Out;
	out.to    = who;
	out.doubt = false;
	if (!store.Set(out, now)) return Taken::NotWritten;        // first of all: a game that ends now must not leave two
	if (make()) return Taken::Made;
	(void)store.Set(here);                                     // not written: it stays Out, and his next start puts it back
	return Taken::NotMade;
}

// ---- a character comes ------------------------------------------------------------------------------------------------------------------------------------------------------

auto Decide(const Facts& f) -> Do {
	if (f.other) {                                             // only when it waits for him: nobody else could end that. Whoever plays in its own mode is asked
		if (f.there == There::Yes) return Do::End;
		if (f.state == State::Waiting) return Do::AskAll;
		if (!f.known || f.there == There::Blind || f.corpse) return Do::Leave;
		if (!f.apart && ((f.state == State::Out && f.number) || (f.back && !f.number))) return Do::End;   // saved with him
		return Do::AskAll;
	}
	if (f.state == State::Waiting) return f.gone ? Do::AskAll : Do::Leave;   // the one who was asked is gone
	if (f.there == There::Yes) return Do::End;                 // what is there is not in the vault
	if (f.back) {
		// He had it again in that game. Only a save from the moments in between does not have it, and that one has the number. No number in data that belongs to
		// the save = saved after that (or before it all): then what became of the item is his own business.
		if (f.gone) return Do::End;
		if (!f.mine || !f.known) return Do::Leave;
		if (!f.number && !f.apart) return Do::End;
		if (f.there == There::Blind || f.corpse) return Do::Leave;
		return f.apart || f.doubt ? Do::Ask : Do::Here;
	}
	if (f.state == State::Here) return Do::Leave;
	if (f.gone) return Do::AskAll;                             // nobody can bring it back by coming
	if (!f.mine || !f.known) return Do::Leave;
	if (f.state == State::Out && f.number && !f.apart) return Do::End;   // saved with him
	if (f.there == There::Blind || (f.corpse && (!f.number || f.apart))) return Do::Leave;   // not known
	if (f.doubt || f.apart || (f.state == State::Coming && !f.number)) return Do::Ask;   // apart: an older save. The number is from another moment, and the piece may have been changed since (runes put in): not known again
	return Do::Here;
}

auto AtStart(Store& store, const Comer& comer, Sight& sight) -> std::vector<Decision> {
	std::vector<Decision> out;
	if (!store.Good()) return out;
	for (const auto* list : {&comer.in, &comer.got}) if (!list->empty()) store.NotBefore(*list->rbegin());
	// Was somebody here without us, or has this one something that may be it? That goes into the entries before "alive" gets a new time: the one it matters
	// for may come much later.
	std::set<std::uint32_t> doubt;
	for (const auto& piece : store.All()) if (piece.state == State::Coming || piece.state == State::Out)
		if (sight.Played(piece.mode, store.LastAlive()) || (piece.mode == comer.mode && sight.Is(piece) == There::Blind)) doubt.insert(piece.id);
	(void)store.Alive(comer.now, doubt);
	const auto pieces = store.All();                           // a copy: the store changes under way
	for (const auto& piece : pieces) {
		const bool other = piece.mode != comer.mode;
		if (other && (piece.state == State::Here || piece.to != comer.who)) continue;
		Facts f;
		f.other  = other;
		f.state  = piece.state;
		f.mine   = piece.to == comer.who;
		f.there  = piece.state == State::Waiting && !other ? There::No : sight.Is(piece);
		f.corpse = comer.corpse;
		f.apart  = comer.apart;
		const bool coming = piece.state == State::Coming;
		if (piece.state != State::Here && !piece.to.empty()) f.gone = f.mine ? comer.fresh : sight.Gone(piece.to, piece.mode);
		if (coming || piece.state == State::Out) {
			f.known  = coming ? comer.inKnown : comer.gotKnown;
			f.number = (coming ? comer.in : comer.got).count(piece.id) != 0;
			f.doubt  = piece.doubt;
			f.back   = piece.back;
		}
		Decision d {piece, Decide(f), true};
		if (d.what == Do::Leave) continue;
		if (d.what == Do::End) d.written = store.Erase(piece.id);
		else {
			Piece next = piece;
			next.doubt = next.back = false;
			next.state = d.what == Do::Here ? State::Here : State::Waiting;
			next.to    = d.what == Do::Ask ? comer.who : std::string();
			next.ask   = d.what == Do::Here ? std::string() : piece.state == State::Waiting ? piece.ask : sight.Question(piece);
			d.written  = store.Set(next);
		}
		out.push_back(std::move(d));
	}
	return out;
}

}  // namespace VaultIn
