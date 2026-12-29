// SPDX-License-Identifier: MIT OR Apache-2.0
// Included inside field::official_lez, after Session. All methods below execute
// under Session mutex; callbacks do not recursively enter wallet RPC.
inline std::optional<Session::TokenCommonObservation> Session::tokenCommonLocked(
    const std::function<bool()>& current,bool need_packed) {
    using namespace marshalling;using namespace token_review;
    if(!leaseUsableLocked()||poisoned_||restore_allowed_||zone_!=kTokenDeployment.zone||!current||!current())return std::nullopt;
    char* ep=rust::sequencer(handle_);if(!ep)return std::nullopt;
    struct Free{char* p;~Free(){field_session_free_string(p);}} free{ep};
    const std::string endpoint(ep);
    if(!receiptEndpointPinned(zone_,endpoint.ends_with('/')?endpoint.substr(0,endpoint.size()-1):endpoint))return std::nullopt;
    auto read=[&](std::string_view address){return ownedPrivatePublicReadLocked(address);};
    auto trust=verifyCanonicalTokenTrust(zone_,kTokenDeployment.program,read,current);
    if(!trust||!current())return std::nullopt;
    TokenCommonObservation result{trust->trust,{}};
    if(need_packed){
        OwnedPrivateObservation o;
        if(!hexToBytes(trust->elf_hex,o.elf,static_cast<int>(kTokenDeployment.user_elf_size)))return std::nullopt;
        auto packed=ownedPrivateCatalogLocked(o);if(!packed)return std::nullopt;
        result.packed=std::move(*packed);
    }
    return result;
}
inline std::optional<FieldTokenReceiveVerify> Session::receiveVerifyLocked(const std::string& link,
    const std::string& definition,const token_review::TokenTrust& trust){
    using namespace marshalling;
    if(!token_review::foreignTokenReceiveRequestSyntax(link))return std::nullopt;
    FfiBytes32 zone{},program{},image{},def{};
    if(!hexToBytes32(zone_,&zone)||!hexToBytes32(std::string(kTokenDeployment.program),&program)||
        !hexToBytes32(std::string(kTokenDeployment.image),&image)||!hexToBytes32(definition,&def))return std::nullopt;
    if(trust.category!=token_review::kRegisteredImmutable&&trust.category!=token_review::kMutableTestnet)return std::nullopt;
    FieldTokenReceiveVerify v{};
    std::memcpy(v.zone,zone.data,32);std::memcpy(v.program,program.data,32);
    std::memcpy(v.image,image.data,32);std::memcpy(v.definition,def.data,32);
    v.immutable=trust.category==token_review::kRegisteredImmutable;
    v.link=reinterpret_cast<const uint8_t*>(link.data());v.link_len=link.size();return v;
}
inline std::optional<FieldTokenReceiveEvidence> Session::verifyLinkLocked(const std::string& link,
    const std::string& definition,const token_review::TokenTrust& trust,const token_review::ForeignPrivateIntent* anchor,FieldSessionStatus* verification_status){
    if(verification_status)*verification_status=FIELD_SESSION_INVALID_INPUT;
    auto request=receiveVerifyLocked(link,definition,trust);if(!request)return std::nullopt;
    if(anchor){
        FfiBytes32 head{},history{};
        if(!marshalling::hexToBytes32(anchor->verified_head,&head)||!marshalling::hexToBytes32(anchor->history_hash,&history)||!anchor->root.height)
            return std::nullopt;
        request->has_anchor=true;request->anchor_height=anchor->root.height;
        std::memcpy(request->anchor_head,head.data,32);std::memcpy(request->anchor_history,history.data,32);
    }
    FieldTokenReceiveEvidence out{};
    const auto result=field_session_token_receive_verify(handle_,&*request,&out);
    if(verification_status)*verification_status=result;
    if(result!=FIELD_SESSION_SUCCESS||
        marshalling::bytesToHex(out.link_hash,32)!=sha256Hex(link)||!out.init_height||!out.head_height)
        return std::nullopt;
    return out;
}
inline nlohmann::json tokenReceiveEvidenceJson(const FieldTokenReceiveEvidence& e){
    using namespace marshalling;
    return {{"recipient",bytesToHex(e.recipient,32)},{"requestHash",bytesToHex(e.link_hash,32)},
        {"initTx",bytesToHex(e.init_tx,32)},{"initPayer",bytesToHex(e.init_payer,32)},
        {"initCommitment",bytesToHex(e.commitment,32)},{"initBlock",bytesToHex(e.init_block,32)},
        {"initHeight",std::to_string(e.init_height)},{"initNonce",u128LeToDecimal(e.init_nonce)},
        {"verifiedHead",bytesToHex(e.head_hash,32)},{"historyHash",bytesToHex(e.history_hash,32)},
        {"headHeight",std::to_string(e.head_height)},{"recoveryBound",e.recovery_bound}};
}
inline std::optional<nlohmann::json> Session::verifyForeignTokenReceiveRequest(const std::string& link,const std::string& definition,FieldSessionStatus* status){
    if(status)*status=FIELD_SESSION_INVALID_INPUT;
    std::lock_guard guard(mutex_);
    const auto current=[&]{return leaseUsableLocked();};
    auto trust=tokenCommonLocked(current,false);if(!trust)return std::nullopt;
    FieldSessionStatus verification=FIELD_SESSION_INVALID_INPUT;
    auto e=verifyLinkLocked(link,definition,trust->trust,nullptr,&verification);
    if(status)*status=verification;
    if(!e){
        if(verification==FIELD_SESSION_HISTORY_PENDING||verification==FIELD_SESSION_HEAD_ADVANCED)
            return nlohmann::json{{"code","recipient_verification_in_progress"},{"retryable",true}};
        return std::nullopt;
    }
    FfiAccountList accounts{};
    if(rust::listAccounts(handle_,&accounts)!=FfiOperationError_Success)return std::nullopt;
    struct Free{FfiAccountList* a;~Free(){rust::freeAccounts(a);}} free{&accounts};
    if((accounts.count&&!accounts.entries)||accounts.count>100000)return std::nullopt;
    for(size_t i=0;i<accounts.count;++i)if(!std::memcmp(accounts.entries[i].account_id.data,e->recipient,32))return std::nullopt;
    return tokenReceiveEvidenceJson(*e);
}

