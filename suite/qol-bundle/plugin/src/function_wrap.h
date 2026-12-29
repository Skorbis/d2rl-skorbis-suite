// Skorbis QoL Bundle - one wrap around one function of the game, through the loader (it can take it off again). Check the bytes first (SkCall::May).
#pragma once

#include <D2RLPlugin/api.h>
#include <D2RLPlugin/mutations.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <thread>

namespace SkWrap {

// next = the way on to the game's function. revision: 0 = any, else only this version of the loader's own function. Returns why not, nullptr = it is there.
inline auto Put(const D2RL::PluginContext* context, const D2RL::MutationService* service, std::uint64_t rva, void* wrapper, std::uint32_t revision,
	D2RL::Mutations::TransactionHandle& transaction, void*& next) noexcept -> const char* {
	using namespace D2RL::Mutations;
	next = nullptr;
	if (service->beginTransaction(context, &transaction) != Result::Success) {
		transaction = InvalidTransactionHandle;
		return "the loader gave no transaction";
	}
	const FunctionWrapRequest request {.structSize = FunctionWrapRequestSize, .flags = 0, .priority = 0, .reserved = 0, .functionRva = rva, .expectedRevision = revision, .reserved2 = 0,
		.wrapper = wrapper};
	OperationHandle one = 0;
	CommitResult    done {};
	done.structSize = CommitResultSize;
	if (service->stageFunctionWrap(context, transaction, &request, &one) != Result::Success || service->commit(context, transaction, &done) != Result::Success) {
		(void)service->cancelTransaction(context, transaction);
		transaction = InvalidTransactionHandle;
		return "the loader refused the wrap";
	}
	if (service->getFunctionWrapNext(context, transaction, one, &next) != Result::Success || next == nullptr) {
		(void)service->revertTransaction(context, transaction);
		transaction = InvalidTransactionHandle;
		return "the loader gave no way back to the game's function";
	}
	return nullptr;
}

inline void Remove(const D2RL::PluginContext* context, const D2RL::MutationService* service, D2RL::Mutations::TransactionHandle& transaction) noexcept {
	if (service != nullptr && transaction != D2RL::Mutations::InvalidTransactionHandle) (void)service->revertTransaction(context, transaction);
	transaction = D2RL::Mutations::InvalidTransactionHandle;
}

// The game's own function behind the wrap. The wrap is live a moment before its place is stored, so a call of another thread in that moment waits for it (up to 200 ms).
template <class Fn> auto Original(const std::atomic<Fn>& next) noexcept -> Fn {
	Fn fn = next.load(std::memory_order_acquire);
	for (int i = 0; fn == nullptr && i < 200; ++i) { std::this_thread::sleep_for(std::chrono::milliseconds(1)); fn = next.load(std::memory_order_acquire); }
	return fn;
}

}  // namespace SkWrap
