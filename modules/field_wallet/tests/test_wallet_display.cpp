#include <logos_test.h>

#include "wallet_display.h"

#include <string>

LOGOS_TEST(only_the_default_wallet_is_listed_as_shared)
{
    LOGOS_ASSERT_EQ(std::string(field::savedWalletKind("default")), std::string("shared_default"));
    LOGOS_ASSERT_EQ(std::string(field::savedWalletKind("trip")), std::string("named"));
    LOGOS_ASSERT_EQ(std::string(field::savedWalletKind("Default")), std::string("named"));
    LOGOS_ASSERT_EQ(std::string(field::savedWalletKind("")), std::string("named"));
}

LOGOS_TEST(display_metadata_file_stays_inside_the_instance_folder)
{
    const auto file = field::displayMetadataFileIn("/profile/module_data/field_wallet/abc");
    LOGOS_ASSERT_TRUE(file.has_value());
    LOGOS_ASSERT_EQ(*file, std::string("/profile/module_data/field_wallet/abc/display-metadata.ini"));
    const auto normalised = field::displayMetadataFileIn("/profile/module_data/field_wallet/abc/");
    LOGOS_ASSERT_TRUE(normalised.has_value());
    LOGOS_ASSERT_EQ(*normalised, std::string("/profile/module_data/field_wallet/abc/display-metadata.ini"));
}

LOGOS_TEST(display_metadata_has_no_file_without_a_resolved_folder)
{
    LOGOS_ASSERT_FALSE(field::displayMetadataFileIn("").has_value());
    LOGOS_ASSERT_FALSE(field::displayMetadataFileIn("relative/folder").has_value());
}
