#include <logos_test.h>

// Fungible tokens: the offline planning layer, and the guarantee that no
// token transaction can be journaled, signed or submitted.

#include "execution_eligibility.h"
#include "token_initialization_plan.h"
#include "token_transfer_plan.h"
#include "display_program_evidence_cache.h"

#include <string>
#include <fstream>
#include <tuple>
#include <vector>

namespace {

const std::string kModuleSource =
#include "fw_module_source.inc"
    ;

const std::string kHolder(64, 'a');
const std::string kDefinition = std::string(62, '0') + "0b";
const std::string kProgram(64, 'c');

std::string functionBody(const std::string& signature)
{
    const auto start = kModuleSource.find(signature);
    if (start == std::string::npos)
        return {};
    const auto end = kModuleSource.find("\n}\n", start);
    return kModuleSource.substr(start, end - start);
}

} // namespace

LOGOS_TEST(token_initialization_plan_matches_the_actor_abi)
{
    const auto plan = field::buildTokenInitializationPlan(kHolder, kDefinition, kProgram);
    LOGOS_ASSERT_TRUE(plan.has_value());
    // The holder's token actor signs and pays; the definition is declared.
    LOGOS_ASSERT_EQ(plan->account_ids.size(), std::size_t(2));
    LOGOS_ASSERT_EQ(plan->account_ids[0], kHolder);
    LOGOS_ASSERT_EQ(plan->account_ids[1], kDefinition);
    LOGOS_ASSERT_TRUE(plan->signing_requirements == (std::vector<bool>{true, false}));
    LOGOS_ASSERT_EQ(plan->payer_account_id, kHolder);
    LOGOS_ASSERT_EQ(plan->root_mention, std::uint64_t(0));
    LOGOS_ASSERT_TRUE(plan->actor_program_ids == (std::vector<std::string>{kProgram, kProgram}));
    // InitializeHolding: tag 1, then the 32-byte definition id.
    LOGOS_ASSERT_EQ(plan->message.size(), std::size_t(33));
    LOGOS_ASSERT_EQ(plan->message[0], std::uint8_t(1));
    for (std::size_t i = 1; i < 32; ++i)
        LOGOS_ASSERT_EQ(plan->message[i], std::uint8_t(0));
    LOGOS_ASSERT_EQ(plan->message[32], std::uint8_t(0x0b));
}

LOGOS_TEST(token_initialization_plan_refuses_unsafe_inputs)
{
    const std::vector<std::tuple<std::string, std::string, std::string>> bad{
        {"", kDefinition, kProgram},
        {std::string(64, 'A'), kDefinition, kProgram},
        {std::string(64, '0'), kDefinition, kProgram},
        {kHolder, kHolder, kProgram},
        {kHolder, kDefinition, kDefinition},
        {kHolder, kDefinition, kHolder},
        {kHolder, kDefinition, std::string(63, 'c')},
        {kHolder, kDefinition, "0x" + std::string(62, 'c')}};
    for (const auto& [holder, definition, program] : bad)
        LOGOS_ASSERT_FALSE(field::buildTokenInitializationPlan(holder, definition, program).has_value());
}

LOGOS_TEST(token_transfer_plan_is_offline_and_exact)
{
    const std::string recipient(64, 'e');
    const std::string amount = "e8030000000000000000000000000000";  // 1000, u128 LE
    const auto plan = field::buildTokenTransferPlan(kHolder, recipient, kDefinition, kProgram, amount);
    LOGOS_ASSERT_TRUE(plan.has_value());
    LOGOS_ASSERT_TRUE(plan->account_ids == (std::vector<std::string>{kHolder, recipient}));
    LOGOS_ASSERT_EQ(plan->message.size(), std::size_t(49));
    LOGOS_ASSERT_EQ(plan->message[0], std::uint8_t(2));
    LOGOS_ASSERT_EQ(plan->message[33], std::uint8_t(0xe8));
    LOGOS_ASSERT_EQ(plan->message[34], std::uint8_t(0x03));
    // Zero, self and malformed transfers are never planned.
    LOGOS_ASSERT_FALSE(field::buildTokenTransferPlan(kHolder, recipient, kDefinition, kProgram,
                                                     std::string(32, '0')).has_value());
    LOGOS_ASSERT_FALSE(field::buildTokenTransferPlan(kHolder, kHolder, kDefinition, kProgram, amount).has_value());
    LOGOS_ASSERT_FALSE(field::buildTokenTransferPlan(kHolder, recipient, kDefinition, kProgram, "e803").has_value());
}

LOGOS_TEST(token_routes_are_never_executable)
{
    // No token request kind exists, and nothing token-related reaches the
    // execution allowlist, the journal, signing or LEZ submission.
    const auto discover = functionBody("std::string FieldWalletModule::wallet_discover_token(");
    const auto impl = functionBody("nlohmann::json FieldWalletModule::discoverTokenImpl(");
    const auto preflight = functionBody("std::string FieldWalletModule::wallet_preflight_token_transfer(");
    LOGOS_ASSERT_FALSE(discover.empty());
    LOGOS_ASSERT_FALSE(impl.empty());
    LOGOS_ASSERT_FALSE(preflight.empty());
    for (const auto* body : {&discover, &impl, &preflight}) {
        for (const char* forbidden : {"send_generic_public_transaction", "send_program_deployment_transaction",
                                      "transaction_state_.create", "beginExecution", "markSucceeded",
                                      "markIndeterminate", "EligibleExecution", "fee_params",
                                      "\"previewSupported\", true", "\"executionSupported\", true"})
            LOGOS_ASSERT_TRUE(body->find(forbidden) == std::string::npos);
    }
    LOGOS_ASSERT_TRUE(discover.find("isTrustedApprovalCaller(logos::currentCaller())") != std::string::npos);
    LOGOS_ASSERT_TRUE(preflight.find("isTrustedApprovalCaller(logos::currentCaller())") != std::string::npos);
    LOGOS_ASSERT_TRUE(discover.find("ExclusiveOperation exclusive(transaction_state_)") != std::string::npos);
    LOGOS_ASSERT_TRUE(preflight.find("ExclusiveOperation exclusive(transaction_state_)") != std::string::npos);
    // Zone and wallet changes during the reads are refused.
    LOGOS_ASSERT_TRUE(impl.find("wallet_context_changed") != std::string::npos);
    LOGOS_ASSERT_TRUE(kModuleSource.find("TransactionRequestKind::Token") == std::string::npos);
}

