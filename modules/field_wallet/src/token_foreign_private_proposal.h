// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "transaction_request_store.h"

namespace field::token_review {

inline constexpr std::string_view kForeignPublicProposal="token-public-to-foreign-private-v1/";
inline constexpr std::string_view kForeignPrivateProposal="token-private-to-foreign-private-v1/";

struct ForeignTokenClaimedMetadata {
    std::string init_tx, init_payer;
};
// Presentation-only metadata from an exact persisted link. This does not
// authenticate a token holding or authorize a proposal. The Rust verifier
// must independently derive these facts at queue/review/dispatch.
inline std::optional<ForeignTokenClaimedMetadata> foreignTokenClaimedMetadata(std::string_view link) {
    if(!foreignTokenReceiveRequestSyntax(link))return std::nullopt;
    link.remove_prefix(std::string_view("field-token-receive:v1:").size());
    constexpr std::string_view alphabet="ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
    std::vector<uint8_t> bytes;bytes.reserve(1496);
    uint32_t bits=0;unsigned count=0;
    for(char c:link) {
        const auto n=alphabet.find(c);if(n==std::string_view::npos)return std::nullopt;
        bits=(bits<<6)|static_cast<uint32_t>(n);count+=6;
        if(count>=8){count-=8;bytes.push_back(static_cast<uint8_t>(bits>>count));}
    }
    if(bytes.size()!=1496)return std::nullopt;
    auto hex32=[&](size_t start) {
        return loaderBytesHex(std::vector<uint8_t>(bytes.begin()+start,bytes.begin()+start+32));
    };
    return ForeignTokenClaimedMetadata{hex32(1360),hex32(1432)};
}
struct ForeignTokenProposal {
    std::string definition, amount_le16, receive_request, route;
};

inline bool foreignTokenProposalPrefix(std::string_view payload) {
    return payload.starts_with(kForeignPublicProposal)||payload.starts_with(kForeignPrivateProposal);
}
inline std::optional<ForeignTokenProposal> parseForeignTokenProposal(std::string_view payload) {
    const bool priv=payload.starts_with(kForeignPrivateProposal);
    if(!priv&&!payload.starts_with(kForeignPublicProposal))return std::nullopt;
    payload.remove_prefix(priv?kForeignPrivateProposal.size():kForeignPublicProposal.size());
    // Exact fixed fields and lengths; never allow generic program fallback.
    if(payload.size()!=64+1+32+1+2018||payload[64]!='/'||payload[97]!='/')return std::nullopt;
    std::string definition(payload.substr(0,64)),amount(payload.substr(65,32)),link(payload.substr(98));
    if(!isProgramCallId(definition)||!foreignTokenReceiveRequestSyntax(link)||
       amount.find_first_not_of("0123456789abcdef")!=std::string::npos||amount.find_first_not_of('0')==std::string::npos)return std::nullopt;
    return ForeignTokenProposal{std::move(definition),std::move(amount),std::move(link),
        priv?kForeignPrivateSource:kForeignPublicSource};
}
}
