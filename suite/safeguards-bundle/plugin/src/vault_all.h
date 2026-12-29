// Skorbis Safeguards Bundle - "Take all out": which entry is the next one and what is said at the end. Header only, no game in here (tests/vault_tip_tests.cpp).
//
// It takes nothing out itself. vault.cpp asks for the next number, takes that one out the same way as after a click on it, and tells what came of it. Only then
// the next one is asked for, so there is never more than one item on its way, and a game that ends leaves everything as after a click on that one item.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace VaultAll {

enum class Went {
	Not,       // this one stays, for a reason of its own
	Taken,
	NoRoom,
	Stop,      // nothing more can be taken out now
};

struct One { std::uint32_t id = 0; int w = 0, h = 0; };   // 0 x 0 = gold

class Run {
public:
	void Start(std::vector<One> list) {   // one that is still going on goes on
		if (On()) return;
		*this = {};
		list_ = std::move(list);
	}
	void End() { over_ = true; }                                                              // no more after the one that is on its way
	auto On() const -> bool { return Asked() || (!over_ && at_ < list_.size()); }
	auto Asked() const -> bool { return asked_ != 0; }
	auto Waits(std::uint32_t id) const -> bool { return id != 0 && id == asked_; }

	auto Gold() const -> bool { return Asked() && list_[at_ - 1].w <= 0; }                    // the one that is on its way
	auto OnlyGold() const -> bool { return Items() == 0; }                                    // then Text says the same as its answer

	// The next one to take out, 0 = none (now). What is as large as one that found no room is not tried: the inventory only gets fuller.
	// here(id) = it is still in the vault. One that was clicked meanwhile is out already: it is not asked for and not counted.
	template <class Here> auto Next(Here&& here) -> std::uint32_t {
		for (; !Asked() && !over_ && at_ < list_.size(); ++at_) {
			while (at_ < list_.size() && !here(list_[at_].id)) list_.erase(list_.begin() + static_cast<std::ptrdiff_t>(at_));
			if (at_ >= list_.size()) break;
			const One& one = list_[at_];
			if (one.w > 0 && NoRoomFor(one)) { ++noRoom_; continue; }
			asked_ = one.id;
		}
		return asked_;
	}
	void Answer(Went went, const std::string& words) {
		if (!Asked()) return;
		const One one = list_[at_ - 1];
		asked_ = 0;
		if (one.w <= 0) {
			gold_ = words;
			goldOut_ = words.find("gold taken out") != std::string::npos;
			if (went == Went::Stop) { over_ = true; why_ = words; }
			return;
		}
		switch (went) {
		case Went::Taken: ++taken_; break;
		case Went::NoRoom: ++noRoom_; full_.push_back(one); break;
		case Went::Not: ++stays_; break;
		case Went::Stop: ++stays_; over_ = true; why_ = words; break;
		}
	}

	auto Text() const -> std::string {
		const std::string text = ItemText();
		return goldOut_ && Items() > 0 ? text + (text.empty() ? "" : " ") + Sentence(gold_) : text;
	}

private:
	auto ItemText() const -> std::string {
		const int  items = Items();
		const int  left = items - taken_;
		const auto n    = [](int count) { return std::to_string(count) + (count == 1 ? " item" : " items"); };
		if (items == 0) return Sentence(gold_);
		if (left == 0) return items > 1 ? "All " + n(items) + " taken out." : n(items) + " taken out.";
		std::string out = taken_ > 0 ? n(taken_) + " taken out. " : noRoom_ == 0 || !why_.empty() ? "Nothing taken out. " : "";
		if (!why_.empty()) return out + n(left) + " left in the vault: " + why_ + ".";
		if (noRoom_ > 0) out += "No room for " + (taken_ > 0 ? std::to_string(noRoom_) + " more" : n(noRoom_));
		if (noRoom_ == left) return out + (left == 1 ? ", it stays in the vault." : ", they stay in the vault.");
		return out + (noRoom_ > 0 ? ". " : "") + std::to_string(left) + (left == 1 ? " is" : " are") + " left in the vault" + (stays_ > 0 ? ", the chat says why." : ".");
	}
	auto Items() const -> int {
		int items = 0;
		for (const auto& one : list_) items += one.w > 0 ? 1 : 0;
		return items;
	}
	static auto Sentence(std::string text) -> std::string {
		if (text.empty()) return text;
		if (text[0] >= 'a' && text[0] <= 'z') text[0] = static_cast<char>(text[0] - 32);
		return text + ".";
	}
	auto NoRoomFor(const One& one) const -> bool {
		for (const auto& big : full_) if (one.w >= big.w && one.h >= big.h) return true;
		return false;
	}

	std::vector<One> list_, full_;
	std::size_t      at_ = 0;                  // the one after the last that was asked for
	std::uint32_t    asked_ = 0;
	int              taken_ = 0, noRoom_ = 0, stays_ = 0;
	bool             over_ = false, goldOut_ = false;
	std::string      why_, gold_;
};

}  // namespace VaultAll
