//! CLI-17: version UX panel — current version, available update and
//! install-ready state. Pure view-model; no network calls.

/// Update download/install lifecycle.
#[allow(dead_code)] // All variants used by the egui rendering layer.
#[derive(Clone, Copy, Debug, PartialEq, Eq, Default)]
pub enum UpdateState {
    #[default]
    Idle,
    Checking,
    Downloading,
    ReadyToInstall,
    Installing,
    UpToDate,
    Failed,
}

impl UpdateState {
    pub fn label(self) -> &'static str {
        match self {
            Self::Idle => "Idle",
            Self::Checking => "Checking for updates\u{2026}",
            Self::Downloading => "Downloading\u{2026}",
            Self::ReadyToInstall => "Ready to install",
            Self::Installing => "Installing\u{2026}",
            Self::UpToDate => "Up to date",
            Self::Failed => "Update failed",
        }
    }

    pub fn is_actionable(self) -> bool {
        matches!(self, Self::ReadyToInstall)
    }
}

/// CLI-17 acceptance: version UX shows current version, available update and
/// an actionable install prompt when a newer build exists.
#[derive(Clone, Debug, Default, PartialEq)]
pub struct VersionUxPanel {
    current_version: String,
    current_position: u64,
    available_version: Option<String>,
    available_position: Option<u64>,
    download_progress_percent: u8,
    state: UpdateState,
}

impl VersionUxPanel {
    /// Set the installed version label (e.g. "0.4.1") and its registry position.
    pub fn set_current(&mut self, version: impl Into<String>, position: u64) {
        self.current_version = version.into();
        self.current_position = position;
    }

    pub fn current_version(&self) -> &str {
        &self.current_version
    }

    pub fn current_position(&self) -> u64 {
        self.current_position
    }

    /// Call when the Worker returns a build record from `/client/latest`.
    /// Sets state to Downloading when the available position exceeds current.
    pub fn set_available(&mut self, version: impl Into<String>, position: u64) {
        self.available_version = Some(version.into());
        self.available_position = Some(position);
        if position > self.current_position {
            self.state = UpdateState::Downloading;
        } else {
            self.state = UpdateState::UpToDate;
        }
    }

    pub fn available_version(&self) -> Option<&str> {
        self.available_version.as_deref()
    }

    pub fn update_available(&self) -> bool {
        self.available_position
            .map(|pos| pos > self.current_position)
            .unwrap_or(false)
    }

    /// Update download progress. Automatically transitions to ReadyToInstall
    /// at 100%. Clamps to 0-100.
    pub fn set_download_progress(&mut self, percent: u8) {
        self.download_progress_percent = percent.min(100);
        if self.download_progress_percent == 100 {
            self.state = UpdateState::ReadyToInstall;
        }
    }

    pub fn download_progress_percent(&self) -> u8 {
        self.download_progress_percent
    }

    pub fn set_state(&mut self, state: UpdateState) {
        self.state = state;
    }

    pub fn state(&self) -> UpdateState {
        self.state
    }

    pub fn is_ready_to_install(&self) -> bool {
        self.state == UpdateState::ReadyToInstall
    }

    pub fn set_failed(&mut self) {
        self.state = UpdateState::Failed;
    }

    /// CLI-17 acceptance predicate: current version and position are set.
    pub fn version_ux_shown(&self) -> bool {
        !self.current_version.is_empty() && self.current_position > 0
    }
}