#include "token_attempt_journal.h"

LOGOS_TEST(token_review_binds_second_actor_and_definition)
{
    field::token_review::Intent i;
    i.kind="token_transfer"; i.definition=kDefinition;
    i.counterparty=std::string(64,'d'); i.amount_le16="01"+std::string(30,'0');
    i.counterparty_state_hash=std::string(64,'e'); i.definition_state_hash=std::string(64,'e');
    i.header_sha256="596178927d90dcbab8beb2e5323959d6ee6467c4caba6616f44f62d91a1f5a70";
    i.trust={field::token_review::kRegisteredImmutable,std::string(64,'c'),i.header_sha256,std::string(field::kTokenDeployment.user_elf_sha256)};
    const auto plan=field::buildTokenTransferPlan(kHolder,i.counterparty,i.definition,std::string(field::kTokenDeployment.program),i.amount_le16);
    LOGOS_ASSERT_TRUE(plan.has_value());
    i.root.identity={12,1,"field_wallet_ui",std::string(64,'1'),std::string(field::kTokenDeployment.zone),
        kHolder,std::string(field::kTokenDeployment.program),std::string(field::kTokenDeployment.image),field::token_review::kIdlSha256,
        field::loaderBytesHex(plan->message),"1",std::string(64,'5')};
    i.root.height=10;i.root.gas_limit=100;i.root.wire_bytes=200;
    i.root.estimated_fee="100";i.root.reserve_at_head="200";i.root.approved_maximum="250";
    const auto h=field::token_review::digest(i);
    const auto terms=field::token_review::canonicalTerms(i);
    LOGOS_ASSERT_TRUE(h && terms);
    LOGOS_ASSERT_TRUE(field::token_review::parseTerms(*terms).has_value());
    auto bad=*terms;
    bad["authorizes"][1]=true;
    LOGOS_ASSERT_FALSE(field::token_review::parseTerms(bad).has_value());
    bad=*terms;bad["actors"][1]=std::string(64,'9');
    LOGOS_ASSERT_FALSE(field::token_review::parseTerms(bad).has_value());
    auto fresh=i;
    field::generic_approval::FreshQuote q{i.root.identity,11,80,200,"220","260",true,true,true,true};
    LOGOS_ASSERT_TRUE(field::token_review::refusal(i,*h,fresh,q,false,true,true)==nullptr);
    auto mut=i;
    mut.header_sha256="904486403cb7f9903d24bda330f506cb6265e4c141373c9e74324bc9f58730ce";
    mut.trust.category=field::token_review::kMutableTestnet;
    mut.trust.header_sha256=mut.header_sha256;
    auto mh=field::token_review::digest(mut);
    LOGOS_ASSERT_TRUE(mh && *mh!=*h);
    LOGOS_ASSERT_FALSE(field::token_review::executionDigest(mut,*mh).has_value());
    LOGOS_ASSERT_TRUE(field::token_review::executionDigest(mut,"mutable-testnet-v1/"+*mh)==mh);
    LOGOS_ASSERT_TRUE(field::token_review::refusal(mut,*mh,mut,q,false,true,true)!=nullptr);
    LOGOS_ASSERT_TRUE(field::token_review::refusal(mut,*mh,mut,q,false,true,true,true)==nullptr);
    auto revised=mut;revised.trust.registry_snapshot_sha256=std::string(64,'a');
    LOGOS_ASSERT_TRUE(field::token_review::refusal(mut,*mh,revised,q,false,true,true,true)!=nullptr);
    revised=mut;revised.definition_state_hash=std::string(64,'a');
    LOGOS_ASSERT_TRUE(field::token_review::refusal(mut,*mh,revised,q,false,true,true,true)!=nullptr);
    revised=mut;revised.root.identity.zone=std::string(64,'a');
    LOGOS_ASSERT_FALSE(field::token_review::digest(revised).has_value());
    revised=mut;revised.trust.elf_sha256=std::string(64,'a');
    LOGOS_ASSERT_FALSE(field::token_review::digest(revised).has_value());
    const auto path=std::filesystem::canonical(std::filesystem::temp_directory_path()) /
        ("field-token-journal-"+std::to_string(getpid()));
    LOGOS_ASSERT_TRUE(std::filesystem::create_directory(path));
    LOGOS_ASSERT_TRUE(chmod(path.c_str(),0700)==0);
    LOGOS_ASSERT_FALSE(field::token_review::recordAttempt(path,i,*h,fresh,q,true,false));
    LOGOS_ASSERT_TRUE(field::token_review::recordAttempt(path,i,*h,fresh,q,true,true));
    LOGOS_ASSERT_FALSE(field::token_review::recordAttempt(path,i,*h,fresh,q,true,true));
    auto next=i;next.root.identity.request_id=13;
    auto nextq=q;nextq.identity=next.root.identity;
    auto nextdigest=field::token_review::digest(next);
    LOGOS_ASSERT_TRUE(nextdigest.has_value());
    LOGOS_ASSERT_FALSE(field::token_review::recordAttempt(path,next,*nextdigest,next,nextq,true,true));
    const auto txhash=std::string(64,'a');
    LOGOS_ASSERT_FALSE(field::token_review::recoveredHash(path,i).has_value());
    LOGOS_ASSERT_TRUE(field::token_review::recordSubmissionHash(path,i,txhash));
    LOGOS_ASSERT_TRUE(field::token_review::recoveredHash(path,i)==txhash);
    LOGOS_ASSERT_FALSE(field::token_review::recoveredHash(path,next).has_value());
    const auto hint = path / field::token_review::kAttemptDir / (*field::token_review::attemptName(i)+".tx");
    LOGOS_ASSERT_TRUE(chmod(hint.c_str(),0644)==0);
    LOGOS_ASSERT_FALSE(field::token_review::recoveredHash(path,i).has_value());
    LOGOS_ASSERT_TRUE(chmod(hint.c_str(),0600)==0);
    LOGOS_ASSERT_FALSE(field::token_review::recordSubmissionHash(path,i,txhash));
    LOGOS_ASSERT_FALSE(field::token_review::recordSubmissionHash(path,next,txhash));
    LOGOS_ASSERT_EQ(std::filesystem::remove_all(path),std::uintmax_t(4));

    LOGOS_ASSERT_TRUE(field::token_review::refusal(i,*h,fresh,q,false,true,false)!=nullptr);
    LOGOS_ASSERT_TRUE(field::token_review::refusal(i,*h,fresh,q,true,true,true)!=nullptr);
    fresh.counterparty_state_hash=std::string(64,'9');
    LOGOS_ASSERT_TRUE(field::token_review::refusal(i,*h,fresh,q,false,true,true)!=nullptr);
    fresh=i;fresh.definition=std::string(64,'8');
    LOGOS_ASSERT_TRUE(field::token_review::refusal(i,*h,fresh,q,false,true,true)!=nullptr);
    fresh=i;fresh.header_sha256=std::string(64,'7');
    LOGOS_ASSERT_TRUE(field::token_review::refusal(i,*h,fresh,q,false,true,true)!=nullptr);
    fresh=i;q.reserve_at_head="251";
    LOGOS_ASSERT_TRUE(field::token_review::refusal(i,*h,fresh,q,false,true,true)!=nullptr);
    i.kind="token_initialize";i.counterparty=kDefinition;i.amount_le16="";
    i.root.identity.instruction_hex=field::loaderBytesHex(
        field::buildTokenInitializationPlan(kHolder,kDefinition,kProgram)->message);
    LOGOS_ASSERT_TRUE(field::token_review::digest(i).has_value());
    LOGOS_ASSERT_TRUE(field::token_review::digest(i)!=h);
}