// Shared checked quote parser. For an already-bound public foreign recipient,
// the modeled public-only quote has no private verification increment.
inline bool fillAsyncRootQuote(generic_approval::Review& root,const FeeReview& fee,const FfiFeeState& state,
    const std::string& balance,unsigned buffer,bool priv,bool has_proof,const generic_approval::Review* pinned,
    uint64_t claims,const std::string& swept,std::string& next) {
    using detail::u128;
    const auto funds=detail::parseU128Decimal(balance);
    const auto expected_payer=detail::base58AccountId(root.identity.signer);
    if(!expected_payer||fee.fee.payer!=*expected_payer||fee.fee.tip!="0"||!fee.fee.refund_to.empty()||!funds||
        !isU64Decimal(fee.report.fee_state_height)||!isU64Decimal(fee.report.cycles)||!isU64Decimal(fee.report.wire_bytes))
        return false;
    const uint64_t height=std::stoull(fee.report.fee_state_height),cycles=std::stoull(fee.report.cycles),wire=std::stoull(fee.report.wire_bytes);
    if(!height||height!=state.height||!wire||wire>state.max_gas_stor||cycles>UINT64_MAX-(has_proof?kPrivateVerifyGas:0))return false;
    root.height=height;root.wire_bytes=wire;root.estimated_fee=fee.report.fee_at_head;root.reserve_only=priv;
    if(priv){
        const auto reserve=detail::parseU128Decimal(fee.fee.reserve),est=detail::parseU128Decimal(fee.report.fee_at_head),
            claimed=detail::parseU128Decimal(swept),headroom=detail::parseU128Decimal(fee.report.headroom_reserve);
        if(fee.fee.kind!=FeeKind::Private||!has_proof||claims>4||!reserve||!*reserve||!est||!*est||*est>*reserve||
            !claimed||*funds>~u128(0)-*claimed||*funds+*claimed<*reserve||!headroom||*headroom<*reserve)return false;
        root.gas_limit=cycles+kPrivateVerifyGas;root.reserve_at_head=fee.fee.reserve;root.approved_maximum.clear();next=root.reserve_at_head;
    }else{
        if(fee.fee.kind!=FeeKind::Public||!isU64Decimal(fee.fee.gas_limit)||claims||swept!="0"||buffer>1000)return false;
        const uint64_t gas=std::stoull(fee.fee.gas_limit),measured=cycles+(has_proof?kPrivateVerifyGas:0);
        if(!gas||measured>gas||gas>state.max_gas_exec)return false;
        auto terms=[&](uint64_t g,uint64_t exec,uint64_t stor)->std::optional<u128>{
            const u128 a=u128(g)*exec,b=u128(wire)*stor;
            if(a>~u128(0)-b)return std::nullopt;return a+b;};
        const auto reserve=terms(gas,state.base_fee_exec,state.base_fee_stor),estimate=terms(measured,state.base_fee_exec,state.base_fee_stor),
            ceiling=terms(gas,state.next_base_fee_exec_ceiling,state.next_base_fee_stor_ceiling);
        if(!reserve||!*reserve||!estimate||!ceiling||nativeFeeDecimal(*reserve)!=fee.report.reserve_at_head||
            nativeFeeDecimal(*estimate)!=fee.report.fee_at_head)return false;
        std::optional<u128> maximum;
        if(pinned){if(fee.fee.max_fee!=pinned->approved_maximum)return false;maximum=detail::parseU128Decimal(pinned->approved_maximum);}
        else maximum=bufferedNativeFeeMaximum(fee.report.reserve_at_head,buffer);
        if(!maximum||*maximum<*reserve||*maximum>*funds)return false;
        root.gas_limit=gas;root.reserve_at_head=fee.report.reserve_at_head;root.approved_maximum=nativeFeeDecimal(*maximum);next=nativeFeeDecimal(*ceiling);
    }
    if(root.gas_limit>state.max_gas_exec)return false;
    if(pinned&&(root.height<pinned->height||root.wire_bytes!=pinned->wire_bytes||root.gas_limit!=pinned->gas_limit||
       (priv&&(root.reserve_at_head!=pinned->reserve_at_head||root.estimated_fee!=pinned->estimated_fee))||root.approved_maximum!=pinned->approved_maximum))
        return false;
    return generic_approval::reviewValid(root);
}
// Read-only ancestry check. The payer is the already-verified historical
// initialization payer, not a new signer or fee authority.
inline std::optional<FieldTokenReceiveInit> makeReceiveInit(const std::string&,const std::string&,
    const std::string&,const std::string&,const token_review::TokenTrust&,const std::vector<uint8_t>&);
