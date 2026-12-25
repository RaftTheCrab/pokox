//! CLI-10: featured game and popular rows for the discovery column.

/// Data required to render one game card. `thumbnail_url` is a direct asset
/// URL returned by the catalog; the shell does not call a third-party API.
#[derive(Clone, Debug, PartialEq, Eq)]
pub struct GameCard {
    pub game_id: String,
    pub title: String,
    pub thumbnail_url: String,
    pub tags: Vec<String>,
    pub rating_percent: u8,
}

impl GameCard {
    #[allow(dead_code)] // Used by CLI-10 discovery integration test.
    pub fn is_renderable(&self) -> bool {
        !self.game_id.trim().is_empty()
            && !self.title.trim().is_empty()
            && (self.thumbnail_url.starts_with("https://")
                || self.thumbnail_url.starts_with("asset://"))
            && self.rating_percent <= 100
    }
}

/// CLI-10 owns exactly two ordered rows. Order is preserved from the catalog
/// so server ranking is never re-sorted differently by the client.
#[allow(dead_code)] // Used by CLI-10 discovery integration test.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct DiscoveryRows {
    featured: Vec<GameCard>,
    popular: Vec<GameCard>,
}

#[allow(dead_code)] // Used by CLI-10 discovery integration test.
impl DiscoveryRows {
    pub fn bind(featured: Vec<GameCard>, popular: Vec<GameCard>) -> Self {
        Self { featured, popular }
    }

    pub fn featured(&self) -> &[GameCard] {
        &self.featured
    }

    pub fn popular(&self) -> &[GameCard] {
        &self.popular
    }

    /// Acceptance "Cards render": each row is present and every card has
    /// enough valid data for the UI to paint it without placeholders.
    pub fn cards_render(&self) -> bool {
        !self.featured.is_empty()
            && !self.popular.is_empty()
            && self
                .featured
                .iter()
                .chain(self.popular.iter())
                .all(GameCard::is_renderable)
    }
}
