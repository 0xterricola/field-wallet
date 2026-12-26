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


// Owned private -> owned private (transfer_private_owned). Enabled: proved
// end to end on official LEZ v0.4.1 / Core 0.8.1 against a disposable local
// sequencer (request reviewed, approved once, included; recipient credited
// after sync, sender debited). Fee review, one explicit approval, sync and
// duplicate/unknown-outcome blocking are unchanged.
inline constexpr bool kReleasePrivateTransfer = true;
// The recipient-side capability (inbox and receive-key export) is enabled
// only by an explicit, fresh wallet_status reply from Field Core. No version
// string or sender capability implies the recipient can claim a payment.
// Sending to another user's private account by its public receive keys
// (transfer_shielded from public, transfer_private from owned private).
// Enabled on the sender side: both keys required and checked, reviewed fee,
// one explicit approval, unknown outcomes never resent. The credit is a
// pending message the recipient's wallet must receive (LEZ CLI `wallet
// pending receive`); Field shows it as pending recipient receipt and never as
// confirmed credit. Recipient-side capability is separate from sending.
inline constexpr bool kReleaseForeignPrivateSend = true;
// Deshielding to another user's public account already in the public state
// (transfer_deshielded), with admission checked at preparation, review and
// execution.
inline constexpr bool kReleaseForeignDeshielding = true;
// Token holding initialization and transfers. Closed: both need the
// holder's authorization, which official lez_core 0.8.1 drops (as above),
// and the deployed token program's mutable loader header has not been
// verified live read-only on the target zone.
inline constexpr bool kReleaseTokenInitialization = false;
inline constexpr bool kReleaseTokenTransfer = false;

inline constexpr const char* kRouteDisabledCode = "route_disabled_in_release";

inline QString releaseRoutesJson(bool privateInboxAvailable = false)
{
    const QJsonObject routes{
        {QStringLiteral("publicNativeSend"), kReleasePublicNativeSend},
        {QStringLiteral("shielding"), kReleaseShielding},
        {QStringLiteral("deshielding"), kReleaseDeshielding},
        {QStringLiteral("privateTransfer"), kReleasePrivateTransfer},
        {QStringLiteral("foreignPrivateTransfer"), privateInboxAvailable},
        {QStringLiteral("foreignPrivateSend"), kReleaseForeignPrivateSend},
        {QStringLiteral("foreignDeshielding"), kReleaseForeignDeshielding},
        {QStringLiteral("tokenInitialization"), kReleaseTokenInitialization},
        {QStringLiteral("tokenTransfer"), kReleaseTokenTransfer},
    };
    return QString::fromUtf8(QJsonDocument(routes).toJson(QJsonDocument::Compact));
}

} // namespace field_wallet_ui
