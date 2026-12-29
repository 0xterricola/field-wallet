#include <logos_test.h>
#include "field_owned_wallet_scope.h"
#include <atomic>
#include <filesystem>
#include <unistd.h>

namespace {
namespace fs=std::filesystem;
struct WalletFixture {
    fs::path dir, root, named, legacy;
    WalletFixture(){
        static std::atomic<int> serial{0};
        dir=fs::canonical(fs::temp_directory_path())/("field-owned-scope-"+std::to_string(::getpid())+"-"+std::to_string(serial++));
        fs::remove_all(dir);
        root=dir/"field_wallet"/"instance"/"wallet";
        named=root/"wallets"/"Development";
        legacy=dir/"lez_core"/"instance"/"wallet";
        fs::create_directories(named);fs::create_directories(legacy);
        for(const auto& p:{dir,root,root/"wallets",named,legacy})
            fs::permissions(p,fs::perms::owner_all,fs::perm_options::replace);
    }
    ~WalletFixture(){fs::remove_all(dir);}
    bool pair(const fs::path& folder)const{return field::isFieldOwnedWalletPair(root,folder/"config.json",folder/"storage.json");}
};
}

LOGOS_TEST(field_adapter_only_uses_default_and_named_owned_vaults) {
    WalletFixture f;
    LOGOS_ASSERT_TRUE(f.pair(f.root));
    LOGOS_ASSERT_TRUE(f.pair(f.named));
    LOGOS_ASSERT_FALSE(f.pair(f.legacy));
    LOGOS_ASSERT_FALSE(f.pair(f.dir/"other_field"/"wallet"));
    LOGOS_ASSERT_FALSE(f.pair(f.root/"wallets"));
    LOGOS_ASSERT_FALSE(f.pair(f.root/"wallets"/"default"));
    LOGOS_ASSERT_FALSE(f.pair(f.root/"wallets"/".."));
    LOGOS_ASSERT_FALSE(field::isFieldOwnedWalletPair(f.root,f.named/"config.json",f.legacy/"storage.json"));
    LOGOS_ASSERT_FALSE(field::isFieldOwnedWalletPair(f.root,f.named/"other.json",f.named/"storage.json"));
}

LOGOS_TEST(field_adapter_rejects_symlink_aliases_and_untrusted_wallet_folders) {
    WalletFixture f;
    fs::create_directory_symlink(f.legacy,f.root/"wallets"/"legacy");
    fs::create_directory_symlink(f.named,f.root/"wallets"/"alias");
    LOGOS_ASSERT_FALSE(f.pair(f.root/"wallets"/"legacy"));
    LOGOS_ASSERT_FALSE(f.pair(f.root/"wallets"/"alias"));
    LOGOS_ASSERT_FALSE(f.pair(f.root/"wallets"/"Development"/"."));
    fs::permissions(f.named,fs::perms::group_read,fs::perm_options::add);
    LOGOS_ASSERT_FALSE(f.pair(f.named));
    fs::permissions(f.root,fs::perms::group_write,fs::perm_options::add);
    LOGOS_ASSERT_FALSE(f.pair(f.root));
}
