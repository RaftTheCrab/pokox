//! COM-07: the credits profile panel (spec 18). The client shows the
//! signed-in contributor's role, trust level, accepted changes and badges,
//! and lets them publish anonymously. Anonymity masks the handle and the
//! role wherever the panel renders them; the credit itself — trust level,
//! accepted changes, badges — stays visible, because that is reputation
//! rather than identity.

use egui::Ui;

/// Tabs the shell strip shows; the credits panel owns its slot so the strip
/// and the panel cannot disagree about which index it is.
pub const CREDITS_TABS: [&str; 3] = ["Library", "Store", "Credits"];
pub const CREDITS_TAB: usize = 2;
pub const ANONYMOUS_HANDLE: &str = "Anonymous contributor";

/// One contributor's public credit record, as the portal serves it.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct CreditsProfile {
    pub handle: String,
    pub role: String,
    pub trust: String,
    pub accepted_changes: u32,
    pub badges: Vec<String>,
}

/// Headless state behind the credits panel: the profile plus the anonymous
/// display choice, which belongs to the viewer and survives frames.
pub struct CreditsPanel {
    profile: CreditsProfile,
    anonymous: bool,
}

impl CreditsPanel {
    pub fn new(profile: CreditsProfile) -> Self {
        Self {
            profile,
            anonymous: false,
        }
    }

    pub fn anonymous(&self) -> bool {
        self.anonymous
    }

    pub fn set_anonymous(&mut self, anonymous: bool) {
        self.anonymous = anonymous;
    }

    pub fn toggle_anonymous(&mut self) {
        self.anonymous = !self.anonymous;
    }

    pub fn profile(&self) -> &CreditsProfile {
        &self.profile
    }

    pub fn set_profile(&mut self, profile: CreditsProfile) {
        self.profile = profile;
    }

    /// The handle to render publicly. Anonymous mode never leaks the stored
    /// handle, even when the profile is empty.
    pub fn public_handle(&self) -> &str {
        if self.anonymous {
            ANONYMOUS_HANDLE
        } else {
            &self.profile.handle
        }
    }

    /// The role to render publicly; anonymous mode hides it entirely.
    pub fn public_role(&self) -> Option<&str> {
        if self.anonymous || self.profile.role.is_empty() {
            None
        } else {
            Some(&self.profile.role)
        }
    }

    pub fn badges(&self) -> &[String] {
        &self.profile.badges
    }

    /// Draw the panel. The checkbox is the anonymous toggle: it writes
    /// straight into the state `public_handle`/`public_role` read, so the
    /// masking follows the click within the same frame.
    pub fn show(&mut self, ui: &mut Ui) {
        ui.heading("Credits");
        if self.profile.handle.is_empty() {
            ui.label("No contributor profile loaded.");
        } else {
            ui.label(format!("Contributor: {}", self.public_handle()));
            if let Some(role) = self.public_role() {
                ui.label(format!("Role: {role}"));
            }
            ui.label(format!("Trust: {}", self.profile.trust));
            ui.label(format!(
                "Accepted changes: {}",
                self.profile.accepted_changes
            ));
            if !self.profile.badges.is_empty() {
                ui.label(format!("Badges: {}", self.profile.badges.join(", ")));
            }
        }
        ui.checkbox(&mut self.anonymous, "Publish anonymously");
        if self.anonymous {
            ui.label("Your handle and role are hidden from other players.");
        }
    }
}
