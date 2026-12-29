// SPDX-License-Identifier: MIT OR Apache-2.0
// Focused offline ABI marshalling test. Compile this standalone source with
// official_compat/lez_core_ffi_marshalling.cpp and the pinned Core FFI header
// and library. No wallet is opened, no network or signing operation is called.
#include "../src/official_compat/lez_core_ffi_marshalling.h"
#include <cassert>
#include <cstring>
#include <iostream>

#ifdef NDEBUG
#error "Compile this focused assertion test without NDEBUG"
#endif

int main()
{
    FfiBytes32 payer{};
    std::memset(payer.data,0xab,sizeof(payer.data));
    FfiTransactionResult r{};
    r.success=true;r.is_dry_run=true;r.fee.kind=FfiFeeKind_Public;
    r.fee.public_fee.payer=payer;r.fee.public_fee.gas_limit=427248;
    auto wide=[](FfiU128& u,uint64_t n) {
        for (size_t i=0;i<8;i++) u.data[i]=uint8_t(n>>(8*i));
    };
    wide(r.fee.public_fee.max_fee,5304568);
    r.dry_run.fee_state.height=10;r.dry_run.wire_bytes=235823;
    r.dry_run.cycles=423751;
    wide(r.dry_run.fee_at_head,5276592);wide(r.dry_run.reserve_at_head,5304568);
    auto sanitize=[&](const FfiTransactionResult& f,bool dry=true,
                      FfiOperationError code=FfiOperationError_Success) {
        const auto j=nlohmann::json::parse(marshalling::ownedPrivateTokenResultToJson(&f,code,dry,payer));
        assert(!j.contains("secrets")&&!j.contains("secrets_data"));
        assert(j.dump().find("TOP_SECRET")==std::string::npos);
        return j;
    };
    auto rejected=[&](const FfiTransactionResult& f,bool dry=true,
                      FfiOperationError code=FfiOperationError_Success) {
        const auto j=sanitize(f,dry,code);
        assert(j["success"]==false && j["error"]=="token_result_unverified" &&
               j["is_dry_run"]==false && j["dry_run"].is_null() && j["fee"].is_null());
        return j;
    };
    auto j=sanitize(r);
    assert(j["success"]==true&&j["is_dry_run"]==true&&j["tx_hash"]=="");
    assert(j["fee"]["max_fee"]=="5304568"&&j["fee"]["gas_limit"]=="427248");
    // Empty ABI boxed-slice pointer must not be dereferenced.
    auto bad=r;bad.secrets_data=reinterpret_cast<const FfiBytes32*>(1);
    assert(sanitize(bad)["success"]==true);
    bad.secrets_size=1;rejected(bad);
    char raw[]="TOP_SECRET revert data";
    bad=r;bad.dry_run.revert_reason=raw;rejected(bad);
    bad=r;bad.dry_run.claims=1;rejected(bad);
    bad=r;wide(bad.dry_run.swept,1);rejected(bad);
    bad=r;bad.dry_run.headroom_blocks=1;rejected(bad);
    bad=r;wide(bad.dry_run.headroom_reserve,1);rejected(bad);
    bad=r;bad.dry_run.fee_state.height=0;rejected(bad);
    bad=r;bad.dry_run.wire_bytes=0;rejected(bad);
    bad=r;bad.fee.public_fee.gas_limit=409763;rejected(bad);
    bad=r;bad.fee.public_fee.tip=1;rejected(bad);
    bad=r;bad.fee.public_fee.payer.data[0]^=1;rejected(bad);
    bad=r;bad.fee.kind=FfiFeeKind_Private;rejected(bad);
    bad=r;wide(bad.fee.public_fee.max_fee,5304567);rejected(bad);
    bad=r;wide(bad.dry_run.fee_at_head,5304569);rejected(bad);
    bad=r;wide(bad.dry_run.reserve_at_head,0);rejected(bad);
    bad=r;bad.success=false;rejected(bad);
    rejected(r,true,FfiOperationError_InternalError);
    rejected(r,false);
    std::string hash(64,'a');
    bad=r;bad.tx_hash=hash.data();
    // Even a malformed result that carries a canonical hash is a lookup
    // hint. Never disguise it as a safe unsigned result.
    assert(rejected(bad)["tx_hash"]==hash);
    bad.is_dry_run=false;
    // Stock LEZ returns one shared secret per private account state on
    // actual submission. The sanitizer must not dereference it.
    assert(rejected(bad,false)["tx_hash"]==hash); // missing slot
    bad.secrets_size=1;assert(rejected(bad,false)["tx_hash"]==hash); // null slot
    bad.secrets_data=reinterpret_cast<const FfiBytes32*>(1);
    assert(sanitize(bad,false)["success"]==true);
    assert(sanitize(bad,false)["tx_hash"]==hash);
    assert(rejected(bad,false,FfiOperationError_InternalError)["tx_hash"]==hash);
    bad.secrets_size=2;
    assert(rejected(bad,false)["tx_hash"]==hash); // extra slots
    bad=r;bad.is_dry_run=false;bad.tx_hash=raw;
    assert(rejected(bad,false)["tx_hash"]=="");
    bad.tx_hash=nullptr;rejected(bad,false);
    std::cout<<"PASS sanitized public-payer private-token FFI results and hash hints\n";
}
