//! CLI-17: client update/version UX model.
//!
//! The shell receives version metadata from the Worker `client/latest`
//! endpoint (VER-10). It never constructs a GitHub API request and never
//! treats an incompatible build as installable.

#[derive(Clone, Copy, Debug, Default, PartialEq, Eq)]
pub enum UpdateStage {
    #[default]
    Idle,
    Checking,
    Available,
    Downloading,
    ReadyToInstall,
    Current,
    Failed,
}

#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct VersionUx {
    current_word: String,
    current_position: u64,
    latest_word: String,
    latest_position: u64,
    installer_url: String,
    stage: UpdateStage,
    downloaded_bytes: u64,
    total_bytes: u64,
    error: String,
}

impl VersionUx {
    pub fn new(current_word: impl Into<String>, current_position: u64) -> Self {
        Self {
            current_word: current_word.into(),
            current_position,
            ..Self::default()
        }
    }

    pub fn stage(&self) -> UpdateStage { self.stage }
    pub fn current_word(&self) -> &str { &self.current_word }
    pub fn latest_word(&self) -> &str { &self.latest_word }
    pub fn installer_url(&self) -> Option<&str> {
        if self.installer_url.is_empty() { None } else { Some(&self.installer_url) }
    }
    pub fn error(&self) -> Option<&str> {
        if self.error.is_empty() { None } else { Some(&self.error) }
    }

    pub fn begin_check(&mut self) {
        self.stage = UpdateStage::Checking;
        self.error.clear();
    }

    /// Applies a trusted VER-10 response. Direct HTTPS asset URLs are accepted;
    /// GitHub API URLs are refused because clients must never depend on that API.
    pub fn apply_latest(
        &mut self,
        word: impl Into<String>,
        position: u64,
        installer_url: impl Into<String>,
    ) -> bool {
        let word = word.into();
        let url = installer_url.into();
        if word.trim().is_empty()
            || position == 0
            || url.trim().is_empty()
            || !url.starts_with("https://")
            || url.starts_with("https://api.github.com/")
        {
            self.fail("invalid client/latest response");
            return false;
        }
        self.latest_word = word;
        self.latest_position = position;
        self.installer_url = url;
        self.downloaded_bytes = 0;
        self.total_bytes = 0;
        self.error.clear();
        self.stage = if position > self.current_position {
            UpdateStage::Available
        } else {
            UpdateStage::Current
        };
        true
    }

    pub fn begin_download(&mut self, total_bytes: u64) -> bool {
        if self.stage != UpdateStage::Available || total_bytes == 0 {
            return false;
        }
        self.total_bytes = total_bytes;
        self.downloaded_bytes = 0;
        self.stage = UpdateStage::Downloading;
        true
    }

    pub fn record_progress(&mut self, downloaded_bytes: u64) -> bool {
        if self.stage != UpdateStage::Downloading
            || downloaded_bytes < self.downloaded_bytes
            || downloaded_bytes > self.total_bytes
        {
            return false;
        }
        self.downloaded_bytes = downloaded_bytes;
        if downloaded_bytes == self.total_bytes {
            self.stage = UpdateStage::ReadyToInstall;
        }
        true
    }

    pub fn progress_percent(&self) -> Option<u8> {
        if self.total_bytes == 0 { return None; }
        Some(((self.downloaded_bytes.saturating_mul(100) / self.total_bytes).min(100)) as u8)
    }

    pub fn fail(&mut self, message: impl Into<String>) {
        self.error = message.into();
        self.stage = UpdateStage::Failed;
    }

    /// CLI-17 acceptance: the user can distinguish current, available,
    /// downloading, ready and failed states and see both version words.
    pub fn version_state_is_displayable(&self) -> bool {
        !self.current_word.trim().is_empty()
            && match self.stage {
                UpdateStage::Idle | UpdateStage::Checking => true,
                UpdateStage::Available | UpdateStage::Downloading | UpdateStage::ReadyToInstall => {
                    !self.latest_word.trim().is_empty()
                        && self.latest_position > self.current_position
                        && !self.installer_url.is_empty()
                }
                UpdateStage::Current => !self.latest_word.trim().is_empty(),
                UpdateStage::Failed => !self.error.trim().is_empty(),
            }
    }
}