namespace {
field::token_review::OwnedPrivateIntent ownedPrivateTokenReview()
{
    field::token_review::OwnedPrivateIntent i;
    i.definition=kDefinition; i.recipient=std::string(64,'d');
    i.amount_le16="01"+std::string(30,'0'); i.payer=kHolder;
    i.recipient_nonce="0"; i.recipient_state_hash=std::string(64,'e');
    i.definition_state_hash=std::string(64,'8');
    i.header_sha256=field::token_review::ownedPrivatePinnedHeaderHash(); i.catalog_sha256=std::string(64,'7');
    const auto plan=field::buildTokenTransferPlan(kHolder,i.recipient,i.definition,
        std::string(field::kTokenDeployment.program),i.amount_le16);
    i.root.identity={12,1,"wallet:token",std::string(64,'1'),
        std::string(field::kTokenDeployment.zone),kHolder,
        std::string(field::kTokenDeployment.program),std::string(field::kTokenDeployment.image),
        std::string(field::token_review::kIdlSha256),field::loaderBytesHex(plan->message),
        "1",std::string(64,'5')};
    i.root.height=10;i.root.gas_limit=427248;i.root.wire_bytes=235823;
    i.root.estimated_fee="5276592";i.root.reserve_at_head="5304568";
    i.root.approved_maximum="5304568";
    return i;
}

field::token_review::OwnedPrivateFreshQuote ownedPrivateFresh(
    const field::token_review::OwnedPrivateIntent& i)
{
    return {{i.root.identity,i.root.height,423751,i.root.wire_bytes,
             i.root.reserve_at_head,"6000000",true,true,true,true},
            true,true,true,true,true,true};
}
}

LOGOS_TEST(owned_private_token_route_binds_three_actors_and_exact_deployment)
{
    using namespace field::token_review;
    auto i=ownedPrivateTokenReview();
    const auto terms=canonicalTerms(i);
    const auto h=digest(i);
    LOGOS_ASSERT_TRUE(terms && h);
    LOGOS_ASSERT_TRUE(parseOwnedPrivateTerms(*terms).has_value());
    LOGOS_ASSERT_FALSE(parseTerms(*terms).has_value());
    LOGOS_ASSERT_TRUE((*terms)["actor_kinds"]==nlohmann::json({"public_owned","private_owned","public_owned"}));
    LOGOS_ASSERT_TRUE((*terms)["authorizes"]==nlohmann::json({true,false,false}));
    LOGOS_ASSERT_TRUE((*terms)["actor_programs"][2]==std::string(64,'0'));
    for (const char* key:{"route","catalog_sha256","recipient_nonce","recipient_state","definition_state","payer_kind","privacy"}) {
        auto bad=*terms;bad.erase(key);
        LOGOS_ASSERT_FALSE(parseOwnedPrivateTerms(bad).has_value());
    }
    for (int actor:{1,2}) {
        auto bad=*terms;bad["authorizes"][actor]=true;
        LOGOS_ASSERT_FALSE(parseOwnedPrivateTerms(bad).has_value());
        bad=*terms;bad["actor_programs"][actor]=std::string(64,'6');
        LOGOS_ASSERT_FALSE(parseOwnedPrivateTerms(bad).has_value());
    }
    auto bad=*terms;bad["actor_kinds"][1]="private_foreign";
    LOGOS_ASSERT_FALSE(parseOwnedPrivateTerms(bad).has_value());
    bad=*terms;bad["actor_kinds"][0]="private_owned";
    LOGOS_ASSERT_FALSE(parseOwnedPrivateTerms(bad).has_value());
    bad=*terms;bad["payer_kind"]="private";
    LOGOS_ASSERT_FALSE(parseOwnedPrivateTerms(bad).has_value());
    bad=*terms;bad["actors"].push_back(std::string(64,'9'));
    LOGOS_ASSERT_FALSE(parseOwnedPrivateTerms(bad).has_value());
    bad=*terms;bad["actors"][2]=std::string(64,'9');
    LOGOS_ASSERT_FALSE(parseOwnedPrivateTerms(bad).has_value());
    bad=*terms;bad["root_mention"]=1;
    LOGOS_ASSERT_FALSE(parseOwnedPrivateTerms(bad).has_value());
    auto invalid=i;invalid.payer=std::string(64,'9');
    LOGOS_ASSERT_FALSE(digest(invalid).has_value());
    invalid=i;invalid.recipient=i.root.identity.signer;
    LOGOS_ASSERT_FALSE(digest(invalid).has_value());
    invalid=i;invalid.amount_le16=std::string(32,'0');
    LOGOS_ASSERT_FALSE(digest(invalid).has_value());
    invalid=i;invalid.root.identity.zone=std::string(64,'2');
    LOGOS_ASSERT_FALSE(digest(invalid).has_value());
    invalid=i;invalid.root.identity.idl_sha256=std::string(64,'2');
    LOGOS_ASSERT_FALSE(digest(invalid).has_value());
    invalid=i;invalid.root.identity.caller_key="app:foreign";
    LOGOS_ASSERT_FALSE(digest(invalid).has_value());
    invalid=i;invalid.root.gas_limit=field::kPrivateVerifyGas-1;
    LOGOS_ASSERT_FALSE(digest(invalid).has_value());
}

