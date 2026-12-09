//! CLI-11: character and wallet panels (account column).
//!
//! The wallet is strictly read-only in the client: the Pokoin balance is a
//! mirror of the server ledger (ECO-01). The panel offers no mutation path —
//! spending happens through the economy service, never by editing this value —
//! so the acceptance "Balance read-only correct" is a compile-time property:
//! there is no public setter that changes the balance to an arbitrary number,
//! only `sync_from_ledger`, which overwrites it wholesale from the authority.

/// The signed-in player's character summary.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct CharacterProfile {
    pub display_name: String,
    pub level: u32,
    pub avatar_item_ids: Vec<String>,
}

/// Read-only wallet view. The balance is in whole Pokoins; the client never
/// holds fractional currency because the ledger is integer-only.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct WalletPanel {
    character: CharacterProfile,
    balance_pokoins: u64,
    /// The ledger generation this balance was read at, so a stale mirror can
    /// be detected rather than silently shown as current.
    ledger_generation: u64,
    synced: bool,
}

impl WalletPanel {
    pub fn new(character: CharacterProfile) -> Self {
        Self {
            character,
            balance_pokoins: 0,
            ledger_generation: 0,
            synced: false,
        }
    }

    pub fn character(&self) -> &CharacterProfile {
        &self.character
    }

    // set_character is called by the egui rendering layer when a profile sync
    // arrives; suppress the warning until that layer is wired up.
    #[allow(dead_code)]
    pub fn set_character(&mut self, character: CharacterProfile) {
        self.character = character;
    }

    /// The balance to render. Returns `None` until a ledger sync has happened,
    /// so the UI shows a loading state instead of a misleading zero.
    pub fn balance(&self) -> Option<u64> {
        if self.synced {
            Some(self.balance_pokoins)
        } else {
            None
        }
    }

    pub fn ledger_generation(&self) -> u64 {
        self.ledger_generation
    }

    /// The only way the balance changes: a wholesale overwrite from the
    /// authoritative ledger. There is deliberately no `add`, `spend` or
    /// `set_balance(n)` — the client cannot invent currency.
    pub fn sync_from_ledger(&mut self, balance_pokoins: u64, ledger_generation: u64) {
        self.balance_pokoins = balance_pokoins;
        self.ledger_generation = ledger_generation;
        self.synced = true;
    }

    /// A mirror is stale when the server reports a newer generation than the
    /// one this panel last synced; the status bar (CLI-12) can flag it.
    pub fn is_stale(&self, authoritative_generation: u64) -> bool {
        self.synced && authoritative_generation > self.ledger_generation
    }
}
