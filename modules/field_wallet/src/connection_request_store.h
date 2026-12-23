#pragma once

#include "provider_permissions.h"

#include <algorithm>
#include <array>
#include <limits>
#include <set>
#include <unistd.h>
#include <stdlib.h>
#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace field {

struct ConnectionContext {
    std::string wallet_scope;
    std::string zone_id;
    std::uint64_t generation = 0;

    bool operator==(const ConnectionContext&) const = default;

    bool valid() const
    {
        return !wallet_scope.empty() &&
               !zone_id.empty() &&
               generation != 0;
    }
};

enum class ConnectionStatus {
    Pending,
    Approved,
    Rejected
};

struct ConnectionRequest {
    std::string id;
    std::string caller_key;
    std::string module_name;
    std::string module_instance;
    ConnectionContext context;
    std::set<Capability> capabilities;
    ConnectionStatus status = ConnectionStatus::Pending;
};

inline bool validConnectionRequestId(const std::string& id)
{
    if (id.size() != 32)
        return false;

    bool nonzero = false;

    for (const char c : id) {
        if (!((c >= '0' && c <= '9') ||
              (c >= 'a' && c <= 'f')))
            return false;

        nonzero |= c != '0';
    }

    return nonzero;
}

// Generate 128 bits of randomness through the operating system.
// A failed entropy request must never fall back to predictable IDs.
inline std::optional<std::string> secureConnectionRequestId()
{
    std::array<unsigned char, 16> bytes{};

#if defined(__APPLE__)
    ::arc4random_buf(bytes.data(), bytes.size());
#elif defined(__linux__)
    if (::getentropy(bytes.data(), bytes.size()) != 0)
        return std::nullopt;
#else
    return std::nullopt;
#endif

    constexpr char hex[] = "0123456789abcdef";
    std::string id;
    id.reserve(32);

    for (const auto byte : bytes) {
        id.push_back(hex[byte >> 4]);
        id.push_back(hex[byte & 15]);
    }

    if (!validConnectionRequestId(id))
        return std::nullopt;

    return id;
}

inline bool validConnectionCapability(Capability capability)
{
    switch (capability) {
    case Capability::AccountIdentityRead:
    case Capability::AccountBalanceRead:
    case Capability::TransactionPropose:
    case Capability::PublicProgramPropose:
    case Capability::PrivateAccountAccess:
        return true;
    }

    return false;
}

// Session-local request model. The module must authenticate callers,
// generate IDs securely, serialize transitions and invalidate this
// store whenever the wallet context changes.
class ConnectionRequestStore {
public:
    static constexpr std::size_t capacity = 128;

    bool create(ConnectionRequest request)
    {
        if (!validConnectionRequestId(request.id) ||
            request.caller_key.empty() ||
            request.module_name.empty() ||
            !request.context.valid() ||
            request.context.generation != generation_ ||
            request.capabilities.empty() ||
            request.status != ConnectionStatus::Pending)
            return false;

        for (const auto capability : request.capabilities)
            if (!validConnectionCapability(capability))
                return false;

        for (const auto& existing : requests_) {
            if (existing.id == request.id)
                return false;

            // No silent merging or expansion of pending requests.
            if (existing.caller_key == request.caller_key &&
                existing.status == ConnectionStatus::Pending)
                return false;
        }

        if (requests_.size() >= capacity) {
            const auto completed = std::find_if(
                requests_.begin(), requests_.end(),
                [](const auto& item) {
                    return item.status != ConnectionStatus::Pending;
                });

            // Never evict a pending approval.
            if (completed == requests_.end())
                return false;

            requests_.erase(completed);
        }

        requests_.push_back(std::move(request));
        return true;
    }

    std::optional<ConnectionStatus> statusForCaller(
        const std::string& id,
        const std::string& caller_key,
        const ConnectionContext& context) const
    {
        for (const auto& request : requests_)
            if (request.id == id &&
                request.caller_key == caller_key &&
                request.context == context)
                return request.status;

        return std::nullopt;
    }

    // Trusted wallet approval surface only.
    std::optional<ConnectionRequest> pending(
        const std::string& id,
        const ConnectionContext& context) const
    {
        for (const auto& request : requests_)
            if (request.id == id &&
                request.context == context &&
                request.status == ConnectionStatus::Pending)
                return request;

        return std::nullopt;
    }

    std::vector<ConnectionRequest> pendingAll(
        const ConnectionContext& context) const
    {
        std::vector<ConnectionRequest> result;

        for (const auto& request : requests_)
            if (request.context == context &&
                request.status == ConnectionStatus::Pending)
                result.push_back(request);

        return result;
    }

    // Approval may be recorded only after durable permission persistence.
    // The integrating module must enforce that ordering.
    bool finish(
        const std::string& id,
        const ConnectionContext& context,
        ConnectionStatus outcome)
    {
        if (outcome != ConnectionStatus::Approved &&
            outcome != ConnectionStatus::Rejected)
            return false;

        for (auto& request : requests_) {
            if (request.id == id &&
                request.context == context &&
                request.status == ConnectionStatus::Pending) {
                request.status = outcome;
                return true;
            }
        }

        return false;
    }

    // A disconnected app's requests in this context end as rejected, so its
    // status checks stop reporting an approval. Other callers and other
    // contexts are untouched. Returns how many requests changed.
    std::size_t closeForCaller(
        const std::string& caller_key,
        const ConnectionContext& context)
    {
        std::size_t closed = 0;
        for (auto& request : requests_) {
            if (request.caller_key == caller_key &&
                request.context == context &&
                request.status != ConnectionStatus::Rejected) {
                request.status = ConnectionStatus::Rejected;
                ++closed;
            }
        }
        return closed;
    }

    std::uint64_t generation() const
    {
        return generation_;
    }

    void invalidate()
    {
        requests_.clear();

        // Generation exhaustion permanently closes the session.
        if (generation_ != 0) {
            generation_ =
                generation_ == std::numeric_limits<std::uint64_t>::max()
                ? 0 : generation_ + 1;
        }
    }

    std::size_t size() const
    {
        return requests_.size();
    }

private:
    std::uint64_t generation_ = 1;
    std::vector<ConnectionRequest> requests_;
};

} // namespace field