LOGOS_TEST(owned_private_token_fresh_quote_requires_exact_review_and_complete_evidence)
{
    using namespace field::token_review;
    const auto i=ownedPrivateTokenReview();
    const auto h=digest(i);
    LOGOS_ASSERT_TRUE(h.has_value());
    auto fresh=i; fresh.root.height=11;
    fresh.root.reserve_at_head="5300000";
    auto q=ownedPrivateFresh(fresh);
    LOGOS_ASSERT_TRUE(refusal(i,*h,fresh,q,false,true,true)==nullptr);
    LOGOS_ASSERT_TRUE(refusal(i,*h,fresh,q,true,true,true)!=nullptr);
    LOGOS_ASSERT_TRUE(refusal(i,*h,fresh,q,false,false,true)!=nullptr);
    LOGOS_ASSERT_TRUE(refusal(i,*h,fresh,q,false,true,false)!=nullptr);
    for (auto flag:{&OwnedPrivateFreshQuote::public_software_source_owned,
                    &OwnedPrivateFreshQuote::private_recipient_owned,
                    &OwnedPrivateFreshQuote::private_recipient_synced,
                    &OwnedPrivateFreshQuote::exact_public_and_private_actor_states_verified,
                    &OwnedPrivateFreshQuote::pinned_catalog_verified,
                    &OwnedPrivateFreshQuote::unsigned_public_fee_quote_verified}) {
        auto bad=q;bad.*flag=false;
        LOGOS_ASSERT_TRUE(refusal(i,*h,fresh,bad,false,true,true)!=nullptr);
    }
    for (auto field:{&OwnedPrivateIntent::recipient_state_hash,
                     &OwnedPrivateIntent::definition_state_hash,
                     &OwnedPrivateIntent::header_sha256,&OwnedPrivateIntent::catalog_sha256}) {
        auto changed=fresh;changed.*field=std::string(64,'9');
        LOGOS_ASSERT_TRUE(refusal(i,*h,changed,q,false,true,true)!=nullptr);
    }
    auto changed=fresh;changed.recipient_nonce="1";
    LOGOS_ASSERT_TRUE(refusal(i,*h,changed,q,false,true,true)!=nullptr);
    changed=fresh;changed.root.identity.nonce="2";
    auto badq=q;badq.quote.identity=changed.root.identity;
    LOGOS_ASSERT_TRUE(refusal(i,*h,changed,badq,false,true,true)!=nullptr);
    changed=fresh;changed.root.gas_limit++;
    LOGOS_ASSERT_TRUE(refusal(i,*h,changed,q,false,true,true)!=nullptr);
    changed=fresh;changed.root.approved_maximum="5304569";
    LOGOS_ASSERT_TRUE(refusal(i,*h,changed,q,false,true,true)!=nullptr);
    changed=fresh;changed.root.height=9;badq=ownedPrivateFresh(changed);
    LOGOS_ASSERT_TRUE(refusal(i,*h,changed,badq,false,true,true)!=nullptr);
    badq=q;badq.quote.balance="5304567";
    LOGOS_ASSERT_TRUE(refusal(i,*h,fresh,badq,false,true,true)!=nullptr);
    badq=q;badq.quote.reserve_at_head="5304569";
    LOGOS_ASSERT_TRUE(refusal(i,*h,fresh,badq,false,true,true)!=nullptr);
}

