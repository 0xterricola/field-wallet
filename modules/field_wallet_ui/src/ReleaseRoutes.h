#pragma once

// Release route policy for this Field Wallet build (UI and UI backend).
//
// A send route is enabled here only when it has live evidence on the
// validated baseline (signed LEZ Core 0.8.1 in Basecamp): a reviewed request
// executed through Field and was reported included. A present API or a
// passing build is not evidence. Field Core still applies its own gates on
// every call; this policy only narrows what the wallet UI will start.
//
// Read-only features (balances, accounts, token discovery, activity,
// status checks) are not affected. Canceling a pending request never sends
// and stays available for every route.

#include <QJsonDocument>
#include <QJsonObject>
#include <QString>

namespace field_wallet_ui {

// Live on signed 0.8.1: public native send, shielding, deshielding.
inline constexpr bool kReleasePublicNativeSend = true;
inline constexpr bool kReleaseShielding = true;
inline constexpr bool kReleaseDeshielding = true;
// Wallet-owned Testimonial publication. Closed on official lez_core 0.8.1
// (6f12c25): its generic public transaction adapter never sets an account
// mention's authorization, so the signer-gated publication reverts. The
// upstream fix (logos-execution-zone-module c4a403de) is not in the pinned
// release. Review stays read-only.
inline constexpr bool kReleaseWalletTestimonial = false;

// Owned private -> owned private (transfer_private_owned). Enabled: proved
// end to end on official LEZ v0.4.1 / Core 0.8.1 against a disposable local
// sequencer (request reviewed, approved once, included; recipient credited
// after sync, sender debited). Fee review, one explicit approval, sync and
// duplicate/unknown-outcome blocking are unchanged.
inline constexpr bool kReleasePrivateTransfer = true;
// Owned private -> another user's private account by receive keys
// (transfer_private). Closed: LEZ delivers a foreign private credit as a
// pending message, and official lez_core 0.8.1 exposes no call to list or
// receive pending messages (the LEZ FFI has wallet_ffi_list_pending_messages
// and wallet_ffi_receive_pending_message; the Core module does not wrap
// them). A Field recipient could not see or receive the payment. The
// receive-keys export stays closed with it.
inline constexpr bool kReleaseForeignPrivateTransfer = false;
// Token holding initialization and transfers. Closed: both need the
// holder's authorization, which official lez_core 0.8.1 drops (as above),
// and the deployed token program's mutable loader header has not been
// verified live read-only on the target zone.
inline constexpr bool kReleaseTokenInitialization = false;
inline constexpr bool kReleaseTokenTransfer = false;

inline constexpr const char* kRouteDisabledCode = "route_disabled_in_release";

inline QString releaseRoutesJson()
{
    const QJsonObject routes{
        {QStringLiteral("publicNativeSend"), kReleasePublicNativeSend},
        {QStringLiteral("shielding"), kReleaseShielding},
        {QStringLiteral("deshielding"), kReleaseDeshielding},
        {QStringLiteral("privateTransfer"), kReleasePrivateTransfer},
        {QStringLiteral("foreignPrivateTransfer"), kReleaseForeignPrivateTransfer},
        {QStringLiteral("tokenInitialization"), kReleaseTokenInitialization},
        {QStringLiteral("tokenTransfer"), kReleaseTokenTransfer},
        {QStringLiteral("walletTestimonial"), kReleaseWalletTestimonial},
    };
    return QString::fromUtf8(QJsonDocument(routes).toJson(QJsonDocument::Compact));
}

} // namespace field_wallet_ui
