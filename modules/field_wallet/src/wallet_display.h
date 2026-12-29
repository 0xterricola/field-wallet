#pragma once
// Wallet display identity for the Field Wallet UI.
//
// The default wallet is the Field-owned config.json/storage.json pair at
// its adapter wallet root. Named wallets are beneath wallet/wallets/<name>/.
// Keep shared_default as the historical wire discriminator only; it does not
// imply that a second LEZ application owns or may concurrently open the vault.
//
// Display metadata (wallet and account names, the last selected account) is
// kept in one INI file inside this module instance's persistence folder. The
// Logos runtime derives that folder from the active profile, so the metadata
// follows the profile. It never holds keys, wallet storage or configuration.

#include <filesystem>
#include <optional>
#include <string>

namespace field {

inline constexpr const char* kSharedDefaultWalletId = "default";
inline constexpr const char* kSavedWalletKindSharedDefault = "shared_default";
inline constexpr const char* kSavedWalletKindNamed = "named";
inline constexpr const char* kDisplayMetadataFile = "display-metadata.ini";

inline const char* savedWalletKind(const std::string& wallet_id)
{
    return wallet_id == kSharedDefaultWalletId
        ? kSavedWalletKindSharedDefault
        : kSavedWalletKindNamed;
}

// The metadata file for a module instance persistence folder; nothing when
// the folder is unknown or not an absolute path.
inline std::optional<std::string> displayMetadataFileIn(
    const std::string& persistence_dir)
{
    if (persistence_dir.empty())
        return std::nullopt;
    const std::filesystem::path dir(persistence_dir);
    if (!dir.is_absolute())
        return std::nullopt;
    return (dir.lexically_normal() / kDisplayMetadataFile).string();
}

} // namespace field