LOGOS_TEST(owned_private_token_and_public_token_share_nonce_reservation)
{
    using namespace field::token_review;
    const auto i=ownedPrivateTokenReview();
    const auto h=digest(i);
    const auto q=ownedPrivateFresh(i);
    Intent public_i;
    public_i.root=i.root;public_i.kind="token_transfer";
    public_i.definition=i.definition;public_i.counterparty=i.recipient;
    public_i.amount_le16=i.amount_le16;public_i.counterparty_state_hash=i.recipient_state_hash;
    public_i.header_sha256=i.header_sha256;
    public_i.definition_state_hash=i.definition_state_hash;
    public_i.trust={kRegisteredImmutable,std::string(64,'a'),i.header_sha256,std::string(field::kTokenDeployment.user_elf_sha256)};
    const auto public_h=digest(public_i);
    LOGOS_ASSERT_TRUE(h && public_h && *h!=*public_h);
    LOGOS_ASSERT_TRUE(parseTerms(*canonicalTerms(public_i)).has_value());
    LOGOS_ASSERT_FALSE(parseOwnedPrivateTerms(*canonicalTerms(public_i)).has_value());
    LOGOS_ASSERT_TRUE(attemptName(i)==attemptName(public_i));
    const auto& root=i.root.identity;
    const auto nonce_key=nlohmann::json{{"wallet",root.wallet_scope_hash},
        {"zone",root.zone},{"signer",root.signer},{"nonce",root.nonce}};
    std::string old_domain="Field/token-public-attempt/v1";old_domain.push_back('\0');
    LOGOS_ASSERT_TRUE(*attemptName(public_i)==field::sha256Hex(old_domain+nonce_key.dump())+".json");
    for (bool private_first:{false,true}) {
        const auto path=std::filesystem::canonical(std::filesystem::temp_directory_path()) /
            ("field-token-cross-route-"+std::to_string(getpid())+"-"+std::to_string(private_first));
        LOGOS_ASSERT_TRUE(std::filesystem::create_directory(path));
        LOGOS_ASSERT_TRUE(chmod(path.c_str(),0700)==0);
        LOGOS_ASSERT_TRUE(tokenNonceAvailable(path,i.root.identity));
        if (private_first) {
            LOGOS_ASSERT_TRUE(recordAttempt(path,i,*h,i,q,true,true));
            LOGOS_ASSERT_FALSE(recordAttempt(path,public_i,*public_h,public_i,q.quote,true,true));
            LOGOS_ASSERT_FALSE(recordSubmissionHash(path,public_i,std::string(64,'a')));
            LOGOS_ASSERT_TRUE(recordSubmissionHash(path,i,std::string(64,'a')));
            LOGOS_ASSERT_TRUE(recoveredHash(path,i)==std::string(64,'a'));
            LOGOS_ASSERT_FALSE(recoveredHash(path,public_i).has_value());
        } else {
            LOGOS_ASSERT_TRUE(recordAttempt(path,public_i,*public_h,public_i,q.quote,true,true));
            LOGOS_ASSERT_FALSE(recordAttempt(path,i,*h,i,q,true,true));
            LOGOS_ASSERT_FALSE(recordSubmissionHash(path,i,std::string(64,'a')));
            LOGOS_ASSERT_TRUE(recordSubmissionHash(path,public_i,std::string(64,'a')));
            LOGOS_ASSERT_TRUE(recoveredHash(path,public_i)==std::string(64,'a'));
            LOGOS_ASSERT_FALSE(recoveredHash(path,i).has_value());
        }
        LOGOS_ASSERT_FALSE(tokenNonceAvailable(path,i.root.identity));
        LOGOS_ASSERT_FALSE(tokenNonceAvailable(path,public_i.root.identity));
        LOGOS_ASSERT_EQ(std::filesystem::remove_all(path),std::uintmax_t(4));
    }
}

LOGOS_TEST(owned_private_token_receipt_matches_approved_fee_and_exact_wire)
{
    using namespace field::token_review;
    const auto i=ownedPrivateTokenReview();
    const auto hash=std::string(64,'a');
    const nlohmann::json receipt={{"ok",true},{"format",field::kReceiptFormat},
        {"status","found"},{"hash",hash},{"zone",i.root.identity.zone},
        {"endpoint","https://testnet.lez.logos.co"},{"success",true},{"block","11"},
        {"gas_exec","423751"},{"gas_stor","235823"},{"fee_base","5276592"},
        {"tip","0"},{"refund","27976"},{"charged","5276592"}};
    LOGOS_ASSERT_TRUE(ownedPrivateReceiptWithinReview(i,hash,receipt));
    LOGOS_ASSERT_TRUE(ownedPrivateReceiptApplied(i,hash,receipt));
    auto reverted=receipt;reverted["success"]=false;
    LOGOS_ASSERT_TRUE(ownedPrivateReceiptWithinReview(i,hash,reverted));
    LOGOS_ASSERT_FALSE(ownedPrivateReceiptApplied(i,hash,reverted));
    for (const auto& [key,value]:std::vector<std::pair<std::string,std::string>>{
        {"hash",std::string(64,'b')},{"zone",std::string(64,'b')},
        {"gas_exec","427249"},{"gas_exec","0"},{"gas_stor","235822"},
        {"refund","27977"},{"tip","1"},{"charged","5304569"},
        {"endpoint","https://other.invalid"}}) {
        auto bad=receipt;bad[key]=value;
        LOGOS_ASSERT_FALSE(ownedPrivateReceiptWithinReview(i,hash,bad));
    }
}

#include "owned_private_token_session_contract.h"

