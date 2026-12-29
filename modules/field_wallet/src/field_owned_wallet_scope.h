#pragma once

// The adapter owns storage under exactly one Field instance. Legacy Core
// folders must be OFFLINE relocated, never opened in place. This path/layout
// check is not a security boundary against hostile native code at the same UID.
// Session::safeFiles also validates the final pair's owner, mode, regular file
// type and link count immediately before the official C ABI open/create.
#include <filesystem>
#include <string>
#include <sys/stat.h>
#include <unistd.h>

namespace field {

inline bool validManagedWalletName(const std::string& name) {
    if(name.empty()||name.size()>48||name=="default")return false;
    for(unsigned char c:name)
        if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='-'||c=='_'))return false;
    return true;
}

inline bool ownerOnlyCanonicalWalletFolder(const std::filesystem::path& folder) {
    namespace fs=std::filesystem;
    std::error_code ec;
    if(folder.empty()||!folder.is_absolute()||fs::canonical(folder,ec)!=folder||ec)return false;
    struct stat st{};
    return ::lstat(folder.c_str(),&st)==0&&S_ISDIR(st.st_mode)&&st.st_uid==::geteuid()&&!(st.st_mode&0077);
}

inline bool isFieldOwnedWalletPair(const std::filesystem::path& root,
                                  const std::filesystem::path& config,
                                  const std::filesystem::path& storage) {
    namespace fs=std::filesystem;
    if(!ownerOnlyCanonicalWalletFolder(root)||!config.is_absolute()||!storage.is_absolute()||
       config.filename()!="config.json"||storage.filename()!="storage.json"||
       config.parent_path()!=storage.parent_path())return false;
    const auto folder=config.parent_path();
    if(folder==root)return true;
    const auto namedRoot=root/"wallets";
    if(folder.parent_path()!=namedRoot||!validManagedWalletName(folder.filename().string())||
       !ownerOnlyCanonicalWalletFolder(namedRoot)||!ownerOnlyCanonicalWalletFolder(folder))return false;
    // The canonical folder check rejects parent aliases and symlinks. Final
    // file lstat under the session's lock rejects symlink/hardlinked files.
    return config==folder/"config.json"&&storage==folder/"storage.json";
}

} // namespace field
