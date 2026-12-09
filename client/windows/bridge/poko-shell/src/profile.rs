//! CLI-15: player profile card view-model.
//!
//! The profile card displays a public summary of a player: their handle,
//! level, badges earned and join date. It is read-only; edits go through
//! the account settings flow, not this panel.

/// An earned badge or achievement shown on the profile card.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Badge {
    pub id: String,
    pub label: String,
    /// Optional short description shown on hover.
    pub description: String,
}

impl Badge {
    pub fn is_displayable(&self) -> bool {
        !self.id.trim().is_empty() && !self.label.trim().is_empty()
    }
}

/// The player profile card.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct ProfileCard {
    pub handle: String,
    pub level: u32,
    /// ISO-8601 date string from the server, e.g. "2025-03-14".
    pub joined_date: String,
    pub badges: Vec<Badge>,
    /// True when the profile belongs to the currently signed-in player,
    /// which controls whether the edit button is shown.
    pub is_own_profile: bool,
}

impl ProfileCard {
    pub const MAX_BADGES: usize = 20;

    /// Build a profile card from a server payload.
    pub fn from_server(
        handle: impl Into<String>,
        level: u32,
        joined_date: impl Into<String>,
        badges: Vec<Badge>,
        is_own_profile: bool,
    ) -> Option<Self> {
        let handle: String = handle.into();
        if handle.trim().is_empty() {
            return None;
        }
        Some(Self {
            handle,
            level,
            joined_date: joined_date.into(),
            badges: badges.into_iter().take(Self::MAX_BADGES).collect(),
            is_own_profile,
        })
    }

    /// CLI-15 acceptance: the handle is set, the join date is non-empty, and
    /// every badge in the list is displayable.
    pub fn is_displayable(&self) -> bool {
        !self.handle.trim().is_empty()
            && !self.joined_date.is_empty()
            && self.badges.iter().all(Badge::is_displayable)
    }

    /// True when any displayed badge has a matching id.
    pub fn has_badge(&self, id: &str) -> bool {
        self.badges.iter().any(|badge| badge.id == id)
    }
}
