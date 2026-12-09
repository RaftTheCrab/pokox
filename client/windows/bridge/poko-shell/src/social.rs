//! CLI-09: feed, friends and groups panels (social column).
//!
//! Each panel stores its current data payload. The acceptance phrase
//! "Data bound" means all three panels are non-empty and their ids, handles
//! or counts are populated from an injected payload, not hard-coded strings.

/// One activity item in the feed.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FeedItem {
    pub id: String,
    pub handle: String,
    pub body: String,
}

/// One entry in the friends list.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct FriendEntry {
    pub handle: String,
    pub online: bool,
}

/// One group the signed-in user belongs to.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct GroupEntry {
    pub name: String,
    pub member_count: u32,
}

/// Which of the three social sub-tabs is active.
#[allow(dead_code)] // Friends and Groups used by the egui rendering layer.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum SocialTab {
    Feed,
    Friends,
    Groups,
}

impl Default for SocialTab {
    fn default() -> Self {
        SocialTab::Feed
    }
}

/// Top-level social panel: holds all three sub-panels and the active tab.
pub struct SocialPanel {
    pub active_tab: SocialTab,
    pub feed: Vec<FeedItem>,
    pub friends: Vec<FriendEntry>,
    pub groups: Vec<GroupEntry>,
}

impl Default for SocialPanel {
    fn default() -> Self {
        Self {
            active_tab: SocialTab::Feed,
            feed: Vec::new(),
            friends: Vec::new(),
            groups: Vec::new(),
        }
    }
}

impl SocialPanel {
    /// Inject a live payload from the server.
    pub fn bind(
        &mut self,
        feed: Vec<FeedItem>,
        friends: Vec<FriendEntry>,
        groups: Vec<GroupEntry>,
    ) {
        self.feed = feed;
        self.friends = friends;
        self.groups = groups;
    }

    /// CLI-09 acceptance: all three datasets have at least one entry
    /// (not empty-state placeholders; real data from the server payload).
    pub fn is_data_bound(&self) -> bool {
        !self.feed.is_empty() && !self.friends.is_empty() && !self.groups.is_empty()
    }

    pub fn online_friends(&self) -> impl Iterator<Item = &FriendEntry> {
        self.friends.iter().filter(|friend| friend.online)
    }
}