inline TransferReply Session::foreignInvokeLocked(const ForeignPrepared& prepared,const ForeignTokenRequest& request,
    bool dry,uint64_t gas,const std::string& maximum,const std::function<bool()>& barrier){
    using namespace marshalling;using namespace token_review;
    if(!prepared.reply.review||!leaseUsableLocked()||!barrier)return ownedPrivateFailure("async_token_context_changed");
    const auto& intent=*prepared.reply.review;
    auto v=receiveVerifyLocked(request.link,request.definition,intent.trust);if(!v)return ownedPrivateFailure("async_token_link_invalid");
    FieldTokenForeignSend r{};r.request=*v;r.evidence=prepared.evidence;
    FfiBytes32 source{},state_hash{};uint8_t amount[16]{};
    if(!hexToBytes32(request.source,&source)||!hexToBytes32(intent.root.identity.root_state_hash,&state_hash)||
        !hexToU128(request.amount_le16,&amount))return ownedPrivateFailure("async_token_context_changed");
    std::memcpy(r.source,source.data,32);std::memcpy(r.amount,amount,16);std::memcpy(r.source_state_hash,state_hash.data,32);
    const bool priv=foreignPrivateSource(intent);r.source_public=!priv;
    r.packed_program=prepared.packed.data();r.packed_program_len=prepared.packed.size();
    FfiFeeParams fee{};fee.has_payer=true;fee.payer=source;fee.payer_is_public=!priv;
    if(priv){if(!maximum.empty())return ownedPrivateFailure("async_token_fee_invalid");}
    else if(!maximum.empty()){
        auto cap=detail::parseU128Decimal(maximum);
        const uint64_t increment=prepared.evidence.recovery_bound?0:kPrivateVerifyGas;
        if(!cap||!*cap||gas<increment)return ownedPrivateFailure("async_token_fee_invalid");
        fee.has_gas_limit=true;fee.gas_limit=gas-increment;fee.has_max_fee=true;
        for(unsigned n=0;n<16;++n)fee.max_fee.data[n]=uint8_t(*cap>>(8*n));
    }else if(!dry)return ownedPrivateFailure("async_token_fee_invalid");
    FfiFeeState actual{};
    if(rust::feeState(handle_,&actual)!=FfiOperationError_Success)
        return ownedPrivateFailure("async_token_context_changed");
    if(priv&&request.caller_key=="wallet:token"){
        uint64_t height=0;uint8_t head[32]{};
        if(field_session_head_identity(handle_,&height,&head)!=FIELD_SESSION_SUCCESS||height!=actual.height)
            return ownedPrivateFailure("token_quote_fee_state_unavailable");
        if(height>prepared.evidence.head_height){
            auto init=makeReceiveInit(zone_,request.definition,request.recipient,intent.init_payer,intent.trust,prepared.packed);
            if(init&&field_session_token_head_descendant(handle_,&*init,prepared.evidence.head_height,
                &prepared.evidence.head_hash,height,&head)==FIELD_SESSION_SUCCESS)
                return ownedPrivateFailure("token_quote_head_changed");
        }
        if(height!=prepared.evidence.head_height||std::memcmp(head,prepared.evidence.head_hash,32))
            return ownedPrivateFailure("async_token_context_changed");
    }
    if(feeStateToJson(actual)!=feeStateToJson(prepared.state)||(priv&&!ownedPrivateSyncLocked(actual))||!barrier())
        return ownedPrivateFailure("async_token_context_changed");
    const auto opts=rust::options(fee,dry);FieldSendResult raw{};
    auto transport=field_session_token_foreign_send(handle_,&r,&opts,&raw);auto code=rust::stockCode(transport,raw);
    rust::SendView view(raw);
    if(transport==FIELD_SESSION_POISONED||!leaseUsableLocked())poisoned_=true;
    if(raw.secret_count!=(dry?0u:priv?1u:0u)||(!dry&&!raw.has_hash)||(dry&&raw.has_hash)){
        auto out=nlohmann::json{{"success",false},{"tx_hash",view.hash},{"error","async_token_result_unverified"},{"is_dry_run",false}};
        return {FfiOperationError_InternalError,out.dump(),true,!poisoned_};
    }
    return {code,rust::transferJson(view,code,"async token result: "),true,!poisoned_};
}
inline Session::ForeignPrepared Session::foreignQuoteLocked(const ForeignTokenRequest& request,unsigned buffer,
    const token_review::ForeignPrivateIntent* pinned,const std::function<bool()>& current,const std::function<bool()>& preview){
    using namespace marshalling;using namespace token_review;
    ForeignPrepared out;out.reply.operation=ownedPrivateFailure("async_token_context_unverified");
    const bool priv=request.route==kForeignPrivateSource;
    if(!current||!preview||!current()||!request.request_id||!request.session_generation||
        request.scope_hash!=scope_hash_||request.zone!=zone_||(!priv&&request.route!=kForeignPublicSource)||
        !request.accepts_async||request.accepts_reserve!=priv||!validOwnedPrivateCallerKey(request.caller_key)||buffer>1000)
        return out;
    FfiBytes32 source{},recipient{},program{},definition{};
    if(!hexToBytes32(request.source,&source)||!hexToBytes32(request.recipient,&recipient)||
        !hexToBytes32(std::string(kTokenDeployment.program),&program)||!hexToBytes32(request.definition,&definition)||
        request.source==request.recipient||request.recipient==request.definition)return out;
    const bool scoped=priv&&request.caller_key=="wallet:token";
    FfiFeeState before{};uint64_t before_height=0;uint8_t before_head[32]{};
    if(rust::feeState(handle_,&before)!=FfiOperationError_Success){
        out.reply.refusal="token_quote_fee_state_unavailable";return out;
    }
    if(priv&&!ownedPrivateSyncLocked(before)){
        uint64_t tip=0,synced=0;
        out.reply.refusal=rust::tip(handle_,&tip)==FfiOperationError_Success&&
            rust::synced(handle_,&synced)==FfiOperationError_Success&&tip==before.height&&synced<tip
            ?"token_quote_private_sync_needed":"token_quote_fee_state_unavailable";return out;
    }
    if(scoped&&(field_session_head_identity(handle_,&before_height,&before_head)!=FIELD_SESSION_SUCCESS||
        before_height!=before.height)){out.reply.refusal="token_quote_fee_state_unavailable";return out;}
    auto common=tokenCommonLocked(current,true);
    if(!common||request.accepts_mutable!=(common->trust.category==kMutableTestnet)){
        out.reply.refusal="token_deployment_unverified";return out;
    }
    FieldSessionStatus verification=FIELD_SESSION_INVALID_INPUT;
    auto evidence=verifyLinkLocked(request.link,request.definition,common->trust,pinned,&verification);
    if(!evidence||evidence->head_height!=before.height||bytesToHex(evidence->recipient,32)!=request.recipient||
        (scoped&&std::memcmp(evidence->head_hash,before_head,32))){
        if(verification==FIELD_SESSION_HISTORY_PENDING||verification==FIELD_SESSION_HEAD_ADVANCED)
            out.reply.operation=ownedPrivateFailure("recipient_verification_in_progress");
        else if(scoped&&evidence&&evidence->head_height>before_height&&bytesToHex(evidence->recipient,32)==request.recipient){
            auto init=makeReceiveInit(zone_,request.definition,request.recipient,bytesToHex(evidence->init_payer,32),common->trust,common->packed);
            if(init&&field_session_token_head_descendant(handle_,&*init,before_height,&before_head,
                evidence->head_height,&evidence->head_hash)==FIELD_SESSION_SUCCESS&&current())
                out.reply.refusal="token_quote_head_changed";
        }
        if(out.reply.refusal.empty())out.reply.refusal="ata_private_receiver_unverified";
        return out;
    }
    FfiAccountList inventory{};if(rust::listAccounts(handle_,&inventory)!=FfiOperationError_Success)return out;
    struct Free{FfiAccountList* a;~Free(){rust::freeAccounts(a);}} free{&inventory};
    if((inventory.count&&!inventory.entries)||inventory.count>100000)return out;
    size_t found=0;bool correct=false;
    for(size_t i=0;i<inventory.count;++i){const auto& a=inventory.entries[i];
        if(!std::memcmp(a.account_id.data,recipient.data,32))return out;
        if(!std::memcmp(a.account_id.data,source.data,32)){++found;correct=a.is_public!=priv;}}
    FfiSigningKeyState key{};
    if(found!=1||!correct||(!priv&&(rust::initialKey(handle_,&source,&key)!=FfiOperationError_Success||key.key_type!=FfiKeyType_Schnorr)))return out;
    auto actor=ownedPrivateActorLocked(source,program,!priv),def=ownedPrivateActorLocked(definition,program,true);
    auto plan=buildTokenTransferPlan(request.source,request.recipient,request.definition,std::string(kTokenDeployment.program),request.amount_le16);
    if(!actor||!def||!plan||!decodeTokenDefinition(def->data,TokenDefinitionLayout::ActorV04))return out;
    auto holding=decodeTokenHolding(actor->data,TokenHoldingLayout::ActorV04);auto transfer=decodeActorTransfer(plan->message);
    if(!holding||!transfer||std::memcmp(holding->definition_id.data(),definition.data,32)||
        std::lexicographical_compare(holding->quantity_le.rbegin(),holding->quantity_le.rend(),transfer->amount_le.rbegin(),transfer->amount_le.rend()))return out;
    FfiU128 balance{};FfiFeeState after{};
    if(rust::balance(handle_,&source,!priv,&balance.data)!=FfiOperationError_Success){
        out.reply.refusal="token_quote_balance_unavailable";return out;
    }
    if(rust::feeState(handle_,&after)!=FfiOperationError_Success){
        out.reply.refusal="token_quote_fee_state_unavailable";return out;
    }
    if(scoped){
        uint64_t height=0;uint8_t head[32]{};
        if(field_session_head_identity(handle_,&height,&head)!=FIELD_SESSION_SUCCESS||height!=after.height){
            out.reply.refusal="token_quote_fee_state_unavailable";return out;
        }
        if(height>before_height){
            auto init=makeReceiveInit(zone_,request.definition,request.recipient,bytesToHex(evidence->init_payer,32),common->trust,common->packed);
            if(init&&field_session_token_head_descendant(handle_,&*init,before_height,&before_head,height,&head)==FIELD_SESSION_SUCCESS&&current())
                out.reply.refusal="token_quote_head_changed";
            return out;
        }
        if(height!=before_height||std::memcmp(head,before_head,32))return out;
    }
    if(feeStateToJson(before)!=feeStateToJson(after)||(priv&&!ownedPrivateSyncLocked(after))||!current())return out;
    ForeignPrivateIntent i;
    i.root.identity={request.request_id,request.session_generation,request.caller_key,scope_hash_,zone_,request.source,
        std::string(kTokenDeployment.program),std::string(kTokenDeployment.image),std::string(kIdlSha256),loaderBytesHex(plan->message),
        actor->nonce,programArtifactSha256(actor->data)};
    i.route=request.route;i.recipient=request.recipient;i.definition=request.definition;i.amount_le16=request.amount_le16;
    i.request_hash=bytesToHex(evidence->link_hash,32);i.init_hash=bytesToHex(evidence->init_tx,32);
    i.init_payer=bytesToHex(evidence->init_payer,32);i.init_commitment=bytesToHex(evidence->commitment,32);
    i.verified_head=bytesToHex(evidence->head_hash,32);i.history_hash=bytesToHex(evidence->history_hash,32);
    i.delivery=priv?"sealed":"clear";i.recovery_bound=!priv&&evidence->recovery_bound;i.definition_state_hash=programArtifactSha256(def->data);i.trust=common->trust;i.accepts_async=true;i.accepts_mutable=request.accepts_mutable;i.accepts_reserve=priv;
    if(!tokenNonceAvailable(storage_dir_,i.root.identity,priv)){
        out.reply.refusal="token_nonce_already_attempted";return out;
    }
    if(pinned){
        auto comparison=i;comparison.root=pinned->root;comparison.root.identity=i.root.identity;
        comparison.native_claim_count=pinned->native_claim_count;comparison.native_claim_amount=pinned->native_claim_amount;
        // Rust has independently verified the reviewed history prefix against
        // this exact coherent descendant; normalize only those moving fields.
        comparison.verified_head=pinned->verified_head;comparison.history_hash=pinned->history_hash;
        if(canonicalTerms(comparison)!=canonicalTerms(*pinned)){
            out.reply.refusal="token_context_changed";return out;
        }
    }
    out.packed=std::move(common->packed);out.evidence=*evidence;out.state=after;out.balance=u128LeToDecimal(balance.data);
    out.reply.review=i;
    out.reply.operation=foreignInvokeLocked(out,request,true,pinned?pinned->root.gas_limit:0,
        pinned?pinned->root.approved_maximum:"",[&]{return current()&&preview();});
    out.reply.review.reset();
    if(!out.reply.operation.attempted){
        const auto raw=nlohmann::json::parse(out.reply.operation.payload,nullptr,false);
        if(raw.is_object()&&raw.value("error",std::string{})=="token_quote_head_changed")
            out.reply.refusal="token_quote_head_changed";
        return out;
    }
    if(!out.reply.operation.session_usable||out.reply.operation.error!=FfiOperationError_Success)return out;
    auto q=parseFeeReview(out.reply.operation.payload);
    auto raw=nlohmann::json::parse(out.reply.operation.payload,nullptr,false);
    if(!q.review||!raw.is_object()||!raw.contains("dry_run")||
        raw["dry_run"].value("fee_state",nlohmann::json{})!=feeStateToJson(after))return out;
    uint64_t claims=0;std::string swept="0";
    if(priv){std::string count;if(!detail::read(raw["dry_run"],"claims",count,isU64Decimal)||
        !detail::read(raw["dry_run"],"swept",swept,isU128Decimal))return out;claims=std::stoull(count);}
    const bool proof=priv||!evidence->recovery_bound;
    if(!fillAsyncRootQuote(i.root,*q.review,after,out.balance,buffer,priv,proof,pinned?&pinned->root:nullptr,claims,swept,out.reply.next_reserve)){
        out.reply.refusal="token_fee_review_changed";return out;
    }
    i.native_claim_count=claims;i.native_claim_amount=swept;
    if(!canonicalTerms(i)||!current())return out;
    out.reply.fresh={{i.root.identity,i.root.height,
        std::stoull(q.review->report.cycles)+(proof?kPrivateVerifyGas:0),i.root.wire_bytes,i.root.reserve_at_head,out.balance,true,true,true,true},
        request.link,true,true,true,true,true,true,i.recovery_bound};
    if(pinned){
        out.reply.fresh.reviewed_prefix_verified=true;out.reply.fresh.reviewed_head=pinned->verified_head;
        out.reply.fresh.reviewed_history=pinned->history_hash;out.reply.fresh.reviewed_height=pinned->root.height;
        auto approved=digest(*pinned);
        if(!approved||refusal(*pinned,*approved,i,out.reply.fresh,false,true,true,request.accepts_mutable)){
            out.reply.refusal="token_fee_review_changed";return out;
        }
    }
    out.reply.review=i;
    return out;
}
inline ForeignPrivateQuoteReply Session::quoteForeignPrivateToken(const ForeignTokenRequest& req,unsigned buffer,
    const std::function<bool()>& current,const std::function<bool()>& preview){
    std::lock_guard guard(mutex_);return foreignQuoteLocked(req,buffer,nullptr,current,preview).reply;
}
inline ForeignPrivateDispatchReply Session::submitForeignPrivateToken(const token_review::ForeignPrivateIntent& review,
    const std::string& link,const std::string& approved,const std::function<bool()>& current,const std::function<bool()>& preview,
    const std::function<bool(const token_review::ForeignPrivateIntent&,const token_review::ForeignPrivateFreshQuote&)>& consume,bool mutable_ack){
    using namespace token_review;
    std::lock_guard guard(mutex_);ForeignPrivateDispatchReply out;out.submission=ownedPrivateFailure("async_token_approval_mismatch");
    auto expected=digest(review);if(!expected||*expected!=approved||sha256Hex(link)!=review.request_hash||
        !current||!current()||!consume||(review.accepts_mutable&&!mutable_ack))return out;
    const auto& id=review.root.identity;
    ForeignTokenRequest req{id.request_id,id.session_generation,id.wallet_scope_hash,id.zone,id.signer,
        review.recipient,review.definition,review.amount_le16,id.caller_key,review.route,link,
        review.accepts_async,review.accepts_mutable,review.accepts_reserve};
    auto prepared=foreignQuoteLocked(req,0,&review,current,preview);out.recheck=prepared.reply;
    if(!out.recheck.review||!out.recheck.operation.session_usable||
        refusal(review,approved,*out.recheck.review,out.recheck.fresh,false,true,true,mutable_ack))return out;
    out.submission=foreignInvokeLocked(prepared,req,false,review.root.gas_limit,review.root.approved_maximum,[&]{
        // Core's consume callback is the sole durable attempt reservation.
        return current()&&consume(*out.recheck.review,out.recheck.fresh);
    });
    if(!out.submission.attempted)return out;
    const auto raw=nlohmann::json::parse(out.submission.payload,nullptr,false);
    const auto hash=raw.is_object()?raw.value("tx_hash",std::string{}):std::string{};
    const bool recorded=isProgramCallId(hash)&&recordSubmissionHash(storage_dir_,review,hash);
    if(!recorded||!raw.is_object()||!raw.value("success",false)||!out.submission.session_usable||
       !tokenSubmittedFeeMatchesReview(review.root,raw)){
        out.submission.error=FfiOperationError_InternalError;
        out.submission.payload=nlohmann::json{{"success",false},{"tx_hash",hash},{"error","async_token_result_unverified"},{"is_dry_run",false}}.dump();
    }
    return out;
}