LOGOS_TEST(owned_private_token_fee_quote_includes_verify_gas_and_pins_user_maximum)
{
    using namespace field;
    using namespace field::token_review;
    auto i=ownedPrivateTokenReview();
    FeeReview fee;
    fee.fee.kind=FeeKind::Public;fee.fee.payer=*detail::base58AccountId(i.payer);
    fee.fee.tip="0";fee.fee.gas_limit="427248";fee.fee.max_fee="2000000";
    fee.report.fee_state_height="10";fee.report.wire_bytes="235823";fee.report.cycles="14000";
    fee.report.base_fee_exec="2";fee.report.base_fee_stor="3";
    fee.report.next_base_fee_exec_ceiling="3";fee.report.next_base_fee_stor_ceiling="4";
    fee.report.reserve_at_head="1561965";fee.report.fee_at_head="1554997";
    LOGOS_ASSERT_TRUE(applyOwnedPrivateFeeQuote(i,fee,"1718162",10));
    LOGOS_ASSERT_EQ(i.root.approved_maximum,std::string("1718162"));
    LOGOS_ASSERT_EQ(i.root.gas_limit,uint64_t(427248));
    LOGOS_ASSERT_FALSE(applyOwnedPrivateFeeQuote(i,fee,"1718161",10));
    const auto approved=i;
    fee.fee.max_fee=approved.root.approved_maximum;
    fee.report.fee_state_height="11";
    LOGOS_ASSERT_TRUE(applyOwnedPrivateFeeQuote(i,fee,"1718162",0,&approved));
    LOGOS_ASSERT_EQ(i.root.approved_maximum,approved.root.approved_maximum);
    auto bad=fee;bad.fee.max_fee="1718163";
    LOGOS_ASSERT_FALSE(applyOwnedPrivateFeeQuote(i,bad,"6000000",0,&approved));
    bad=fee;bad.fee.gas_limit="427249";
    LOGOS_ASSERT_FALSE(applyOwnedPrivateFeeQuote(i,bad,"6000000",0,&approved));
    bad=fee;bad.report.fee_state_height="9";
    LOGOS_ASSERT_FALSE(applyOwnedPrivateFeeQuote(i,bad,"6000000",0,&approved));
    bad=fee;bad.report.cycles="17485"; // exceeds reviewed action-gas allowance
    LOGOS_ASSERT_FALSE(applyOwnedPrivateFeeQuote(i,bad,"6000000",0,&approved));
    bad=fee;bad.report.fee_at_head="735469"; // omits verification increment
    LOGOS_ASSERT_FALSE(applyOwnedPrivateFeeQuote(i,bad,"6000000",0,&approved));
    bad=fee;bad.report.reserve_at_head="1561966";
    LOGOS_ASSERT_FALSE(applyOwnedPrivateFeeQuote(i,bad,"6000000",0,&approved));
    bad=fee;bad.fee.payer="wrong-payer";
    LOGOS_ASSERT_FALSE(applyOwnedPrivateFeeQuote(i,bad,"6000000",0,&approved));
    bad=fee;bad.fee.kind=FeeKind::Private;
    LOGOS_ASSERT_FALSE(applyOwnedPrivateFeeQuote(i,bad,"6000000",0,&approved));
}

LOGOS_TEST(owned_private_token_session_dispatch_requires_dedicated_trusted_approval)
{
    const std::string session=
#include "fw_session_source.inc"
        ;
    const auto module_body=[](const std::string& method){
        const auto start=kModuleSource.find("std::string FieldWalletModule::"+method+"(");
        LOGOS_ASSERT_TRUE(start!=std::string::npos);
        return kModuleSource.substr(start,kModuleSource.find("\n}\n",start)-start);
    };
    const auto review=module_body("approval_review_owned_private_token_call");
    const auto execute=module_body("approval_execute_owned_private_token_call");
    const auto propose=module_body("provider_propose_program_call");
    LOGOS_ASSERT_TRUE(review.find("isTrustedApprovalCaller")<review.find(".quoteOwnedPrivateToken("));
    LOGOS_ASSERT_TRUE(review.find("beginOwnedPrivatePreview")!=std::string::npos);
    LOGOS_ASSERT_TRUE(execute.find("isTrustedApprovalCaller")<execute.find(".submitOwnedPrivateToken("));
    LOGOS_ASSERT_TRUE(execute.find("beginOwnedPrivateExecution")!=std::string::npos);
    LOGOS_ASSERT_TRUE(execute.find("configuredSubmissionRefusal")!=std::string::npos);
    LOGOS_ASSERT_TRUE(propose.find("Capability::PublicProgramPropose")!=std::string::npos);
    LOGOS_ASSERT_TRUE(propose.find("authorizedOwnedPrivateTokenProposal")!=std::string::npos);
    LOGOS_ASSERT_TRUE(propose.find(".quoteOwnedPrivateToken(")==std::string::npos);
    LOGOS_ASSERT_TRUE(propose.find(".submitOwnedPrivateToken(")==std::string::npos);
    const auto invoke_start=session.find("TransferReply invokeOwnedPrivateLocked(");
    const auto invoke_end=session.find("OwnedPrivatePrepared ownedPrivateQuoteLocked(",invoke_start);
    LOGOS_ASSERT_TRUE(invoke_start!=std::string::npos&&invoke_end!=std::string::npos);
    const auto invoke=session.substr(invoke_start,invoke_end-invoke_start);
    LOGOS_ASSERT_TRUE(invoke.find("mentions[0].authorizes=true")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("mentions[1].identity.kind=private_dest?FfiAccountIdentityKind_PrivateOwned:FfiAccountIdentityKind_PublicNoSign")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("if(private_source){mentions[0].identity.kind=FfiAccountIdentityKind_PrivateOwned")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("if(!private_source)mentions[2].identity=mentions[0].identity")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("rust::mentions(mentions,private_source?2:3,actor_rows)")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("mentions[1].authorizes=false")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("mentions[2].authorizes=false")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("params.payer_is_public=!private_source")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("if(private_source){\n            if(!maximum.empty())return ownedPrivateFailure")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("std::memcpy(disclosed.image,image.data,32)")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("disclosed.bytes=prepared.catalog_binary.data()")!=std::string::npos);
    LOGOS_ASSERT_TRUE(session.find("sameOwnedPrivateObservation")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("params.gas_limit=gas-kPrivateVerifyGas")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("field_session_generic_private")!=std::string::npos);
    LOGOS_ASSERT_TRUE(invoke.find("!barrier||!barrier()")<invoke.find("field_session_generic_private"));
    LOGOS_ASSERT_TRUE(invoke.find("ownedPrivateTokenResultToJson")!=std::string::npos);
    LOGOS_ASSERT_TRUE(session.find("consume_approval()&&\n                token_review::recordAttempt")!=std::string::npos);
}

