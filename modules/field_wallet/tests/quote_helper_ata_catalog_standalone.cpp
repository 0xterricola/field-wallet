// SPDX-License-Identifier: MIT OR Apache-2.0
// Exercise the same bounded process wrapper used by the installed Core.
// Usage: <test> <absolute packaged field-unsigned-quote> <pinned ATA ELF>
#include "generic_quote_process.h"
#include <fstream>
#include <iostream>
#include <iterator>
int main(int argc,char** argv) {
    if(argc!=3)return 2;
    std::ifstream input(argv[2],std::ios::binary);
    const std::string elf((std::istreambuf_iterator<char>(input)),{});
    if(elf.size()!=194760)return 2;
    std::string hex;
    constexpr char digits[]="0123456789abcdef";
    for(unsigned char c:elf){hex+=digits[c>>4];hex+=digits[c&15];}
    constexpr auto format="field-ata-catalog/1";
    constexpr auto image="0506eb887d8a4c2bc137ab322e98b7f5c03f24a0582ea4de62b88fc099004465";
    nlohmann::json request{{"format",format},{"image",image},{"user_elf",hex}};
    auto result=field::generic_approval::runTrustedQuoteHelper(argv[1],"",request,format);
    if(!result||result->value("image",std::string{})!=image||
       !result->contains("binary")||!(*result)["binary"].is_string()||
       (*result)["binary"].get<std::string>().size()<=8192||
       (*result)["binary"].get<std::string>().size()>1024*1024){
        std::cerr<<"FAIL: packaged ATA catalog did not pass bounded process wrapper\n";return 1;
    }
    request["image"]=std::string(64,'0');
    if(field::generic_approval::runTrustedQuoteHelper(argv[1],"",request,format))return 1;
    std::cout<<"PASS: real ATA catalog survives bounded wrapper; wrong image rejected\n";
}