inline std::optional<FieldTokenReceiveInit> makeReceiveInit(const std::string& zone,const std::string& definition,
    const std::string& holder,const std::string& payer,const token_review::TokenTrust& trust,const std::vector<uint8_t>& packed){
    using namespace marshalling;
    FfiBytes32 z{},p{},i{},d{},h{},f{};
    if(!hexToBytes32(zone,&z)||!hexToBytes32(std::string(kTokenDeployment.program),&p)||
        !hexToBytes32(std::string(kTokenDeployment.image),&i)||!hexToBytes32(definition,&d)||
        !hexToBytes32(holder,&h)||!hexToBytes32(payer,&f)||holder==payer)return std::nullopt;
    FieldTokenReceiveInit out{};
    std::memcpy(out.zone,z.data,32);std::memcpy(out.program,p.data,32);std::memcpy(out.image,i.data,32);
    std::memcpy(out.definition,d.data,32);std::memcpy(out.recipient,h.data,32);std::memcpy(out.payer,f.data,32);
    out.immutable=trust.category==token_review::kRegisteredImmutable;
    out.packed_program=packed.empty()?nullptr:packed.data();out.packed_program_len=packed.size();return out;
}
inline TransferReply Session::linkInvokeLocked(const LinkPrepared& prepared,const ReceiveLinkRequest& request,
    bool dry,uint64_t gas,const std::string& maximum,const std::function<bool()>& barrier){
    using namespace marshalling;
    if(!prepared.reply.review||!leaseUsableLocked()||!barrier)return ownedPrivateFailure("receive_link_context_changed");
    const auto& i=*prepared.reply.review;
    auto init=makeReceiveInit(zone_,request.definition,request.holder,request.payer,i.trust,prepared.packed);
    if(!init)return ownedPrivateFailure("receive_link_context_changed");
    FfiFeeParams fee{};fee.has_payer=true;fee.payer_is_public=true;std::memcpy(fee.payer.data,init->payer,32);
    if(!maximum.empty()){
        const auto cap=detail::parseU128Decimal(maximum);
        if(!cap||!*cap||gas<kPrivateVerifyGas)return ownedPrivateFailure("receive_link_fee_invalid");
        fee.has_gas_limit=true;fee.gas_limit=gas-kPrivateVerifyGas;fee.has_max_fee=true;
        for(unsigned n=0;n<16;++n)fee.max_fee.data[n]=uint8_t(*cap>>(8*n));
    }else if(!dry)return ownedPrivateFailure("receive_link_fee_invalid");
    FfiFeeState latest{};uint64_t height=0;uint8_t head[32]{};
    if(rust::feeState(handle_,&latest)!=FfiOperationError_Success||
        field_session_head_identity(handle_,&height,&head)!=FIELD_SESSION_SUCCESS||height!=latest.height)
        return ownedPrivateFailure("token_quote_fee_state_unavailable");
    FfiBytes32 old{};
    if(height>prepared.state.height&&hexToBytes32(i.verified_head,&old)&&
        field_session_token_head_descendant(handle_,&*init,prepared.state.height,&old.data,height,&head)==FIELD_SESSION_SUCCESS)
        return ownedPrivateFailure("token_quote_head_changed");
    if(feeStateToJson(latest)!=feeStateToJson(prepared.state)||!ownedPrivateSyncLocked(latest)||
        bytesToHex(head,32)!=i.verified_head||!barrier())
        return ownedPrivateFailure("receive_link_context_changed");
    const auto opts=rust::options(fee,dry);FieldSendResult raw{};
    auto transport=field_session_token_receive_init(handle_,&*init,&opts,&raw);auto code=rust::stockCode(transport,raw);
    rust::SendView view(raw);
    if(transport==FIELD_SESSION_POISONED||!leaseUsableLocked())poisoned_=true;
    if(raw.secret_count!=(dry?0u:1u)||(!dry&&!raw.has_hash)||(dry&&raw.has_hash))
        return {FfiOperationError_InternalError,nlohmann::json{{"success",false},{"tx_hash",view.hash},{"error","receive_link_result_unverified"},{"is_dry_run",false}}.dump(),true,!poisoned_};
    return {code,rust::transferJson(view,code,"receive link result: "),true,!poisoned_};
}
inline Session::LinkPrepared Session::linkQuoteLocked(const ReceiveLinkRequest& request,unsigned buffer,
    const token_review::ReceiveLinkIntent* pinned,const std::function<bool()>& current,const std::function<bool()>& preview){
    using namespace marshalling;using namespace token_review;
    LinkPrepared out;out.reply.operation=ownedPrivateFailure("receive_link_context_unverified");
    if(!current||!preview||!current()||!request.request_id||!request.session_generation||!request.accepts_linkage||
        request.scope_hash!=scope_hash_||request.zone!=zone_||buffer>1000)return out;
    FfiBytes32 holder{},definition{},payer{},program{},zero{};
    if(!hexToBytes32(request.holder,&holder)||!hexToBytes32(request.definition,&definition)||!hexToBytes32(request.payer,&payer)||
        !hexToBytes32(std::string(kTokenDeployment.program),&program)||request.holder==request.payer||
        request.holder==request.definition||request.payer==request.definition)return out;
    FfiFeeState before{};uint64_t height=0;uint8_t head[32]{};
    if(rust::feeState(handle_,&before)!=FfiOperationError_Success){
        out.reply.refusal="token_quote_fee_state_unavailable";return out;
    }
    if(!ownedPrivateSyncLocked(before)){
        uint64_t tip=0,synced=0;
        out.reply.refusal=rust::tip(handle_,&tip)==FfiOperationError_Success&&
            rust::synced(handle_,&synced)==FfiOperationError_Success&&tip==before.height&&synced<tip
            ?"token_quote_private_sync_needed":"token_quote_fee_state_unavailable";return out;
    }
    if(field_session_head_identity(handle_,&height,&head)!=FIELD_SESSION_SUCCESS||height!=before.height){
        out.reply.refusal="token_quote_fee_state_unavailable";return out;
    }
    auto common=tokenCommonLocked(current,true);
    if(!common||request.accepts_mutable!=(common->trust.category==kMutableTestnet)){
        out.reply.refusal="token_deployment_unverified";return out;
    }
    FfiAccountList inventory{};
    if(rust::listAccounts(handle_,&inventory)!=FfiOperationError_Success)return out;
    struct Free{FfiAccountList* a;~Free(){rust::freeAccounts(a);}} free{&inventory};
    if((inventory.count&&!inventory.entries)||inventory.count>100000)return out;
    size_t holder_count=0,payer_count=0;bool owned=true;
    for(size_t n=0;n<inventory.count;++n){const auto& a=inventory.entries[n];
        if(!std::memcmp(a.account_id.data,holder.data,32)){++holder_count;owned&=!a.is_public;}
        if(!std::memcmp(a.account_id.data,payer.data,32)){++payer_count;owned&=a.is_public;}}
    FfiSigningKeyState key{};
    if(!owned||holder_count!=1||payer_count!=1||rust::initialKey(handle_,&payer,&key)!=FfiOperationError_Success||
        key.key_type!=FfiKeyType_Schnorr)return out;
    // Verify exact entire fresh default account, not just absence of target token actor.
    FfiAccount holder_state{};
    if(rust::privateAccount(handle_,&holder,&holder_state)!=FfiOperationError_Success){
        out.reply.refusal="token_receive_link_holder_unverified";return out;
    }
    const bool default_holder=holder_state.actor_states_len==0&&u128LeToDecimal(holder_state.nonce.data)=="0";
    rust::freeAccount(&holder_state);
    if(!default_holder){out.reply.refusal="token_receive_link_requires_fresh_holder";return out;}
    auto payer_state=ownedPrivateActorLocked(payer,zero,true,true),def=ownedPrivateActorLocked(definition,program,true);
    auto plan=buildTokenInitializationPlan(request.holder,request.definition,std::string(kTokenDeployment.program));
    if(!payer_state||!def||!plan||!decodeTokenDefinition(def->data,TokenDefinitionLayout::ActorV04))return out;
    FfiU128 funds{};FfiFeeState after{};uint64_t after_height=0;uint8_t after_head[32]{};
    if(rust::balance(handle_,&payer,true,&funds.data)!=FfiOperationError_Success){
        out.reply.refusal="token_quote_balance_unavailable";return out;
    }
    if(rust::feeState(handle_,&after)!=FfiOperationError_Success||
        field_session_head_identity(handle_,&after_height,&after_head)!=FIELD_SESSION_SUCCESS||after_height!=after.height){
        out.reply.refusal="token_quote_fee_state_unavailable";return out;
    }
    if(after_height>height){
        auto init=makeReceiveInit(zone_,request.definition,request.holder,request.payer,common->trust,common->packed);
        if(init&&field_session_token_head_descendant(handle_,&*init,height,&head,after_height,&after_head)==FIELD_SESSION_SUCCESS)
            out.reply.refusal="token_quote_head_changed";
        return out;
    }
    if(feeStateToJson(before)!=feeStateToJson(after)||after_height!=height||
        std::memcmp(head,after_head,32)||!ownedPrivateSyncLocked(after)||!current())return out;
    ReceiveLinkIntent i;
    i.root.identity={request.request_id,request.session_generation,"wallet:token",scope_hash_,zone_,request.payer,
        std::string(kTokenDeployment.program),std::string(kTokenDeployment.image),std::string(kIdlSha256),loaderBytesHex(plan->message),
        payer_state->nonce,programArtifactSha256(payer_state->data)};
    i.holder=request.holder;i.definition=request.definition;i.holder_default_state_hash=programArtifactSha256(std::vector<uint8_t>{});
    i.definition_state_hash=programArtifactSha256(def->data);i.verified_head=bytesToHex(head,32);i.trust=common->trust;
    i.accepts_linkage=true;i.accepts_mutable=request.accepts_mutable;
    if(!tokenNonceAvailable(storage_dir_,i.root.identity,false)){
        out.reply.refusal="token_nonce_already_attempted";return out;
    }
    if(pinned){
        FfiBytes32 old_head{};
        auto init=makeReceiveInit(zone_,request.definition,request.holder,request.payer,common->trust,common->packed);
        if(!init||!hexToBytes32(pinned->verified_head,&old_head))return out;
        const auto verification=field_session_token_head_descendant(handle_,&*init,pinned->root.height,&old_head.data,height,&head);
        if(verification!=FIELD_SESSION_SUCCESS){
            if(verification==FIELD_SESSION_HISTORY_PENDING||verification==FIELD_SESSION_HEAD_ADVANCED)out.reply.operation=ownedPrivateFailure("recipient_verification_in_progress");
            return out;
        }
        auto comparison=i;comparison.root=pinned->root;comparison.root.identity=i.root.identity;
        comparison.verified_head=pinned->verified_head;
        if(canonicalTerms(comparison)!=canonicalTerms(*pinned)){
            out.reply.refusal="token_fee_review_changed";return out;
        }
    }
    out.packed=std::move(common->packed);out.state=after;out.balance=u128LeToDecimal(funds.data);
    out.reply.review=i;
    out.reply.operation=linkInvokeLocked(out,request,true,pinned?pinned->root.gas_limit:0,
        pinned?pinned->root.approved_maximum:"",[&]{return current()&&preview();});
    out.reply.review.reset();
    if(!out.reply.operation.attempted){
        const auto raw=nlohmann::json::parse(out.reply.operation.payload,nullptr,false);
        if(raw.is_object()&&raw.value("error",std::string{})=="token_quote_head_changed")
            out.reply.refusal="token_quote_head_changed";
        return out;
    }
    if(!out.reply.operation.session_usable||out.reply.operation.error!=FfiOperationError_Success)return out;
    auto q=parseFeeReview(out.reply.operation.payload);auto raw=nlohmann::json::parse(out.reply.operation.payload,nullptr,false);
    if(!q.review||!raw.is_object()||!raw.contains("dry_run")||
        raw["dry_run"].value("fee_state",nlohmann::json{})!=feeStateToJson(after))return out;
    if(!fillAsyncRootQuote(i.root,*q.review,after,out.balance,buffer,false,true,pinned?&pinned->root:nullptr,0,"0",out.reply.next_reserve)||
        !canonicalTerms(i)||!current())return out;
    out.reply.fresh={{i.root.identity,i.root.height,std::stoull(q.review->report.cycles)+kPrivateVerifyGas,
        i.root.wire_bytes,i.root.reserve_at_head,out.balance,true,true,true,true},true,true,true,true,true,true};
    if(pinned){
        out.reply.fresh.reviewed_ancestor_verified=true;out.reply.fresh.reviewed_head=pinned->verified_head;
        out.reply.fresh.reviewed_height=pinned->root.height;
        auto approved=digest(*pinned);
        if(!approved||refusal(*pinned,*approved,i,out.reply.fresh,false,true,true,request.accepts_mutable)){
            out.reply.refusal="token_fee_review_changed";return out;
        }
    }
    out.reply.review=i;
    return out;
}
inline ReceiveLinkQuoteReply Session::quoteReceiveLink(const ReceiveLinkRequest& request,unsigned buffer,
    const std::function<bool()>& current,const std::function<bool()>& preview){
    std::lock_guard guard(mutex_);return linkQuoteLocked(request,buffer,nullptr,current,preview).reply;
}
inline ReceiveLinkDispatchReply Session::submitReceiveLink(const token_review::ReceiveLinkIntent& review,
    const std::string& approved,const std::function<bool()>& current,const std::function<bool()>& preview,
    const std::function<bool(const token_review::ReceiveLinkIntent&,const token_review::ReceiveLinkFreshQuote&)>& consume,bool mutable_ack){
    using namespace token_review;
    std::lock_guard guard(mutex_);ReceiveLinkDispatchReply out;out.submission=ownedPrivateFailure("receive_link_approval_mismatch");
    auto expected=digest(review);if(!expected||*expected!=approved||!current||!current()||!consume||
        (review.accepts_mutable&&!mutable_ack))return out;
    const auto& id=review.root.identity;
    ReceiveLinkRequest req{id.request_id,id.session_generation,id.wallet_scope_hash,id.zone,review.holder,
        review.definition,id.signer,review.accepts_linkage,review.accepts_mutable};
    auto prepared=linkQuoteLocked(req,0,&review,current,preview);out.recheck=prepared.reply;
    if(!out.recheck.review||!out.recheck.operation.session_usable||
        refusal(review,approved,*out.recheck.review,out.recheck.fresh,false,true,true,mutable_ack))return out;
    out.submission=linkInvokeLocked(prepared,req,false,review.root.gas_limit,review.root.approved_maximum,[&]{
        return current()&&consume(*out.recheck.review,out.recheck.fresh);
    });
    if(!out.submission.attempted)return out;
    const auto raw=nlohmann::json::parse(out.submission.payload,nullptr,false);
    const auto hash=raw.is_object()?raw.value("tx_hash",std::string{}):std::string{};
    const bool recorded=isProgramCallId(hash)&&recordSubmissionHash(storage_dir_,review,hash);
    if(!recorded||!raw.is_object()||!raw.value("success",false)||!out.submission.session_usable||
       !tokenSubmittedFeeMatchesReview(review.root,raw)){
        out.submission.error=FfiOperationError_InternalError;
        out.submission.payload=nlohmann::json{{"success",false},{"tx_hash",hash},{"error","receive_link_result_unverified"},{"is_dry_run",false}}.dump();
    }
    return out;
}
inline std::optional<ReceiveLinkCaptureReply> Session::captureReceiveLink(
    const token_review::ReceiveLinkIntent& review,const std::string& tx_hash,FieldSessionStatus* status){
    if(status)*status=FIELD_SESSION_SERIALIZATION;
    using namespace marshalling;using namespace token_review;
    std::lock_guard guard(mutex_);
    const auto current=[&]{return leaseUsableLocked();};
    if(!canonicalTerms(review)||review.root.identity.wallet_scope_hash!=scope_hash_||review.root.identity.zone!=zone_||
        !isProgramCallId(tx_hash))return std::nullopt;
    auto trust=tokenCommonLocked(current,false);if(!trust||trust->trust!=review.trust)return std::nullopt;
    auto init=makeReceiveInit(zone_,review.definition,review.holder,review.root.identity.signer,trust->trust,trust->packed);
    FfiBytes32 hash{};if(!init||!hexToBytes32(tx_hash,&hash))return std::nullopt;
    FieldTokenReceiveCapture req{};req.init=*init;std::memcpy(req.tx_hash,hash.data,32);
    FieldTokenReceiveLink encoded{};
    const auto captured=field_session_token_receive_capture(handle_,&req,&encoded);
    if(status)*status=captured;
    if(captured!=FIELD_SESSION_SUCCESS)return std::nullopt;
    std::string link(reinterpret_cast<const char*>(encoded.bytes),sizeof(encoded.bytes));
    auto e=verifyLinkLocked(link,review.definition,trust->trust,nullptr,status);
    if(!e||bytesToHex(e->init_tx,32)!=tx_hash||bytesToHex(e->recipient,32)!=review.holder||
        bytesToHex(e->init_payer,32)!=review.root.identity.signer)return std::nullopt;
    ReceiveLinkCapture capture{tx_hash,bytesToHex(e->init_block,32),
        bytesToHex(e->commitment,32),u128LeToDecimal(e->init_nonce),e->init_height,true,true,link,true};
    return ReceiveLinkCaptureReply{std::move(link),std::move(capture)};
}
inline std::optional<std::string> Session::getReceiveLink(const std::string& holder,const std::string& definition,const std::string& storedLink,FieldSessionStatus* status){
    using namespace marshalling;
    std::lock_guard guard(mutex_);
    const auto current=[&]{return leaseUsableLocked();};
    if(status)*status=FIELD_SESSION_SERIALIZATION;
    auto trust=tokenCommonLocked(current,false);if(!trust)return std::nullopt;
    auto v=receiveVerifyLocked(storedLink,definition,trust->trust);FfiBytes32 h{};
    if(!v||!hexToBytes32(holder,&h))return std::nullopt;
    FieldTokenReceiveLink encoded{};
    const auto result=field_session_token_receive_get(handle_,&*v,&h.data,&encoded);
    if(status)*status=result;
    if(result!=FIELD_SESSION_SUCCESS)return std::nullopt;
    std::string link(reinterpret_cast<const char*>(encoded.bytes),sizeof(encoded.bytes));
    return link==storedLink?std::optional(link):std::nullopt;
}


