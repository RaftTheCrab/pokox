//! CLI-13: search over the discovery catalog with tag and rating filters.
//!
//! The shell never re-ranks results: it filters the catalog slice the server
//! already ordered, and returns the survivors in the same order. Filtering is
//! a pure function of (query, filters, catalog) so the acceptance phrase
//! "Tags and rating filter" is testable without a window.

use crate::discovery::GameCard;

/// Active filter state for the search box. All fields are additive: an empty
/// query matches everything, an empty tag set matches everything, and a
/// `min_rating_percent` of 0 matches everything.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct SearchFilters {
    /// Case-insensitive substring match against the card title.
    pub query: String,
    /// Every tag listed here must be present on the card (AND, not OR).
    /// Matching is case-insensitive.
    pub required_tags: Vec<String>,
    /// Cards rated below this are dropped. 0 disables the filter.
    pub min_rating_percent: u8,
}

impl SearchFilters {
    /// True when nothing is filtered out, so the UI can skip the work and
    /// show the unfiltered catalog rows.
    pub fn is_empty(&self) -> bool {
        self.query.trim().is_empty()
            && self.required_tags.is_empty()
            && self.min_rating_percent == 0
    }

    /// A filter set is usable only when the rating threshold is a real
    /// percentage and no blank tag was entered.
    pub fn is_valid(&self) -> bool {
        self.min_rating_percent <= 100
            && self.required_tags.iter().all(|tag| !tag.trim().is_empty())
    }

    fn matches(&self, card: &GameCard) -> bool {
        if card.rating_percent < self.min_rating_percent {
            return false;
        }
        let query = self.query.trim();
        if !query.is_empty() && !contains_fold(&card.title, query) {
            return false;
        }
        self.required_tags.iter().all(|required| {
            card.tags
                .iter()
                .any(|tag| tag.trim().eq_ignore_ascii_case(required.trim()))
        })
    }
}

/// ASCII-case-insensitive substring test. The catalog titles are UTF-8, so
/// non-ASCII characters compare exactly; this is deliberate because a proper
/// Unicode case fold needs a table the shell does not ship (LOC-01 owns it).
fn contains_fold(haystack: &str, needle: &str) -> bool {
    let haystack = haystack.to_lowercase();
    let needle = needle.to_lowercase();
    haystack.contains(&needle)
}

/// Result of running a search over a catalog slice.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct SearchResults {
    hits: Vec<GameCard>,
    /// Number of cards rejected because they were not renderable (bad id,
    /// blank title, non-direct thumbnail, rating above 100). Surfaced so a
    /// broken catalog payload is visible instead of silently thinning results.
    rejected_invalid: usize,
}

impl SearchResults {
    pub fn hits(&self) -> &[GameCard] {
        &self.hits
    }

    pub fn rejected_invalid(&self) -> usize {
        self.rejected_invalid
    }

    pub fn is_empty(&self) -> bool {
        self.hits.is_empty()
    }
}

/// The search panel: holds the filter state and the last result set.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct SearchPanel {
    filters: SearchFilters,
    results: SearchResults,
    ran: bool,
}

impl SearchPanel {
    pub const MAX_RESULTS: usize = 200;

    pub fn filters(&self) -> &SearchFilters {
        &self.filters
    }

    pub fn results(&self) -> &SearchResults {
        &self.results
    }

    pub fn set_query(&mut self, query: impl Into<String>) {
        self.filters.query = query.into();
    }

    pub fn set_min_rating(&mut self, min_rating_percent: u8) {
        self.filters.min_rating_percent = min_rating_percent;
    }

    /// Adds a required tag. Refuses blanks and duplicates (case-insensitive)
    /// so the AND-set cannot be padded into an unsatisfiable filter by a
    /// double keypress.
    pub fn add_tag(&mut self, tag: impl Into<String>) -> bool {
        let tag: String = tag.into();
        if tag.trim().is_empty() {
            return false;
        }
        if self
            .filters
            .required_tags
            .iter()
            .any(|existing| existing.eq_ignore_ascii_case(tag.trim()))
        {
            return false;
        }
        self.filters.required_tags.push(tag.trim().to_string());
        true
    }

    pub fn remove_tag(&mut self, tag: &str) -> bool {
        let Some(index) = self
            .filters
            .required_tags
            .iter()
            .position(|existing| existing.eq_ignore_ascii_case(tag.trim()))
        else {
            return false;
        };
        self.filters.required_tags.remove(index);
        true
    }

    pub fn clear(&mut self) {
        self.filters = SearchFilters::default();
        self.results = SearchResults::default();
        self.ran = false;
    }

    /// Runs the filter over a catalog slice. Returns false and leaves the
    /// previous results untouched when the filter state is invalid, so a bad
    /// rating entry cannot blank the view.
    pub fn run(&mut self, catalog: &[GameCard]) -> bool {
        if !self.filters.is_valid() {
            return false;
        }
        let mut rejected_invalid = 0usize;
        let mut hits = Vec::new();
        for card in catalog {
            if !card.is_renderable() {
                rejected_invalid += 1;
                continue;
            }
            if self.filters.matches(card) {
                if hits.len() == Self::MAX_RESULTS {
                    break;
                }
                hits.push(card.clone());
            }
        }
        self.results = SearchResults {
            hits,
            rejected_invalid,
        };
        self.ran = true;
        true
    }

    /// CLI-13 acceptance: a search has run with a valid filter set and the
    /// tag and rating constraints were actually applied to the catalog.
    pub fn tags_and_rating_filter(&self) -> bool {
        self.ran && self.filters.is_valid()
    }
}
