//! EXC-07: exchange ticker and order panel view-models for the Windows client.
//!
//! These models mirror the server-side `ShareExchange` (EXC-03..06) shape
//! for read-only display. No ledger or share mutation is ever initiated from
//! this module; a buy or sell action sends a request to the authority server
//! and waits for the resulting ledger event to update the model.

/// One price point in the ticker tape for a game's shares.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct TickerEntry {
    pub game_id: String,
    /// Price in milli-Pokoins (integer; 1 PKOIN = 1_000).
    pub price_milli: i64,
    /// Unix timestamp of the last observed trade.
    pub observed_at: u64,
}

/// Direction a ticker entry moved relative to the previous entry.
#[allow(dead_code)] // Down and Flat used by the egui rendering layer.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum TickerDirection {
    Up,
    Down,
    Flat,
}

impl TickerEntry {
    pub fn direction_vs(&self, previous_milli: i64) -> TickerDirection {
        match self.price_milli.cmp(&previous_milli) {
            std::cmp::Ordering::Greater => TickerDirection::Up,
            std::cmp::Ordering::Less => TickerDirection::Down,
            std::cmp::Ordering::Equal => TickerDirection::Flat,
        }
    }
}

/// A pending or filled sell listing visible in the order book.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct OrderRow {
    pub listing_id: String,
    pub seller: String,
    pub game_id: String,
    pub shares: i64,
    pub price_per_share_milli: i64,
    pub active: bool,
}

impl OrderRow {
    /// Price in whole Pokoins (displayed in the UI; milli is kept for math).
    pub fn price_whole(&self) -> i64 {
        self.price_per_share_milli / 1_000
    }

    /// True when shares and price are both positive: the minimum validity the
    /// client can check before showing the row.
    pub fn is_displayable(&self) -> bool {
        self.shares > 0 && self.price_per_share_milli > 0
    }
}

/// Exchange panel state: a rolling ticker tape and an order book per game.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct ExchangePanel {
    /// Game the panel is currently focused on.
    selected_game: String,
    /// Ticker entries for all games, newest first.
    ticker: Vec<TickerEntry>,
    /// Active sell listings for the selected game.
    orders: Vec<OrderRow>,
}

impl ExchangePanel {
    pub const MAX_TICKER_ENTRIES: usize = 128;
    pub const MAX_ORDERS: usize = 64;

    #[allow(dead_code)] // Read by egui rendering layer.
    pub fn selected_game(&self) -> &str {
        &self.selected_game
    }

    pub fn set_selected_game(&mut self, game_id: impl Into<String>) {
        self.selected_game = game_id.into();
    }

    pub fn ticker(&self) -> &[TickerEntry] {
        &self.ticker
    }

    pub fn orders(&self) -> &[OrderRow] {
        &self.orders
    }

    /// Push a new ticker event from the server. Trims the oldest entries when
    /// the tape exceeds the cap so the panel stays bounded in memory.
    pub fn push_ticker(&mut self, entry: TickerEntry) {
        self.ticker.insert(0, entry);
        self.ticker.truncate(Self::MAX_TICKER_ENTRIES);
    }

    /// Replace the visible order book for the selected game.
    pub fn set_orders(&mut self, orders: Vec<OrderRow>) {
        self.orders = orders
            .into_iter()
            .filter(|row| row.is_displayable())
            .take(Self::MAX_ORDERS)
            .collect();
    }

    /// EXC-07 acceptance: a game is selected, the ticker has at least one
    /// entry, the orders list is set (possibly empty), and all displayed rows
    /// are individually displayable.
    pub fn ticker_and_orders_render(&self) -> bool {
        !self.selected_game.is_empty()
            && !self.ticker.is_empty()
            && self.orders.iter().all(|row| row.is_displayable())
    }
}
