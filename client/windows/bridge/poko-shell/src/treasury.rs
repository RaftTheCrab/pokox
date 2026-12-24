//! CLI-16: group treasury read-only mirror from the economy ledger.
//!
//! The group treasury holds Pokoins collected from group activities (server
//! rent splits, event prizes, etc.). The client only mirrors the balance;
//! spending decisions are made by the group council through the economy
//! service, never by editing this value.

/// The treasury panel for one group.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct TreasuryPanel {
    group_name: String,
    balance_pokoins: u64,
    ledger_generation: u64,
    synced: bool,
    /// A log of recent transactions shown below the balance.
    recent: Vec<TreasuryEntry>,
}

/// One entry in the treasury transaction log.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct TreasuryEntry {
    pub tx_id: String,
    /// Signed delta in whole Pokoins: positive = income, negative = spend.
    pub delta_pokoins: i64,
    pub description: String,
}

impl TreasuryEntry {
    pub fn is_displayable(&self) -> bool {
        !self.tx_id.trim().is_empty() && !self.description.trim().is_empty()
    }
}

impl TreasuryPanel {
    pub const MAX_RECENT: usize = 50;

    pub fn new(group_name: impl Into<String>) -> Self {
        Self {
            group_name: group_name.into(),
            ..Self::default()
        }
    }

    #[allow(dead_code)] // Read by egui rendering layer.
    pub fn group_name(&self) -> &str {
        &self.group_name
    }

    /// The balance to render. Returns `None` until a ledger sync has arrived,
    /// so the UI shows a loading placeholder instead of a misleading zero.
    pub fn balance(&self) -> Option<u64> {
        if self.synced { Some(self.balance_pokoins) } else { None }
    }

    #[allow(dead_code)] // Read by egui rendering layer.
    pub fn ledger_generation(&self) -> u64 {
        self.ledger_generation
    }

    /// The only way the balance changes: a wholesale overwrite from the
    /// authoritative ledger. There is deliberately no spend path.
    pub fn sync_from_ledger(&mut self, balance_pokoins: u64, ledger_generation: u64) {
        self.balance_pokoins = balance_pokoins;
        self.ledger_generation = ledger_generation;
        self.synced = true;
    }

    pub fn is_stale(&self, authoritative_generation: u64) -> bool {
        self.synced && authoritative_generation > self.ledger_generation
    }

    /// Prepend a transaction entry to the recent log.
    pub fn push_recent(&mut self, entry: TreasuryEntry) -> bool {
        if !entry.is_displayable() {
            return false;
        }
        self.recent.insert(0, entry);
        self.recent.truncate(Self::MAX_RECENT);
        true
    }

    pub fn recent(&self) -> &[TreasuryEntry] {
        &self.recent
    }

    /// CLI-16 acceptance: a group name is set, a balance has arrived, and
    /// every recent entry is individually displayable.
    pub fn is_displayable(&self) -> bool {
        !self.group_name.trim().is_empty()
            && self.synced
            && self.recent.iter().all(TreasuryEntry::is_displayable)
    }
}