LOGOS_TEST(token_mutable_trust_exact_testnet_absence_only)
{
    using namespace field;
    using namespace field::token_review;
    ProgramRegistryLookup lookup;
    lookup.status="not_registered";
    lookup.live_image=std::string(kTokenDeployment.image);
    lookup.immutable=false;
    lookup.target_header_hex="00"+std::string(kTokenDeployment.image)+std::string(kTokenSegments.front())+"00";
    lookup.registry_header_hex="00"+std::string(kLezProgramRegistryTestnet.image)+std::string(64,'a')+"00";
    const auto trust=tokenTrustFromLookup(kTokenDeployment.zone,kTokenDeployment.program,lookup);
    LOGOS_ASSERT_TRUE(trust && trust->category==kMutableTestnet);
    LOGOS_ASSERT_FALSE(tokenTrustFromLookup(std::string(64,'b'),kTokenDeployment.program,lookup).has_value());
    LOGOS_ASSERT_FALSE(tokenTrustFromLookup(kTokenDeployment.zone,std::string(64,'b'),lookup).has_value());
    auto changed=lookup;changed.status="unavailable";
    LOGOS_ASSERT_FALSE(tokenTrustFromLookup(kTokenDeployment.zone,kTokenDeployment.program,changed).has_value());
    changed=lookup;changed.status="stale";
    LOGOS_ASSERT_FALSE(tokenTrustFromLookup(kTokenDeployment.zone,kTokenDeployment.program,changed).has_value());
    changed=lookup;changed.registry_entry_hex="01";
    LOGOS_ASSERT_FALSE(tokenTrustFromLookup(kTokenDeployment.zone,kTokenDeployment.program,changed).has_value());
    auto registered=lookup;
    const std::string alternateProgram(64,'c');
    registered.immutable=true;
    registered.status="fresh";
    registered.target_header_hex="00"+std::string(kTokenDeployment.image)+std::string(64,'d')+"01";
    registered.registry_entry_hex="01"; // synthetic already-decoded lookup, not a wire entry.
    registered.entry=RegistryEntry{};
    registered.entry->kind=field::registry_detail::kKindDeployer;
    registered.entry->program=alternateProgram;
    registered.entry->image_id=std::string(kTokenDeployment.image);
    registered.entry->idl=referenceIdlRef();
    const auto strict=tokenTrustFromLookup(kTokenDeployment.zone,alternateProgram,registered);
    LOGOS_ASSERT_TRUE(strict && strict->category==kRegisteredImmutable);
    registered.entry->idl.sha256=std::string(64,'a');
    LOGOS_ASSERT_FALSE(tokenTrustFromLookup(kTokenDeployment.zone,alternateProgram,registered).has_value());
    changed=lookup;changed.target_header_hex.replace(2,64,std::string(64,'b'));
    LOGOS_ASSERT_FALSE(tokenTrustFromLookup(kTokenDeployment.zone,kTokenDeployment.program,changed).has_value());
}

LOGOS_TEST(owned_private_mutable_review_requires_exact_snapshot_and_acknowledgment)
{
    using namespace field::token_review;
    auto i=ownedPrivateTokenReview();
    i.header_sha256=ownedPrivatePinnedHeaderHash(false);
    i.trust={kMutableTestnet,std::string(64,'a'),i.header_sha256,std::string(field::kTokenDeployment.user_elf_sha256)};
    auto h=digest(i);
    LOGOS_ASSERT_TRUE(h.has_value());
    LOGOS_ASSERT_TRUE(parseOwnedPrivateTerms(*canonicalTerms(i)).has_value());
    LOGOS_ASSERT_FALSE(executionDigest(i,*h).has_value());
    LOGOS_ASSERT_TRUE(executionDigest(i,std::string(kMutableAcknowledgmentPrefix)+*h)==h);
    auto q=ownedPrivateFresh(i);
    LOGOS_ASSERT_TRUE(refusal(i,*h,i,q,false,true,true)!=nullptr);
    LOGOS_ASSERT_TRUE(refusal(i,*h,i,q,false,true,true,true)==nullptr);
    auto changed=i;changed.trust.registry_snapshot_sha256=std::string(64,'b');
    LOGOS_ASSERT_TRUE(refusal(i,*h,changed,q,false,true,true,true)!=nullptr);
    changed=i;changed.header_sha256=ownedPrivatePinnedHeaderHash();
    LOGOS_ASSERT_FALSE(digest(changed).has_value());
}

LOGOS_TEST(token_attempt_journal_malformed_records_fail_closed_without_blocking)
{
    using namespace field::token_review;
    const auto root=std::filesystem::canonical(std::filesystem::temp_directory_path())/
        ("field-token-malformed-journal-"+std::to_string(getpid()));
    LOGOS_ASSERT_TRUE(std::filesystem::create_directory(root));
    LOGOS_ASSERT_TRUE(chmod(root.c_str(),0700)==0);
    const auto i=ownedPrivateTokenReview();
    const auto d=digest(i);const auto n=attemptName(i);
    LOGOS_ASSERT_TRUE(d&&n);
    const auto q=ownedPrivateFresh(i);
    const std::string hash(64,'a');
    for(const auto* kind:{"fifo-marker","fifo-hint","orphan-hint","oversized-marker","oversized-hint","trailing-marker","trailing-hint"}){
        const auto dir=root/kind;
        LOGOS_ASSERT_TRUE(std::filesystem::create_directory(dir));
        LOGOS_ASSERT_TRUE(chmod(dir.c_str(),0700)==0);
        const auto attempts=dir/kAttemptDir;
        LOGOS_ASSERT_TRUE(std::filesystem::create_directory(attempts));
        LOGOS_ASSERT_TRUE(chmod(attempts.c_str(),0700)==0);
        const auto marker=attempts/(*n);
        const auto hint=attempts/(*n+".tx");
        const auto fixture=std::string(kind);
        if(fixture=="fifo-marker"){
            LOGOS_ASSERT_TRUE(mkfifo(marker.c_str(),0600)==0);
        } else if(fixture=="orphan-hint"){
            LOGOS_ASSERT_TRUE(mkfifo(hint.c_str(),0600)==0);
        } else {
            LOGOS_ASSERT_TRUE(recordAttempt(dir,i,*d,i,q,true,true));
            if(fixture!="fifo-hint")LOGOS_ASSERT_TRUE(recordSubmissionHash(dir,i,hash));
            if(fixture=="fifo-hint") {
                LOGOS_ASSERT_TRUE(mkfifo(hint.c_str(),0600)==0);
            } else {
                const auto target=fixture.ends_with("marker")?marker:hint;
                if(fixture.starts_with("oversized"))
                    std::ofstream(target,std::ios::trunc)<<std::string(kTokenAttemptRecordLimit+1,'x');
                else
                    std::ofstream(target,std::ios::app)<<" ";
                LOGOS_ASSERT_TRUE(chmod(target.c_str(),0600)==0);
            }
        }
        LOGOS_ASSERT_FALSE(tokenNonceAvailable(dir,i.root.identity));
        LOGOS_ASSERT_FALSE(recordAttempt(dir,i,*d,i,q,true,true));
        LOGOS_ASSERT_FALSE(recordSubmissionHash(dir,i,hash));
        LOGOS_ASSERT_FALSE(recoveredHash(dir,i).has_value());
        // A malformed marker, including a FIFO, was never deleted or repaired.
        LOGOS_ASSERT_TRUE(std::filesystem::exists(marker)||std::filesystem::exists(hint));
    }
    const auto too_big=tokenRecordBytes({{"data",std::string(kTokenAttemptRecordLimit,'x')}});
    LOGOS_ASSERT_FALSE(too_big.has_value());
    std::filesystem::remove_all(root); // test-owned disposable fixture only
}


