// SPDX-License-Identifier: MIT OR Apache-2.0
// Field Wallet LP-0021 testimonial wire format v2 (standard Borsh message fields). No wallet or network dependencies.
pub const SUBMISSION_ID: [u8; 32] = [
    0xf0, 0xb5, 0x2a, 0x48, 0x8c, 0xa9, 0x29, 0xb0, 0xf4, 0xaf, 0x04, 0xf2, 0x9b, 0xa8,
    0x7b, 0xa2, 0xee, 0xa4, 0xe4, 0x39, 0x0a, 0x2d, 0x3d, 0x88, 0x52, 0xf2, 0x00, 0x08,
    0xdf, 0xd8, 0xc0, 0xfc,
];
pub const MAX_TEXT: usize = 512;
pub const MAX_USERNAME: usize = 64;
pub const WINDOW_MS: u64 = 3_600_000;

#[derive(Debug, PartialEq, Eq)]
pub enum Error {
    Unauthorized,
    NotRoot,
    AlreadyPublished,
    Malformed,
    WrongSubmission,
    InvalidText,
    InvalidTimestamp,
}

fn take<'a>(bytes: &mut &'a [u8], n: usize) -> Result<&'a [u8], Error> {
    let head = bytes.get(..n).ok_or(Error::Malformed)?;
    *bytes = &bytes[n..];
    Ok(head)
}
fn decode_text<'a>(bytes: &mut &'a [u8], max: usize) -> Result<&'a str, Error> {
    let n = u32::from_le_bytes(take(bytes, 4)?.try_into().unwrap()) as usize;
    if n == 0 || n > max { return Err(Error::InvalidText); }
    let value = std::str::from_utf8(take(bytes, n)?).map_err(|_| Error::InvalidText)?;
    if value.trim().is_empty() || value.chars().any(|c| c.is_control() || matches!(c, '\u{202a}'..='\u{202e}' | '\u{2066}'..='\u{2069}')) {
        return Err(Error::InvalidText);
    }
    Ok(value)
}

#[derive(Debug, PartialEq, Eq)]
pub struct Record<'a> {
    pub timestamp_ms: u64,
    pub expires_ms: u64,
    pub text: &'a str,
    pub username: Option<&'a str>,
}

pub fn decode(mut bytes: &[u8]) -> Result<Record<'_>, Error> {
    if take(&mut bytes, 1)? != [2] { return Err(Error::Malformed); }
    if take(&mut bytes, 32)? != SUBMISSION_ID { return Err(Error::WrongSubmission); }
    let timestamp_ms = u64::from_le_bytes(take(&mut bytes, 8)?.try_into().unwrap());
    let expires_ms = timestamp_ms.checked_add(WINDOW_MS).ok_or(Error::InvalidTimestamp)?;
    if timestamp_ms == 0 { return Err(Error::InvalidTimestamp); }
    let text = decode_text(&mut bytes, MAX_TEXT)?;
    let username = match take(&mut bytes, 1)?[0] {
        0 => None,
        1 => Some(decode_text(&mut bytes, MAX_USERNAME)?),
        _ => return Err(Error::Malformed),
    };
    if !bytes.is_empty() { return Err(Error::Malformed); }
    Ok(Record { timestamp_ms, expires_ms, text, username })
}

pub fn validate_publish<'a>(authorized: bool, root: bool, pre_state: &[u8], message: &'a [u8]) -> Result<Record<'a>, Error> {
    if !authorized { return Err(Error::Unauthorized); }
    if !root { return Err(Error::NotRoot); }
    if !pre_state.is_empty() { return Err(Error::AlreadyPublished); }
    decode(message)
}

#[cfg(test)]
mod tests {
    use super::*;
    fn encode(timestamp: u64, text: &[u8], name: Option<&[u8]>) -> Vec<u8> {
        let mut bytes = vec![2];
        bytes.extend(SUBMISSION_ID);
        bytes.extend(timestamp.to_le_bytes());
        bytes.extend((text.len() as u32).to_le_bytes());
        bytes.extend(text);
        match name {
            None => bytes.push(0),
            Some(name) => { bytes.push(1); bytes.extend((name.len() as u32).to_le_bytes()); bytes.extend(name); }
        }
        bytes
    }
    #[test] fn canonical_and_optional_name() {
        let bytes = encode(100, "I use Field Wallet 🚀".as_bytes(), Some(b"tester"));
        let record = validate_publish(true, true, &[], &bytes).unwrap();
        assert_eq!(record.text, "I use Field Wallet 🚀");
        assert_eq!(record.username, Some("tester"));
        assert_eq!(record.timestamp_ms, 100);
        assert_eq!(record.expires_ms, 100 + WINDOW_MS);
        assert_eq!(decode(&encode(1, b"Field Wallet", None)).unwrap().username, None);
    }
    #[test] fn authorization_and_write_once() {
        let bytes = encode(100, b"Field Wallet", None);
        assert_eq!(validate_publish(false, true, &[], &bytes), Err(Error::Unauthorized));
        assert_eq!(validate_publish(true, false, &[], &bytes), Err(Error::NotRoot));
        assert_eq!(validate_publish(true, true, &bytes, &bytes), Err(Error::AlreadyPublished));
        assert_eq!(validate_publish(true, true, &[0], &bytes), Err(Error::AlreadyPublished));
    }
    #[test] fn all_truncations_and_trailing_bytes() {
        let mut bytes = encode(100, b"Field Wallet", Some(b"tester"));
        for n in 0..bytes.len() { assert!(decode(&bytes[..n]).is_err(), "length {n}"); }
        bytes.push(0);
        assert_eq!(decode(&bytes), Err(Error::Malformed));
    }
    #[test] fn version_id_and_option() {
        let mut bytes = encode(100, b"Field Wallet", None);
        bytes[0] = 1;
        assert_eq!(decode(&bytes), Err(Error::Malformed));
        bytes[0] = 2;
        bytes[1] ^= 1;
        assert_eq!(decode(&bytes), Err(Error::WrongSubmission));
        bytes[1] ^= 1;
        *bytes.last_mut().unwrap() = 2;
        assert_eq!(decode(&bytes), Err(Error::Malformed));
    }
    #[test] fn timestamps() {
        assert_eq!(decode(&encode(0, b"Field Wallet", None)), Err(Error::InvalidTimestamp));
        assert_eq!(decode(&encode(u64::MAX, b"Field Wallet", None)), Err(Error::InvalidTimestamp));
        assert!(decode(&encode(u64::MAX - WINDOW_MS, b"Field Wallet", None)).is_ok());
    }
    #[test] fn text_limits_and_utf8() {
        for bad in [b"".as_slice(), b"  ", b"a\0b", b"\xff", "a\u{202e}b".as_bytes()] {
            assert_eq!(decode(&encode(1, bad, None)), Err(Error::InvalidText));
            assert_eq!(decode(&encode(1, b"ok", Some(bad))), Err(Error::InvalidText));
        }
        assert!(decode(&encode(1, &[b'a'; MAX_TEXT], Some(&[b'b'; MAX_USERNAME]))).is_ok());
        assert_eq!(decode(&encode(1, &[b'a'; MAX_TEXT + 1], None)), Err(Error::InvalidText));
        assert_eq!(decode(&encode(1, b"ok", Some(&[b'a'; MAX_USERNAME + 1]))), Err(Error::InvalidText));
    }
}
