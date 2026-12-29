// SPDX-License-Identifier: MIT OR Apache-2.0
#include "token_foreign_private_proposal.h"
#include <cassert>
int main() {
    using namespace field::token_review;
    const std::string d(64,'a'), amount="01"+std::string(30,'0');
    const std::string link="field-token-receive:v1:"+std::string(1995,'A');
    const auto suffix=d+"/"+amount+"/"+link;
    for(const auto prefix:{kForeignPublicProposal,kForeignPrivateProposal}) {
        const auto valid=std::string(prefix)+suffix;
        auto decoded=parseForeignTokenProposal(valid);
        assert(decoded&&decoded->definition==d&&decoded->amount_le16==amount&&decoded->receive_request==link);
        assert(decoded->route==(prefix==kForeignPrivateProposal?kForeignPrivateSource:kForeignPublicSource));
        assert(!parseForeignTokenProposal(valid+"A"));
        assert(!parseForeignTokenProposal(valid.substr(0,valid.size()-1)+"B"));
        assert(!parseForeignTokenProposal(std::string(prefix)+d+"/"+std::string(32,'0')+"/"+link));
        assert(!parseForeignTokenProposal(std::string(prefix)+d+"/"+std::string(32,'G')+"/"+link));
        assert(!parseForeignTokenProposal(std::string(prefix)+d+"/"+amount+"/"+std::string(2018,'A')));
        assert(!parseForeignTokenProposal(std::string(prefix)+d+"/"+amount+"/"+link+"/extra"));
    }
    assert(!parseForeignTokenProposal("token-v1/"+suffix));
}