LOGOS_TEST(tracked_token_batch_is_bounded_readonly_and_rechecks_head)
{
    const auto body=functionBody("std::string FieldWalletModule::wallet_discover_tokens(");
    for(const char* required:{"isTrustedApprovalCaller(logos::currentCaller())",
        "ExclusiveOperation exclusive(transaction_state_)", "definitions.size()>8",
        "isLowerHexString", "discoverTokenImpl(account_id,definition,nullptr,false,evidence,evidence?&public_owner:nullptr)",
        "display_program_cache_.finish", "results=read(nullptr)",
        "results.size()!=definitions.size()"})
        LOGOS_ASSERT_TRUE(body.find(required)!=std::string::npos);
    for(const char* forbidden:{"beginExecution","send_generic_public_transaction",
        "markSucceeded","transaction_state_.create"})
        LOGOS_ASSERT_TRUE(body.find(forbidden)==std::string::npos);
}

LOGOS_TEST(display_batch_public_samples_are_ephemeral_and_detect_external_reads)
{
    using Cache=field::DisplayProgramEvidenceCache;
    Cache cache;
    const Cache::Anchor before{"scope",std::string(64,'a'),std::string(64,'b'),20};
    cache.begin(before);
    cache.primeBatch({{"definition","current data"},{"segment","program evidence"}});
    LOGOS_ASSERT_TRUE(cache.batchSelfContained());
    LOGOS_ASSERT_EQ(cache.batchPublic("definition").value_or(""),"current data");
    int fetched=0;
    const auto fetch=[&](const std::string&)->std::optional<std::string>{++fetched;return "new evidence";};
    LOGOS_ASSERT_EQ(cache.read("segment",fetch).value_or(""),"program evidence");
    LOGOS_ASSERT_EQ(fetched,0);
    LOGOS_ASSERT_TRUE(cache.batchSelfContained());
    LOGOS_ASSERT_EQ(cache.read("other",fetch).value_or(""),"new evidence");
    LOGOS_ASSERT_EQ(fetched,1);
    LOGOS_ASSERT_FALSE(cache.batchSelfContained());
    auto changed=before;changed.height++;
    LOGOS_ASSERT_FALSE(cache.finish(changed));
    cache.begin(changed);
    LOGOS_ASSERT_FALSE(cache.batchPublic("definition").has_value());
    LOGOS_ASSERT_EQ(cache.read("segment",fetch).value_or(""),"new evidence");
    LOGOS_ASSERT_EQ(fetched,2);
    LOGOS_ASSERT_TRUE(cache.finish(changed));
    cache.begin(changed);
    cache.primeBatch({{"definition","new data"}});
    LOGOS_ASSERT_TRUE(cache.batchPublic("definition").has_value());
    LOGOS_ASSERT_TRUE(cache.finish(changed));
    cache.begin(changed);
    LOGOS_ASSERT_FALSE(cache.batchPublic("definition").has_value());
}

LOGOS_TEST(display_program_cache_reuses_only_same_verified_head_and_refuses_moved_snapshot)
{
    using Cache=field::DisplayProgramEvidenceCache;
    Cache cache;
    const Cache::Anchor a{"scope",std::string(64,'a'),std::string(64,'b'),10};
    int calls=0;
    auto fetch=[&](const std::string& id)->std::optional<std::string>{++calls;return id+" evidence";};
    cache.begin(a);
    LOGOS_ASSERT_TRUE(cache.read("header",fetch).has_value());
    LOGOS_ASSERT_TRUE(cache.read("segment",fetch).has_value());
    LOGOS_ASSERT_TRUE(cache.read("header",fetch).has_value());
    LOGOS_ASSERT_EQ(calls,2);
    LOGOS_ASSERT_TRUE(cache.finish(a));
    cache.begin(a);
    LOGOS_ASSERT_TRUE(cache.read("segment",fetch).has_value());
    LOGOS_ASSERT_EQ(calls,2);
    auto moved=a;moved.hash=std::string(64,'c');
    LOGOS_ASSERT_FALSE(cache.finish(moved));
    cache.begin(moved);
    LOGOS_ASSERT_TRUE(cache.read("segment",fetch).has_value());
    LOGOS_ASSERT_EQ(calls,3);
    LOGOS_ASSERT_TRUE(cache.finish(moved));
    auto other=moved;other.scope="other";
    cache.begin(other);
    LOGOS_ASSERT_TRUE(cache.read("segment",fetch).has_value());
    LOGOS_ASSERT_EQ(calls,4);
    LOGOS_ASSERT_TRUE(cache.finish(other));
    cache.begin(std::nullopt);
    LOGOS_ASSERT_TRUE(cache.read("segment",fetch).has_value());
    LOGOS_ASSERT_TRUE(cache.read("segment",fetch).has_value());
    LOGOS_ASSERT_EQ(calls,6);
    LOGOS_ASSERT_TRUE(cache.finish(std::nullopt));
}
