// SPDX-License-Identifier: MIT OR Apache-2.0
// Included within field::official_lez; all state observations and dispatch
// use the existing Field-owned Rust wallet, under its Session mutex.
inline TransferReply Session::associatedPrivateInvokeLocked(const AssociatedPrivatePrepared& prepared,
    const AssociatedPrivateRequest& input,bool dry,uint64_t gas,const std::string& maximum,const std::function<bool()>& barrier){
    using namespace marshalling;using namespace token_review;
    if(!prepared.reply.review||!leaseUsableLocked()||!barrier||prepared.ata_packed.empty()||prepared.token_packed.empty())
        return ownedPrivateFailure("ata_private_context_unverified");
    const auto& i=*prepared.reply.review;const bool foreign=associatedPrivateForeign(i);
    if(input.foreign!=foreign||input.recipient!=i.recipient||input.owner!=i.root.identity.signer||
        input.definition!=i.definition||input.amount_le16!=i.amount_le16||i.accepts_async!=foreign||!i.accepts_mutable)
        return ownedPrivateFailure("ata_private_context_unverified");
    FieldAtaPrivateRequest request{};auto& base=request.base;
    base.route=foreign?7:6;
    const auto copy=[&](std::string value,uint8_t (&bytes)[32]){
        FfiBytes32 id{};if(!hexToBytes32(value,&id))return false;std::memcpy(bytes,id.data,32);return true;
    };
    if(!copy(zone_,base.zone)||!copy(std::string(kAtaDeployment.program),base.ata_program)||
        !copy(std::string(kAtaDeployment.image),base.ata_image)||!copy(std::string(kTokenDeployment.program),base.token_program)||
        !copy(std::string(kTokenDeployment.image),base.token_image)||!copy(i.definition,base.definition)||
        !copy(i.root.identity.signer,base.owner)||!copy(i.recipient,base.recipient_owner)||
        !copy(i.source_holding,base.source_holding)||!copy(i.recipient,base.destination_holding)||
        !copy(i.source_state_hash,base.source_state_hash)||!copy(i.definition_state_hash,base.definition_state_hash)||
        (!foreign&&!copy(i.recipient_state_hash,base.destination_state_hash))||!hexToU128(i.amount_le16,&base.amount))
        return ownedPrivateFailure("ata_private_context_unverified");
    if(i.token_trust.category!=kMutableTestnet||!validAtaTrust(i.ata_trust))return ownedPrivateFailure("ata_deployment_unverified");
    base.ata_immutable=false;base.token_immutable=false;base.head_height=prepared.height;
    std::memcpy(base.head_hash,prepared.head,32);
    base.ata_packed=prepared.ata_packed.data();base.ata_packed_len=prepared.ata_packed.size();
    base.token_packed=prepared.token_packed.data();base.token_packed_len=prepared.token_packed.size();
    if(foreign){
        if(!foreignTokenReceiveRequestSyntax(input.link)||sha256Hex(input.link)!=i.request_hash||
            bytesToHex(prepared.evidence.recipient,32)!=i.recipient||prepared.evidence.recovery_bound!=i.recovery_bound)
            return ownedPrivateFailure("ata_private_receiver_unverified");
        request.receive_link=reinterpret_cast<const uint8_t*>(input.link.data());request.receive_link_len=input.link.size();
        request.receive_evidence=prepared.evidence;
    }else if(!input.link.empty())return ownedPrivateFailure("ata_private_receiver_unverified");
    FfiFeeParams fee{};fee.has_payer=true;fee.payer_is_public=true;std::memcpy(fee.payer.data,base.owner,32);
    if(!maximum.empty()){
        auto cap=detail::parseU128Decimal(maximum);
        const uint64_t increment=(!foreign||!i.recovery_bound)?kPrivateVerifyGas:0;
        if(!cap||!*cap||gas<increment||!gas)return ownedPrivateFailure("ata_private_fee_invalid");
        fee.has_gas_limit=true;fee.gas_limit=gas-increment;fee.has_max_fee=true;
        for(unsigned n=0;n<16;++n)fee.max_fee.data[n]=uint8_t(*cap>>(8*n));
    }else if(!dry)return ownedPrivateFailure("ata_private_fee_invalid");
    FfiFeeState actual{};uint64_t height=0;uint8_t head[32]{};
    if(rust::feeState(handle_,&actual)!=FfiOperationError_Success||feeStateToJson(actual)!=feeStateToJson(prepared.state)||
        (!foreign&&!ownedPrivateSyncLocked(actual))||
        field_session_head_identity(handle_,&height,&head)!=FIELD_SESSION_SUCCESS||height!=prepared.height||
        std::memcmp(head,prepared.head,32)||(dry&&!barrier()))return ownedPrivateFailure("ata_private_context_changed");
    const auto opts=rust::options(fee,dry);FieldSendResult raw{};
    AtaAttemptBoundary attempt{barrier};
    auto transport=field_session_ata_private_send(handle_,&request,&opts,dry?nullptr:&AtaAttemptBoundary::commit,dry?nullptr:&attempt,&raw);auto code=rust::stockCode(transport,raw);rust::SendView view(raw);
    if(transport==FIELD_SESSION_POISONED||!leaseUsableLocked())poisoned_=true;
    if(!dry&&!attempt.committed)return ownedPrivateFailure("ata_private_preflight_not_sent");
    // Pinned shared_secrets() enumerates witnessed private actor states:
    // one for an owned private recipient; zero for foreign clear delivery
    // (including first recovery) and for unsigned dry-run reports.
    const uint64_t expected=dry||foreign?0u:1u;
    if((raw.success&&raw.secret_count!=expected)||(dry&&raw.has_hash)||(!dry&&!raw.has_hash)||
       (raw.success&&raw.is_dry_run!=dry)){
        auto invalid=nlohmann::json{{"success",false},{"tx_hash",view.hash},{"error","ata_private_result_unverified"},{"is_dry_run",false}};
        return {FfiOperationError_InternalError,invalid.dump(),true,!poisoned_};
    }
    return {code,rust::transferJson(view,code,"associated private token result: "),true,!poisoned_};
}
inline Session::AssociatedPrivatePrepared Session::associatedPrivateQuoteLocked(const AssociatedPrivateRequest& request,unsigned buffer,
    const token_review::AssociatedPrivateIntent* pinned,const std::function<bool()>& current,const std::function<bool()>& preview){
    using namespace marshalling;using namespace token_review;
    AssociatedPrivatePrepared out;out.reply.operation=ownedPrivateFailure("ata_private_context_unverified");
    out.reply.refusal="ata_private_context_unverified";
    const auto source=associatedHoldingId(request.owner,request.definition);
    const auto instruction=associatedPrivateInstruction(request.owner,request.recipient,request.definition,request.amount_le16);
    if(!source||!instruction||!current||!preview||!current()||!request.request_id||!request.session_generation||
       request.scope_hash!=scope_hash_||request.zone!=zone_||zone_!=kAtaDeployment.zone||
       !validOwnedPrivateCallerKey(request.caller_key)||!request.accepts_mutable||
       request.accepts_async!=request.foreign||buffer>1000||
       (request.foreign?!foreignTokenReceiveRequestSyntax(request.link):!request.link.empty()))return out;
    FfiBytes32 owner{},recipient{},program{},ata_program{},source_id{},definition{};FfiFeeState before{},after{};
    uint8_t amount[16]{};
    if(!hexToBytes32(request.owner,&owner)||!hexToBytes32(request.recipient,&recipient)||!hexToBytes32(*source,&source_id)||
        !hexToBytes32(std::string(kTokenDeployment.program),&program)||!hexToBytes32(std::string(kAtaDeployment.program),&ata_program)||
        !hexToBytes32(request.definition,&definition)||!hexToU128(request.amount_le16,&amount)||
        rust::feeState(handle_,&before)!=FfiOperationError_Success)return out;
    if(!request.foreign&&!ownedPrivateSyncLocked(before)){out.reply.refusal="token_quote_private_sync_needed";return out;}
    if(field_session_head_identity(handle_,&out.height,&out.head)!=FIELD_SESSION_SUCCESS||!out.height)return out;
    if(before.height!=out.height){out.reply.refusal="token_quote_head_changed";return out;}
    out.reply.refusal="ata_private_program_unverified";
    auto common=tokenCommonLocked(current,true);if(!common||common->trust.category!=kMutableTestnet)return out;
    auto read=[&](std::string_view id){return ownedPrivatePublicReadLocked(id);};
    std::vector<uint8_t> ata_elf;auto ata=verifyAtaTrust(read,current,&ata_elf);if(!ata)return out;
    auto packed=ataCatalogLocked(ata_elf);if(!packed)return out;
    out.reply.refusal="ata_private_account_unverified";
    FfiAccountList inventory{};if(rust::listAccounts(handle_,&inventory)!=FfiOperationError_Success)return out;
    struct Free{FfiAccountList* a;~Free(){rust::freeAccounts(a);}} free{&inventory};
    if((inventory.count&&!inventory.entries)||inventory.count>100000)return out;
    size_t owner_count=0,recipient_count=0;bool public_source=false,private_recipient=false;
    for(size_t n=0;n<inventory.count;++n){const auto& a=inventory.entries[n];
        if(!std::memcmp(a.account_id.data,owner.data,32)){++owner_count;public_source=a.is_public;}
        if(!std::memcmp(a.account_id.data,recipient.data,32)){++recipient_count;private_recipient=!a.is_public;}
        // A derived public holding never becomes a wallet-owned signer.
        if(!std::memcmp(a.account_id.data,source_id.data,32))return out;
    }
    FfiSigningKeyState key{};
    if(owner_count!=1||!public_source||rust::initialKey(handle_,&owner,&key)!=FfiOperationError_Success||key.key_type!=FfiKeyType_Schnorr||
        (request.foreign?recipient_count!=0:recipient_count!=1||!private_recipient))return out;
    out.reply.refusal="ata_private_holding_unverified";
    auto root=ownedPrivateActorLocked(owner,ata_program,true,true),holding=ownedPrivateActorLocked(source_id,program,true),
        def=ownedPrivateActorLocked(definition,program,true);
    if(!root||!holding||!def||!decodeTokenDefinition(def->data,TokenDefinitionLayout::ActorV04))return out;
    auto sh=decodeTokenHolding(holding->data,TokenHoldingLayout::ActorV04);
    if(!sh||std::memcmp(sh->definition_id.data(),definition.data,32)||
        std::lexicographical_compare(sh->quantity_le.rbegin(),sh->quantity_le.rend(),std::rbegin(amount),std::rend(amount)))return out;
    AssociatedPrivateIntent i;i.route=request.foreign?kAssociatedForeignPrivateRoute:kAssociatedOwnedPrivateRoute;
    i.recipient=request.recipient;i.definition=request.definition;i.amount_le16=request.amount_le16;
    i.source_holding=*source;i.source_state_hash=programArtifactSha256(holding->data);i.definition_state_hash=programArtifactSha256(def->data);
    i.token_trust=common->trust;i.ata_trust=*ata;i.accepts_mutable=true;i.accepts_async=request.foreign;i.delivery=request.foreign?"clear":"atomic";
    i.root.identity={request.request_id,request.session_generation,request.caller_key,scope_hash_,zone_,request.owner,
        std::string(kAtaDeployment.program),std::string(kAtaDeployment.image),std::string(kAtaIdlSha256),
        *instruction,root->nonce,programArtifactSha256(root->data)};
    out.reply.refusal="token_nonce_already_attempted";
    if(!tokenNonceAvailable(storage_dir_,i.root.identity,false))return out;
    out.reply.refusal="ata_private_receiver_unverified";
    if(request.foreign){
        // Reuse authenticated contiguous reviewed-history prefix logic. This
        // temporary anchor carries only the old verified head and digest.
        ForeignPrivateIntent anchor;
        if(pinned){anchor.root.height=pinned->root.height;anchor.verified_head=pinned->verified_head;anchor.history_hash=pinned->history_hash;}
        FieldSessionStatus verification=FIELD_SESSION_INVALID_INPUT;
        auto evidence=verifyLinkLocked(request.link,request.definition,common->trust,pinned?&anchor:nullptr,&verification);
        if(!evidence||evidence->head_height!=out.height||std::memcmp(evidence->head_hash,out.head,32)||
            bytesToHex(evidence->recipient,32)!=request.recipient){
            if(verification==FIELD_SESSION_HISTORY_PENDING){
                out.reply.operation=ownedPrivateFailure("recipient_verification_in_progress");
                out.reply.refusal="recipient_verification_in_progress";
            }else if(verification==FIELD_SESSION_HEAD_ADVANCED)
                out.reply.refusal="token_quote_head_changed";
            else if(evidence&&(evidence->head_height!=out.height||std::memcmp(evidence->head_hash,out.head,32))){
                out.reply.refusal="ata_private_quote_snapshot_changed";
                // A fully verified newer recipient head can legitimately
                // arrive while the earlier fee snapshot is being observed.
                // Reuse the existing read-only bounded descendant verifier:
                // exact old hash, contiguous blocks, no loader mutation,
                // exact new head, zone and program header. Never reuse either
                // mismatching observation as a fee or dispatch approval.
                if(associatedRecipientHeadAdvanced(out.height,bytesToHex(out.head,32),
                    evidence->head_height,bytesToHex(evidence->head_hash,32),
                    bytesToHex(evidence->recipient,32)==request.recipient,current(),[&]{
                        auto scoped=makeReceiveInit(zone_,request.definition,request.recipient,request.owner,
                            common->trust,common->packed);
                        return scoped&&field_session_token_head_descendant(handle_,&*scoped,out.height,&out.head,
                            evidence->head_height,&evidence->head_hash)==FIELD_SESSION_SUCCESS&&current();
                    }))
                    out.reply.refusal="token_quote_head_changed";
            }
            return out;
        }
        out.evidence=*evidence;i.request_hash=bytesToHex(evidence->link_hash,32);i.init_hash=bytesToHex(evidence->init_tx,32);
        i.init_payer=bytesToHex(evidence->init_payer,32);i.init_commitment=bytesToHex(evidence->commitment,32);
        i.verified_head=bytesToHex(evidence->head_hash,32);i.history_hash=bytesToHex(evidence->history_hash,32);
        i.recovery_bound=evidence->recovery_bound;
    }else{
        auto recipient_state=ownedPrivateActorLocked(recipient,program,false);
        if(!recipient_state)return out;
        auto rh=decodeTokenHolding(recipient_state->data,TokenHoldingLayout::ActorV04);
        if(!rh||std::memcmp(rh->definition_id.data(),definition.data,32))return out;
        i.recipient_nonce=recipient_state->nonce;i.recipient_state_hash=programArtifactSha256(recipient_state->data);
        std::string domain="Field/ata-private-catalog/v1";domain.push_back('\0');
        i.catalog_sha256=sha256Hex(domain+programArtifactSha256(*packed)+programArtifactSha256(common->packed));
    }
    out.reply.refusal="ata_private_network_unverified";
    FfiU128 funds{};uint64_t now=0;uint8_t head[32]{};
    if(rust::balance(handle_,&owner,true,&funds.data)!=FfiOperationError_Success||
        rust::feeState(handle_,&after)!=FfiOperationError_Success||
        field_session_head_identity(handle_,&now,&head)!=FIELD_SESSION_SUCCESS||!current())return out;
    if(feeStateToJson(before)!=feeStateToJson(after)||now!=out.height||std::memcmp(head,out.head,32)){
        out.reply.refusal="token_quote_head_changed";return out;
    }
    if(!request.foreign&&!ownedPrivateSyncLocked(after)){out.reply.refusal="token_quote_private_sync_needed";return out;}
    out.reply.refusal="ata_private_terms_changed";
    if(pinned){
        auto comparison=i;comparison.root=pinned->root;comparison.root.identity=i.root.identity;
        // Exact reviewed prefix was independently verified against this head.
        if(request.foreign){comparison.verified_head=pinned->verified_head;comparison.history_hash=pinned->history_hash;}
        if(canonicalTerms(comparison)!=canonicalTerms(*pinned))return out;
    }
    out.ata_packed=std::move(*packed);out.token_packed=std::move(common->packed);out.balance=u128LeToDecimal(funds.data);out.state=after;
    out.reply.review=i;
    out.reply.refusal="ata_private_quote_unavailable";
    out.reply.operation=associatedPrivateInvokeLocked(out,request,true,pinned?pinned->root.gas_limit:0,
        pinned?pinned->root.approved_maximum:"",[&]{return current()&&preview();});
    out.reply.review.reset();
    if(!out.reply.operation.attempted||!out.reply.operation.session_usable||out.reply.operation.error!=FfiOperationError_Success){
        const auto failure=nlohmann::json::parse(out.reply.operation.payload,nullptr,false);
        if(out.reply.operation.session_usable){
            FfiFeeState observed{};uint64_t observedHeight=0;uint8_t observedHead[32]{};
            if(rust::feeState(handle_,&observed)==FfiOperationError_Success&&
               field_session_head_identity(handle_,&observedHeight,&observedHead)==FIELD_SESSION_SUCCESS&&
               (feeStateToJson(observed)!=feeStateToJson(after)||observedHeight!=out.height||std::memcmp(observedHead,out.head,32)))
                out.reply.refusal="token_quote_head_changed";
        }
        return out;
    }
    auto q=parseFeeReview(out.reply.operation.payload);auto raw=nlohmann::json::parse(out.reply.operation.payload,nullptr,false);
    // Reject a quote which finished after the reviewed snapshot changed.
    FfiFeeState post{};now=0;std::memset(head,0,sizeof(head));
    if(!q.review||!raw.is_object()||!raw.contains("dry_run")||
        rust::feeState(handle_,&post)!=FfiOperationError_Success||
        field_session_head_identity(handle_,&now,&head)!=FIELD_SESSION_SUCCESS)return out;
    if(raw["dry_run"].value("fee_state",nlohmann::json{})!=feeStateToJson(after)||
       feeStateToJson(post)!=feeStateToJson(after)||now!=out.height||std::memcmp(head,out.head,32)){
        out.reply.refusal="token_quote_head_changed";return out;
    }
    if(!request.foreign&&!ownedPrivateSyncLocked(post)){out.reply.refusal="token_quote_private_sync_needed";return out;}
    const bool proof=!request.foreign||!i.recovery_bound;
    out.reply.refusal="ata_private_approved_fee_changed";
    if(!fillAsyncRootQuote(i.root,*q.review,after,out.balance,buffer,false,proof,pinned?&pinned->root:nullptr,0,"0",out.reply.next_reserve))return out;
    out.reply.refusal="ata_private_terms_changed";
    if(!canonicalTerms(i)||!current())return out;
    auto& fresh=out.reply.fresh;fresh.quote={i.root.identity,i.root.height,
        std::stoull(q.review->report.cycles)+(proof?kPrivateVerifyGas:0),i.root.wire_bytes,i.root.reserve_at_head,out.balance,true,true,true,true};
    fresh.public_software_source_owned=true;fresh.private_recipient_owned=!request.foreign;fresh.private_recipient_synced=!request.foreign;
    fresh.foreign_not_owned=request.foreign;fresh.request_decoded_and_exactly_bound=request.foreign;
    fresh.canonical_request_bytes=request.foreign?request.link:"";fresh.initialization_and_current_history_verified=request.foreign;
    fresh.delivery_mode_verified=true;fresh.sdk_source_grant_verified=true;fresh.recovery_branch_verified=request.foreign;fresh.recovery_bound=i.recovery_bound;
    if(pinned){
        if(request.foreign){fresh.reviewed_prefix_verified=true;fresh.reviewed_head=pinned->verified_head;
            fresh.reviewed_history=pinned->history_hash;fresh.reviewed_height=pinned->root.height;}
        auto approved=digest(*pinned);if(!approved)return out;
        if(const auto rejected=refusal(*pinned,*approved,i,fresh,false,true,true,true)){
            // Only fixed categorical validators; never raw chain data.
            out.reply.refusal=rejected;return out;
        }
    }
    out.reply.refusal.clear();out.reply.review=i;return out;
}
inline AssociatedPrivateQuoteReply Session::quoteAssociatedPrivateToken(const AssociatedPrivateRequest& request,unsigned buffer,
    const std::function<bool()>& current,const std::function<bool()>& preview){
    std::lock_guard guard(mutex_);return associatedPrivateQuoteLocked(request,buffer,nullptr,current,preview).reply;
}
inline AssociatedPrivateDispatchReply Session::submitAssociatedPrivateToken(const token_review::AssociatedPrivateIntent& review,const std::string& link,
    const std::string& approved,const std::function<bool()>& current,const std::function<bool()>& preview,
    const std::function<bool(const token_review::AssociatedPrivateIntent&,const token_review::AssociatedPrivateFreshQuote&)>& consume,bool mutable_ack){
    using namespace token_review;using namespace marshalling;
    std::lock_guard guard(mutex_);AssociatedPrivateDispatchReply out;out.submission=ownedPrivateFailure("ata_private_approval_mismatch");
    const bool foreign=associatedPrivateForeign(review);auto expected=digest(review);
    if(!expected||*expected!=approved||!current||!current()||!consume||!mutable_ack||
        (foreign?sha256Hex(link)!=review.request_hash:!link.empty()))return out;
    const auto& id=review.root.identity;AssociatedPrivateRequest request{id.request_id,id.session_generation,
        id.wallet_scope_hash,id.zone,id.caller_key,id.signer,review.definition,review.recipient,review.amount_le16,link,
        foreign,review.accepts_mutable,review.accepts_async};
    auto prepared=associatedPrivateQuoteLocked(request,0,&review,current,preview);out.recheck=prepared.reply;
    if(!out.recheck.review||!out.recheck.operation.session_usable||
        refusal(review,approved,*out.recheck.review,out.recheck.fresh,false,true,true,mutable_ack))return out;
    out.submission=associatedPrivateInvokeLocked(prepared,request,false,review.root.gas_limit,review.root.approved_maximum,[&]{
        return current()&&consume(*out.recheck.review,out.recheck.fresh);
    });
    if(!out.submission.attempted){
        out.recheck.refusal="ata_private_attempt_barrier_unverified";
        // An actual dispatch attempt is never retried. The Core separately
        // certifies absence of durable attempt before honoring this reason.
        FfiFeeState observed{};uint64_t height=0;uint8_t head[32]{};
        if(out.submission.session_usable&&rust::feeState(handle_,&observed)==FfiOperationError_Success&&
           field_session_head_identity(handle_,&height,&head)==FIELD_SESSION_SUCCESS&&
           (feeStateToJson(observed)!=feeStateToJson(prepared.state)||height!=prepared.height||std::memcmp(head,prepared.head,32)))
            out.recheck.refusal="token_quote_head_changed";
        return out;
    }
    const auto raw=nlohmann::json::parse(out.submission.payload,nullptr,false);
    const auto hash=raw.is_object()?raw.value("tx_hash",std::string{}):std::string{};
    const bool recorded=isProgramCallId(hash)&&recordSubmissionHash(storage_dir_,review,hash);
    const auto fee=raw.is_object()&&raw.contains("fee")?detail::parseDeclaredFee(raw["fee"]):std::nullopt;
    auto payer=detail::base58AccountId(review.root.identity.signer);
    if(!recorded||!fee||!payer||!raw.value("success",false)||!out.submission.session_usable||
        fee->kind!=FeeKind::Public||fee->payer!=*payer||fee->tip!="0"||!fee->refund_to.empty()||
        fee->max_fee!=review.root.approved_maximum||fee->gas_limit!=std::to_string(review.root.gas_limit)){
        out.submission.error=FfiOperationError_InternalError;
        out.submission.payload=nlohmann::json{{"success",false},{"tx_hash",hash},{"error","ata_private_result_unverified"},{"is_dry_run",false}}.dump();
    }
    return out;
}
