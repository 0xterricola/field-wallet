// SPDX-License-Identifier: MIT OR Apache-2.0
// Included within field::official_lez after Session. Only the existing
// Field-owned wallet handle is used, under its exclusive Session mutex.
inline std::optional<std::string> Session::associatedPublicHoldingLocked(const std::string& owner,const std::string& definition){
    using namespace marshalling;using namespace token_review;
    if(!leaseUsableLocked()||zone_!=kAtaDeployment.zone)return std::nullopt;
    auto address=associatedHoldingId(owner,definition);FfiBytes32 id{};FfiAccount a{};
    if(!address||!hexToBytes32(*address,&id))return std::nullopt;
    const auto code=rust::publicAccount(handle_,&id,&a);
    // Only authoritative AccountNotFound from our Rust-owned public lookup,
    // never empty legacy JSON, transport failure or a missing direct account.
    if(code==FfiOperationError_AccountNotFound)
        return nlohmann::json{{"nonce","0"},{"actor_states",nlohmann::json::array()}}.dump();
    if(code!=FfiOperationError_Success)return std::nullopt;
    struct Free{FfiAccount* a;~Free(){rust::freeAccount(a);}} free{&a};
    if((a.actor_states_len&&!a.actor_states)||a.actor_states_len>256)return std::nullopt;
    size_t size=0;
    for(size_t n=0;n<a.actor_states_len;++n){
        const auto& actor=a.actor_states[n];
        if((actor.data_len&&!actor.data)||actor.data_len>512*1024-size)return std::nullopt;
        size+=actor.data_len;
    }
    return ffiAccountToJson(a).dump();
}
inline std::optional<token_review::AssociatedOwnerAuthority> Session::associatedOwnerAuthorityLocked(const std::string& owner){
    using namespace marshalling;using namespace token_review;
    FfiBytes32 address{};FfiAccountList list{};
    if(!leaseUsableLocked()||zone_!=kAtaDeployment.zone||!hexToBytes32(owner,&address)||rust::listAccounts(handle_,&list)!=FfiOperationError_Success)return std::nullopt;
    struct Free{FfiAccountList* p;~Free(){rust::freeAccounts(p);}} free{&list};
    if((list.count&&!list.entries)||list.count>100000)return std::nullopt;
    size_t found=0;bool public_owned=false;
    for(size_t n=0;n<list.count;++n)if(!std::memcmp(list.entries[n].account_id.data,address.data,32)){
        ++found;public_owned=list.entries[n].is_public;
    }
    if(found){
        FfiSigningKeyState key{};
        if(found!=1||!public_owned||rust::initialKey(handle_,&address,&key)!=FfiOperationError_Success||key.key_type!=FfiKeyType_Schnorr)return std::nullopt;
        return localAssociatedOwnerAuthority(owner,bytes32ToHex(key.key_commitment));
    }
    const auto raw=ownedPrivatePublicReadLocked(owner);
    return raw?externalAssociatedOwnerAuthority(owner,*raw):std::nullopt;
}
inline std::optional<token_review::AssociatedOwnerAuthority> Session::getAssociatedOwnerAuthority(const std::string& owner){
    std::lock_guard guard(mutex_);
    if(!leaseUsableLocked()||zone_!=token_review::kAtaDeployment.zone)return std::nullopt;
    char* ep=rust::sequencer(handle_);if(!ep)return std::nullopt;
    struct Free{char* p;~Free(){field_session_free_string(p);}} free{ep};
    std::string endpoint(ep);if(endpoint.ends_with('/'))endpoint.pop_back();
    if(!receiptEndpointPinned(zone_,endpoint))return std::nullopt;
    uint64_t height=0,next_height=0;uint8_t head[32]{},next[32]{};
    if(field_session_head_identity(handle_,&height,&head)!=FIELD_SESSION_SUCCESS||!height)return std::nullopt;
    auto result=associatedOwnerAuthorityLocked(owner);
    if(!result||!leaseUsableLocked()||field_session_head_identity(handle_,&next_height,&next)!=FIELD_SESSION_SUCCESS||
       height!=next_height||std::memcmp(head,next,32))return std::nullopt;
    return result;
}
inline std::optional<std::string> Session::getAssociatedPublicHolding(const std::string& owner,const std::string& definition){
    std::lock_guard guard(mutex_);
    if(!leaseUsableLocked()||zone_!=token_review::kAtaDeployment.zone)return std::nullopt;
    char* ep=rust::sequencer(handle_);if(!ep)return std::nullopt;
    struct Free{char* p;~Free(){field_session_free_string(p);}} free{ep};
    std::string endpoint(ep);if(endpoint.ends_with('/'))endpoint.pop_back();
    if(!receiptEndpointPinned(zone_,endpoint))return std::nullopt;
    return associatedPublicHoldingLocked(owner,definition);
}
inline std::optional<std::vector<uint8_t>> Session::ataCatalogLocked(const std::vector<uint8_t>& elf){
    using namespace marshalling;using namespace token_review;
    const auto helper=generic_approval::packagedQuoteHelper();
    if(!helper||elf.size()!=kAtaDeployment.user_elf_size||programArtifactSha256(elf)!=kAtaDeployment.user_elf_sha256)return std::nullopt;
    auto reply=generic_approval::runTrustedQuoteHelper(*helper,"",{
        {"format","field-ata-catalog/1"},{"image",kAtaDeployment.image},{"user_elf",loaderBytesHex(elf)}
    },"field-ata-catalog/1");
    if(!reply||reply->size()!=4||reply->value("image",std::string{})!=kAtaDeployment.image||
        !reply->contains("binary")||!(*reply)["binary"].is_string())return std::nullopt;
    auto hex=(*reply)["binary"].get<std::string>();std::vector<uint8_t> binary;
    if(hex.empty()||hex.size()%2||hex.size()>1024*1024||
        !hexToBytes(hex,binary,static_cast<int>(hex.size()/2))||loaderBytesHex(binary)!=hex)return std::nullopt;
    return binary;
}
inline TransferReply Session::associatedInvokeLocked(const AssociatedPrepared& prepared,bool dry,uint64_t gas,
    const std::string& maximum,const std::function<bool()>& barrier){
    using namespace marshalling;using namespace token_review;
    if(!prepared.reply.review||!leaseUsableLocked()||!barrier||prepared.ata_packed.empty()||prepared.token_packed.empty())
        return ownedPrivateFailure("ata_context_unverified");
    const auto& i=*prepared.reply.review;const auto plan=associatedPlan(i.call);if(!plan)return ownedPrivateFailure("ata_context_unverified");
    FieldAtaRequest request{};
    const bool create=i.call.operation=="initialize",direct=i.call.source_kind=="direct",raw=i.call.destination_kind=="holding";
    request.route=create?0:raw?(direct?4:5):direct?1:i.call.destination_kind=="associated"?2:3;
    const auto copy=[&](std::string value,uint8_t (&bytes)[32]){
        FfiBytes32 id{};if(!hexToBytes32(value,&id))return false;std::memcpy(bytes,id.data,32);return true;
    };
    if(!copy(zone_,request.zone)||!copy(std::string(kAtaDeployment.program),request.ata_program)||
        !copy(std::string(kAtaDeployment.image),request.ata_image)||!copy(std::string(kTokenDeployment.program),request.token_program)||
        !copy(std::string(kTokenDeployment.image),request.token_image)||!copy(i.call.definition,request.definition)||
        !copy(i.call.owner,request.owner)||!copy(create?i.call.owner:i.call.destination_owner,request.recipient_owner)||
        !copy(plan->source_holding,request.source_holding)||!copy(plan->destination_holding,request.destination_holding)||
        !copy(i.source_state_hash,request.source_state_hash)||!copy(i.destination_state_hash,request.destination_state_hash)||
        !copy(i.definition_state_hash,request.definition_state_hash)||
        (!create&&!hexToU128(i.call.amount_le16,&request.amount)))
        return ownedPrivateFailure("ata_context_unverified");
    if(i.token_trust.category!=kMutableTestnet||!validAtaTrust(i.ata_trust))return ownedPrivateFailure("ata_deployment_unverified");
    request.ata_immutable=false;request.token_immutable=false;
    request.head_height=prepared.height;std::memcpy(request.head_hash,prepared.head,32);
    request.ata_packed=prepared.ata_packed.data();request.ata_packed_len=prepared.ata_packed.size();
    request.token_packed=prepared.token_packed.data();request.token_packed_len=prepared.token_packed.size();
    FfiFeeParams fee{};fee.has_payer=true;fee.payer_is_public=true;std::memcpy(fee.payer.data,request.owner,32);
    if(!maximum.empty()){
        auto cap=detail::parseU128Decimal(maximum);if(!cap||!*cap||!gas)return ownedPrivateFailure("ata_fee_invalid");
        fee.has_gas_limit=true;fee.gas_limit=gas;fee.has_max_fee=true;
        for(unsigned n=0;n<16;++n)fee.max_fee.data[n]=uint8_t(*cap>>(8*n));
    }else if(!dry)return ownedPrivateFailure("ata_fee_invalid");
    FfiFeeState actual{};uint64_t height=0;uint8_t head[32]{};
    if(rust::feeState(handle_,&actual)!=FfiOperationError_Success||feeStateToJson(actual)!=feeStateToJson(prepared.state)||
        field_session_head_identity(handle_,&height,&head)!=FIELD_SESSION_SUCCESS||height!=prepared.height||
        std::memcmp(head,prepared.head,32)||(dry&&!barrier()))return ownedPrivateFailure("ata_context_changed");
    const auto options=rust::options(fee,dry);FieldSendResult result{};
    AtaAttemptBoundary attempt{barrier};
    auto transport=field_session_ata_send(handle_,&request,&options,dry?nullptr:&AtaAttemptBoundary::commit,dry?nullptr:&attempt,&result);
    auto code=rust::stockCode(transport,result);rust::SendView view(result);
    if(transport==FIELD_SESSION_POISONED||!leaseUsableLocked())poisoned_=true;
    if(!dry&&!attempt.committed)return ownedPrivateFailure("ata_preflight_not_sent");
    if(result.secret_count||(dry&&result.has_hash)||(result.success&&result.is_dry_run!=dry)){
        auto invalid=nlohmann::json{{"success",false},{"tx_hash",view.hash},{"error","ata_result_unverified"},{"is_dry_run",false}};
        return {FfiOperationError_InternalError,invalid.dump(),true,!poisoned_};
    }
    return {code,rust::transferJson(view,code,"associated token result: "),true,!poisoned_};
}
inline Session::AssociatedPrepared Session::associatedQuoteLocked(const AssociatedTokenRequest& request,unsigned buffer,
    const token_review::AssociatedIntent* pinned,const std::function<bool()>& current){
    using namespace marshalling;using namespace token_review;
    AssociatedPrepared out;out.reply.operation=ownedPrivateFailure("ata_context_unverified");const auto plan=associatedPlan(request.call);
    if(!plan||!current||!current()||!request.request_id||!request.session_generation||request.scope_hash!=scope_hash_||
        request.zone!=zone_||zone_!=kAtaDeployment.zone||!validOwnedPrivateCallerKey(request.caller_key)||buffer>1000)return out;
    FfiBytes32 owner{},root_program{};FfiFeeState before{},after{};
    if(!hexToBytes32(request.call.owner,&owner)||!hexToBytes32(plan->call.actor_program_ids[0],&root_program)||
        rust::feeState(handle_,&before)!=FfiOperationError_Success||
        field_session_head_identity(handle_,&out.height,&out.head)!=FIELD_SESSION_SUCCESS||!out.height||out.height!=before.height)return out;
    auto common=tokenCommonLocked(current,true);
    if(!common||common->trust.category!=kMutableTestnet)return out;
    auto read=[&](std::string_view id){return ownedPrivatePublicReadLocked(id);};
    std::vector<uint8_t> ata_elf;
    auto ata=verifyAtaTrust(read,current,&ata_elf);
    if(!ata)return out;
    auto packed=ataCatalogLocked(ata_elf);if(!packed)return out;
    FfiAccountList inventory{};if(rust::listAccounts(handle_,&inventory)!=FfiOperationError_Success)return out;
    struct Free{FfiAccountList* a;~Free(){rust::freeAccounts(a);}} free{&inventory};
    if((inventory.count&&!inventory.entries)||inventory.count>100000)return out;
    size_t found=0;bool software_public=false;
    for(size_t n=0;n<inventory.count;++n)if(!std::memcmp(inventory.entries[n].account_id.data,owner.data,32)){
        ++found;software_public=inventory.entries[n].is_public;
    }
    FfiSigningKeyState key{};if(found!=1||!software_public||rust::initialKey(handle_,&owner,&key)!=FfiOperationError_Success||
        key.key_type!=FfiKeyType_Schnorr)return out;
    // A derived destination owner is neither a raw holding nor an arbitrary
    // account ID. Verify ordinary public authority at the same coherent head,
    // and bind that observation to the review/recheck. No nested ATA derived
    // from an unproven owner can reach the runtime.
    std::optional<AssociatedOwnerAuthority> destination_authority;
    if(request.call.destination_kind=="associated"){
        destination_authority=associatedOwnerAuthorityLocked(request.call.destination_owner);
        if(!destination_authority)return out;
    }
    auto root_actor=ownedPrivateActorLocked(owner,root_program,true,true);
    if(!root_actor)return out;
    auto states=observeAssociatedStates(request.call,[&](std::string_view address)->std::optional<std::string>{
        // Only an independently derived holding may convert explicit not-found to an empty state.
        if(address==plan->source_holding&&request.call.source_kind=="associated")
            return associatedPublicHoldingLocked(request.call.owner,request.call.definition);
        if(address==plan->destination_holding&&request.call.destination_kind=="associated")
            return associatedPublicHoldingLocked(request.call.destination_owner,request.call.definition);
        return read(address);
    });
    FfiU128 funds{};uint64_t now=0;uint8_t head[32]{};
    if(!states||rust::balance(handle_,&owner,true,&funds.data)!=FfiOperationError_Success||
        rust::feeState(handle_,&after)!=FfiOperationError_Success||feeStateToJson(before)!=feeStateToJson(after)||
        field_session_head_identity(handle_,&now,&head)!=FIELD_SESSION_SUCCESS||now!=out.height||
        std::memcmp(head,out.head,32)||!current())return out;
    AssociatedIntent i;i.call=request.call;i.source_state_hash=states->source;i.destination_state_hash=states->destination;
    i.definition_state_hash=states->definition;i.token_trust=common->trust;i.ata_trust=*ata;i.destination_owner_authority=destination_authority;
    const bool root_is_ata=plan->call.actor_program_ids[0]==kAtaDeployment.program;
    i.root.identity={request.request_id,request.session_generation,request.caller_key,scope_hash_,zone_,
        request.call.owner,plan->call.actor_program_ids[0],std::string(root_is_ata?kAtaDeployment.image:kTokenDeployment.image),
        std::string(root_is_ata?kAtaIdlSha256:kIdlSha256),loaderBytesHex(plan->call.message),root_actor->nonce,programArtifactSha256(root_actor->data)};
    if(!tokenNonceAvailable(storage_dir_,i.root.identity,false))return out;
    if(pinned){
        auto comparison=i;comparison.root=pinned->root;comparison.root.identity=i.root.identity;
        if(canonicalTerms(comparison)!=canonicalTerms(*pinned))return out;
    }
    out.ata_packed=std::move(*packed);out.token_packed=std::move(common->packed);
    out.balance=u128LeToDecimal(funds.data);out.state=after;out.reply.review=i;
    out.reply.operation=associatedInvokeLocked(out,true,pinned?pinned->root.gas_limit:0,
        pinned?pinned->root.approved_maximum:"",current);
    out.reply.review.reset();
    if(!out.reply.operation.attempted||!out.reply.operation.session_usable||out.reply.operation.error!=FfiOperationError_Success)return out;
    auto q=parseFeeReview(out.reply.operation.payload);auto raw=nlohmann::json::parse(out.reply.operation.payload,nullptr,false);
    if(!q.review||!raw.is_object()||!raw.contains("dry_run")||
        raw["dry_run"].value("fee_state",nlohmann::json{})!=feeStateToJson(after))return out;
    if(!fillAsyncRootQuote(i.root,*q.review,after,out.balance,buffer,false,false,pinned?&pinned->root:nullptr,0,"0",out.reply.next_reserve))return out;
    if(!canonicalTerms(i)||!current())return out;
    out.reply.fresh={i.root.identity,i.root.height,std::stoull(q.review->report.cycles),i.root.wire_bytes,
        i.root.reserve_at_head,out.balance,true,true,true,true};
    if(pinned){auto approved=digest(*pinned);if(!approved||refusal(*pinned,*approved,i,out.reply.fresh,false,true,true,true))return out;}
    out.reply.review=i;return out;
}
inline AssociatedTokenQuoteReply Session::quoteAssociatedToken(const AssociatedTokenRequest& request,unsigned buffer,const std::function<bool()>& current){
    std::lock_guard guard(mutex_);
    // This path is strictly unsigned. On a moving head only, repeat the
    // complete coherent observation and simulation, never a dispatch.
    for(unsigned attempt=0;attempt<3;++attempt){
        auto prepared=associatedQuoteLocked(request,buffer,nullptr,current);
        if(prepared.reply.review||!prepared.height||!leaseUsableLocked()||!current||!current())return prepared.reply;
        uint64_t height=0;uint8_t hash[32]{};
        if(field_session_head_identity(handle_,&height,&hash)!=FIELD_SESSION_SUCCESS||
           (height==prepared.height&&!std::memcmp(hash,prepared.head,32)))return prepared.reply;
        if(attempt==2){
            prepared.reply.operation=ownedPrivateFailure("ata_head_changed");
            return prepared.reply;
        }
    }
    return {};
}
inline AssociatedTokenDispatchReply Session::submitAssociatedToken(const token_review::AssociatedIntent& review,const std::string& approved,
    const std::function<bool()>& current,const std::function<bool(const token_review::AssociatedIntent&,const generic_approval::FreshQuote&)>& consume,bool mutable_ack){
    using namespace token_review;using namespace marshalling;
    std::lock_guard guard(mutex_);AssociatedTokenDispatchReply out;out.submission=ownedPrivateFailure("ata_approval_mismatch");
    auto expected=digest(review);
    if(!expected||*expected!=approved||!current||!current()||!consume||!mutable_ack)return out;
    const auto& id=review.root.identity;
    AssociatedTokenRequest request{id.request_id,id.session_generation,id.wallet_scope_hash,id.zone,id.caller_key,review.call};
    auto prepared=associatedQuoteLocked(request,0,&review,current);out.recheck=prepared.reply;
    if(!out.recheck.review||!out.recheck.operation.session_usable||
        refusal(review,approved,*out.recheck.review,out.recheck.fresh,false,true,true,mutable_ack))return out;
    out.submission=associatedInvokeLocked(prepared,false,review.root.gas_limit,review.root.approved_maximum,[&]{
        return current()&&consume(*out.recheck.review,out.recheck.fresh);
    });
    if(!out.submission.attempted)return out;
    const auto raw=nlohmann::json::parse(out.submission.payload,nullptr,false);
    const auto hash=raw.is_object()?raw.value("tx_hash",std::string{}):std::string{};
    const bool recorded=isProgramCallId(hash)&&recordSubmissionHash(storage_dir_,review,hash);
    const auto fee=raw.is_object()&&raw.contains("fee")?detail::parseDeclaredFee(raw["fee"]):std::nullopt;
    auto payer=detail::base58AccountId(review.call.owner);
    if(!recorded||!fee||!payer||!raw.value("success",false)||!out.submission.session_usable||fee->kind!=FeeKind::Public||
        fee->payer!=*payer||fee->tip!="0"||!fee->refund_to.empty()||fee->max_fee!=review.root.approved_maximum||
        fee->gas_limit!=std::to_string(review.root.gas_limit)){
        out.submission.error=FfiOperationError_InternalError;
        out.submission.payload=nlohmann::json{{"success",false},{"tx_hash",hash},{"error","ata_result_unverified"},{"is_dry_run",false}}.dump();
    }
    return out;
}
