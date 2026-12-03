#pragma once

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>

namespace field {

// LEZ account creation mutates a live key tree; save is separate. Logos can
// dispatch another inbound call in a nested event loop while an outbound LEZ
// call waits. Never block that thread on a mutex held across the outbound
// call: a contending operation gets Busy without touching LEZ instead.
class AccountPersistenceState {
public:
    enum class Status { Verified, Busy, Unverified };

    struct CreateResult {
        Status status;
        std::string account_id; // empty unless save and directory sync succeeded
    };

    class ReadGuard {
    public:
        ReadGuard(const ReadGuard&) = delete;
        ReadGuard& operator=(const ReadGuard&) = delete;
        ReadGuard(ReadGuard&& other) noexcept
            : status(other.status), verified(other.verified), owner_(other.owner_)
        {
            other.owner_ = nullptr;
        }
        ~ReadGuard()
        {
            if (owner_)
                owner_->state_.fetch_sub(1);
        }

        Status status;
        bool verified;

    private:
        friend class AccountPersistenceState;
        ReadGuard(const AccountPersistenceState* owner, Status current)
            : status(current), verified(current == Status::Verified), owner_(owner) {}
        const AccountPersistenceState* owner_;
    };

    [[nodiscard]] Status status() const
    {
        const uint32_t state = state_.load();
        if (state & kUnverified)
            return Status::Unverified;
        return (state & kCreating) ? Status::Busy : Status::Verified;
    }

    [[nodiscard]] ReadGuard read() const
    {
        uint32_t state = state_.load();
        for (;;) {
            if (state & kUnverified)
                return ReadGuard(nullptr, Status::Unverified);
            if ((state & kCreating) || (state & kReadersMask) == kReadersMask)
                return ReadGuard(nullptr, Status::Busy);
            if (state_.compare_exchange_weak(state, state + 1))
                return ReadGuard(this, Status::Verified);
        }
    }

    template<class Create, class Save, class Sync>
    [[nodiscard]] CreateResult createAndPersist(
        Create&& create, Save&& save, Sync&& sync)
    {
        uint32_t expected = 0;
        if (!state_.compare_exchange_strong(expected, kCreating))
            return {(expected & kUnverified) ? Status::Unverified : Status::Busy, {}};

        try {
            // A transport error can occur after LEZ mutates its in-memory tree.
            const std::optional<std::string> account_id = create();
            if (account_id.has_value() && !account_id->empty() &&
                save() && sync()) {
                state_.store(0);
                return {Status::Verified, *account_id};
            }
        } catch (...) {
            // An exception from any stage has the same uncertain outcome.
        }
        state_.store(kUnverified);
        return {Status::Unverified, {}};
    }

private:
    static constexpr uint32_t kCreating = uint32_t{1} << 30;
    static constexpr uint32_t kUnverified = uint32_t{1} << 31;
    static constexpr uint32_t kReadersMask = kCreating - 1;
    mutable std::atomic<uint32_t> state_{0};
};

} // namespace field
