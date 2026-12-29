// Synthetic journal round-trip harness: generate real durable Field requests,
// move via the Python migration core, then verify using the real Field parser
// and duplicate checks. No wallet handle, network, signing, or live data.
#include "transaction_state.h"
#include <filesystem>
#include <iostream>

int main(int argc,char** argv) {
    if(argc!=4)return 2;
    const std::filesystem::path metadata=argv[2];
    const std::string scope=argv[3];
    const std::string sender(64,'a'),receiverA(64,'b'),receiverB(64,'c');
    const std::string amount="e8030000000000000000000000000000";
    const std::string submitted="{\"success\":true,\"tx_hash\":\""+std::string(64,'d')+"\"}";
    field::TransactionState state;state.initialize(metadata);
    if(state.status()!=field::TransactionStateStatus::Ready)return 3;
    auto prepare=[&](const std::string& recipient,std::optional<std::uint64_t>* equivalent=nullptr){
        return state.createWalletPublicTransfer(sender,recipient,amount,field::SigningSource::Software,scope,equivalent);
    };
    if(std::string(argv[1])=="generate") {
        auto a=prepare(receiverA),b=prepare(receiverB);
        if(!a||!b||*a!=1||*b!=2||!state.beginExecution(*a)||!state.markSucceeded(*a,submitted)||
           !state.beginExecution(*b)||!state.markIndeterminate(*b,"unknown response"))return 4;
    } else if(std::string(argv[1])=="verify") {
        auto a=state.find(1),b=state.find(2);
        if(!a||!b||a->wallet_storage_path!=scope||b->wallet_storage_path!=scope||
           a->status!=field::TransactionRequestStatus::Succeeded||b->status!=field::TransactionRequestStatus::Indeterminate||
           a->result!=submitted||b->result!="unknown response")return 5;
        std::optional<std::uint64_t> equivalent;
        if(prepare(receiverA,&equivalent)||equivalent!=1)return 6;
        if(prepare(receiverB,&equivalent)||equivalent!=2)return 7;
        if(state.beginExecution(1)||state.beginExecution(2))return 8;
    } else return 2;
    return 0;
}
