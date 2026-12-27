// SPDX-License-Identifier: MIT OR Apache-2.0
//! Experimental Field-owned session boundary using the unchanged LEZ Rust wallet.
//! This crate is deliberately NOT wired into the runtime until route parity.
//! Source-level compatibility with LEZ 3478211 wallet lifecycle; no upstream FFI
//! handle interpretation, no second wallet handle, no mnemonic or raw-error logging.
mod exact_claim;
mod session;
mod abi;
mod query;
mod query_abi;
mod send;
mod send_abi;
pub mod token_receive;
mod token_receive_abi;
mod token_public_quote;

mod ata_public;
mod ata_abi;
mod ata_private;
mod ata_private_abi;
