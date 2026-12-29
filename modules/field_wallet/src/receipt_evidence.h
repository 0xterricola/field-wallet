// SPDX-License-Identifier: MIT OR Apache-2.0
#pragma once
#include "fee_integer.h"
#include "zone_binding.h"
#include "provider_validation.h"
namespace field {
inline constexpr const char* kReceiptFormat="field-sequencer-receipt/1";
inline bool receiptEndpointPinned(const std::string& zone,const std::string& endpoint) {
    for(const auto& pin:kZonePins)if(pin.zone_id==zone&&pin.sequencer==endpoint&&isValidZonePin(pin))return true;
    return false;
}
inline bool validSequencerReceipt(const nlohmann::json& r,const std::string& hash,const std::string& zone) {
    try {
        if(!r.is_object()||r.size()!=14||r.at("ok")!=true||r.at("format")!=kReceiptFormat||r.at("status")!="found"||
           !isCanonicalTxHash(hash)||r.at("hash")!=hash||r.at("zone")!=zone||
           !receiptEndpointPinned(zone,r.at("endpoint").get<std::string>())||!r.at("success").is_boolean())return false;
        for(const auto* field:{"block","gas_exec","gas_stor"})if(!isU64Decimal(r.at(field).get<std::string>()))return false;
        if(r.at("block")=="0")return false;
        for(const auto* field:{"fee_base","tip","refund","charged"})if(!isU128Decimal(r.at(field).get<std::string>()))return false;
        auto base=detail::parseU128Decimal(r.at("fee_base").get<std::string>());
        auto tip=detail::parseU128Decimal(r.at("tip").get<std::string>());
        auto charged=detail::parseU128Decimal(r.at("charged").get<std::string>());
        return base&&tip&&charged&&*charged>=*base&&*charged-*base==*tip;
    } catch(const nlohmann::json::exception&) {return false;}
}
}
