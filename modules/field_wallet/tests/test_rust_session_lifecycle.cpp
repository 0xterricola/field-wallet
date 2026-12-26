// SPDX-License-Identifier: MIT OR Apache-2.0
// Standalone adapter compatibility fixture: synthetic storage and loopback-only config; never real wallet.

#include "official_lez_session.h"
#include <cassert>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <unistd.h>
using namespace field::official_lez;
int main(int argc,char** argv) {
    assert(argc==2);
    auto parent=std::filesystem::canonical(std::filesystem::temp_directory_path());
    auto prefix=(parent/"field-rust-session-abi-XXXXXX").string();
    std::vector<char> tmp(prefix.begin(),prefix.end());tmp.push_back(0);
    auto made=::mkdtemp(tmp.data());assert(made);
    std::filesystem::path root(made);
    auto config=root/"config.json",storage=root/"storage.json";
    std::ifstream in(argv[1]);auto j=nlohmann::json::parse(in);
    j["sequencer"]["sequencer_addr"]="http://127.0.0.1:1";j["sequencer"].erase("basic_auth");j.erase("zone_id");
    std::ofstream(config)<<j.dump();assert(chmod(config.c_str(),0600)==0);
    Session s;
    auto created=s.create(config,storage,"synthetic-fixture-only",false);
    assert(created.ok()&&!created.value.empty());
    std::fill(created.value.begin(),created.value.end(),0);created.value.clear();
    assert(s.isOpen());
    auto pub=s.createAccount(true),priv=s.createAccount(false);assert(pub.ok()&&priv.ok());
    auto accounts=s.listAccounts();assert(accounts.ok()&&accounts.value.size()>=2);
    auto publicKey=s.initialPublicKey(pub.value);assert(publicKey.ok()&&publicKey.value.key_type==FfiKeyType_Schnorr);
    auto privateKeys=s.privateReceiveKeys(priv.value);assert(privateKeys.ok()&&privateKeys.value.npk_hex.size()==64&&privateKeys.value.vpk_hex.size()==2368);
    auto bal=s.balance(priv.value,false);assert(bal.ok()&&marshalling::u128LeToDecimal(bal.value.data)=="0");
    auto state=s.account(priv.value,false);assert(state.ok());
    auto endpoint=s.sequencer();assert(endpoint.ok()&&endpoint.value.find("127.0.0.1:1")!=std::string::npos);
    assert(!s.native(NativeRoute::Public,marshalling::bytes32ToHex(pub.value),marshalling::bytes32ToHex(pub.value),"01"+std::string(30,'0'),"{}",true).attempted);
    assert(s.save()==FfiOperationError_Success);
    field::ExclusiveLock concurrent;assert(!concurrent.acquire(root/field::kWalletLockFile));
    Session duplicate;assert(duplicate.open(config,storage,"synthetic-fixture-only")!=FfiOperationError_Success);
    assert(s.close()==FfiOperationError_Success&&!s.isOpen());
    assert(duplicate.open(config,storage,"incorrect")==FfiOperationError_WrongPassword);
    assert(duplicate.open(config,storage,"synthetic-fixture-only")==FfiOperationError_Success);
    auto recovered=duplicate.privateReceiveKeys(priv.value);
    assert(recovered.ok()&&recovered.value==privateKeys.value);
    assert(duplicate.close()==FfiOperationError_Success);
    assert(concurrent.acquire(root/field::kWalletLockFile));concurrent.release();
    std::filesystem::remove_all(root);
    std::cout<<"PASS C++ Session actual Rust C ABI: create/save/close/reopen, exact receive keys, local balance, lock contention, wrong password and unsigned public signing refusal\n";
}
