// SPDX-License-Identifier: MIT OR Apache-2.0
use lee_core::program::{ReceiveInput, Response};
#[path = "../field_testimonial_protocol.rs"]
mod protocol;

lee_core::actor_entrypoint!(raw publish);

fn publish(input: &ReceiveInput) -> Response {
    let record = protocol::validate_publish(
        input.is_authorized(), input.from.is_none(), input.pre_state.as_ref(), &input.message,
    ).expect("invalid testimonial publication");
    // Text and username were validated by the shared parser.
    let _ = (record.text, record.username);
    // The sequencer enforces the validity interval; the actual inclusion timestamp
    // remains the canonical timestamp for adoption evidence.
    Response::set_state(input.message.clone())
        .try_timestamp_window(record.timestamp_ms..record.expires_ms)
        .expect("valid publication interval")
}
