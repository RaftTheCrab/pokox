//! CLI-14: friend referral link generation and claim tracking.
//!
//! A signed-in player gets exactly one referral link per account. When a new
//! player registers using that link, the claim is recorded server-side;
//! this panel only mirrors the count so the UI can show it.

use std::collections::HashSet;

/// A generated referral link. The token is an opaque handle from the server;
/// the client does not synthesise it.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ReferralLink {
    pub token: String,
    /// Full URL ready to share: `https://poko.gg/join?ref=<token>`.
    pub url: String,
}

impl ReferralLink {
    /// Build the referral URL from a server-issued token.
    pub fn from_token(token: impl Into<String>) -> Option<Self> {
        let token: String = token.into();
        if token.trim().is_empty() {
            return None;
        }
        let url = format!("https://poko.gg/join?ref={token}");
        Some(Self { token, url })
    }

    /// True when the URL is well-formed (starts with the referral base).
    pub fn is_shareable(&self) -> bool {
        self.url.starts_with("https://poko.gg/join?ref=") && !self.token.trim().is_empty()
    }
}

/// Referral panel: holds the player's link and the set of claimed handles.
#[derive(Clone, Debug, Default)]
pub struct ReferralPanel {
    link: Option<ReferralLink>,
    /// Handles of players who registered via this referral.
    claimed_by: HashSet<String>,
}

impl ReferralPanel {
    pub fn link(&self) -> Option<&ReferralLink> {
        self.link.as_ref()
    }

    /// Set the referral link from a server-issued token.
    /// Returns false and leaves the existing link untouched if the token is
    /// blank, so a bad server response cannot clear a valid link.
    pub fn set_token(&mut self, token: impl Into<String>) -> bool {
        match ReferralLink::from_token(token) {
            Some(link) => {
                self.link = Some(link);
                true
            }
            None => false,
        }
    }

    /// Record a successful claim. Duplicate handles are silently ignored since
    /// the server is the authority; a re-broadcast event must not inflate the
    /// count.
    pub fn record_claim(&mut self, handle: impl Into<String>) {
        self.claimed_by.insert(handle.into());
    }

    pub fn claim_count(&self) -> usize {
        self.claimed_by.len()
    }

    pub fn has_claimed(&self, handle: &str) -> bool {
        self.claimed_by.contains(handle)
    }

    /// CLI-14 acceptance: a valid shareable link is set.
    pub fn is_shareable(&self) -> bool {
        self.link.as_ref().map(|link| link.is_shareable()).unwrap_or(false)
    }
}