inline bool Session::recoveredReceiveLinkSaved(const std::string& holder,const std::string& definition){
    std::lock_guard guard(mutex_);
    if(!leaseUsableLocked()||poisoned_||restore_allowed_)return false;
    const auto record=token_review::readRecoveredReceiveLink(storage_dir_,scope_hash_,zone_,holder,definition);
    return record.safe&&record.link.has_value();
}

inline std::optional<std::string> Session::recoverReceiveLink(const std::string& holder,
    const std::string& definition,FieldSessionStatus* status){
    using namespace marshalling;using namespace token_review;
    std::lock_guard guard(mutex_);
    if(status)*status=FIELD_SESSION_SERIALIZATION;
    const auto current=[&]{return leaseUsableLocked();};
    auto trust=tokenCommonLocked(current,false);if(!trust)return std::nullopt;
    auto cached=readRecoveredReceiveLink(storage_dir_,scope_hash_,zone_,holder,definition);
    if(!cached.safe){if(status)*status=FIELD_SESSION_STORAGE;return std::nullopt;}
    FfiBytes32 h{},d{},z{},p{},image{};
    if(!hexToBytes32(holder,&h)||!hexToBytes32(definition,&d)||!hexToBytes32(zone_,&z)||
        !hexToBytes32(std::string(kTokenDeployment.program),&p)||!hexToBytes32(std::string(kTokenDeployment.image),&image))return std::nullopt;
    FieldTokenReceiveLink out{};
    FieldSessionStatus result=FIELD_SESSION_SERIALIZATION;
    if(cached.link){
        auto v=receiveVerifyLocked(*cached.link,definition,trust->trust);if(!v)return std::nullopt;
        result=field_session_token_receive_get(handle_,&*v,&h.data,&out);
    }else{
        FieldTokenReceiveRecover req{};
        std::memcpy(req.zone,z.data,32);std::memcpy(req.program,p.data,32);std::memcpy(req.image,image.data,32);
        std::memcpy(req.definition,d.data,32);std::memcpy(req.recipient,h.data,32);
        req.immutable=trust->trust.category==kRegisteredImmutable;
        result=field_session_token_receive_recover(handle_,&req,&out);
    }
    if(status)*status=result;
    if(result!=FIELD_SESSION_SUCCESS||!current())return std::nullopt;
    std::string link(reinterpret_cast<const char*>(out.bytes),sizeof(out.bytes));
    if(!foreignTokenReceiveRequestSyntax(link)||(cached.link&&*cached.link!=link)){
        if(status)*status=FIELD_SESSION_SERIALIZATION;return std::nullopt;
    }
    if(!cached.link&&!persistRecoveredReceiveLink(storage_dir_,scope_hash_,zone_,holder,definition,link)){
        if(status)*status=FIELD_SESSION_STORAGE;return std::nullopt;
    }
    return link;
}
