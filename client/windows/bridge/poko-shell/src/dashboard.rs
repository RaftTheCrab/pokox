//! CLI dashboard view-models for the Windows egui shell.
//!
//! These structs keep dashboard state deterministic and testable without
//! requiring a native window. The egui rendering layer can read these models
//! later, but the acceptance checks live here so the dashboard anatomy and
//! data binding cannot regress silently.

/// CLI-08: the dashboard shell anatomy is three fixed columns. The names map
/// to the plan's left library/social lane, center game discovery lane and right
/// account/status lane.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum DashboardColumnKind {
    Library,
    Discover,
    Account,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct DashboardColumn {
    pub kind: DashboardColumnKind,
    pub title: &'static str,
    pub min_width: u32,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct DashboardAnatomy {
    columns: [DashboardColumn; 3],
}

impl Default for DashboardAnatomy {
    fn default() -> Self {
        Self {
            columns: [
                DashboardColumn {
                    kind: DashboardColumnKind::Library,
                    title: "Library",
                    min_width: 260,
                },
                DashboardColumn {
                    kind: DashboardColumnKind::Discover,
                    title: "Store",
                    min_width: 420,
                },
                DashboardColumn {
                    kind: DashboardColumnKind::Account,
                    title: "Social",
                    min_width: 300,
                },
            ],
        }
    }
}

impl DashboardAnatomy {
    pub fn columns(&self) -> &[DashboardColumn; 3] {
        &self.columns
    }

    pub fn titles(&self) -> [&'static str; 3] {
        [self.columns[0].title, self.columns[1].title, self.columns[2].title]
    }

    pub fn total_min_width(&self) -> u32 {
        self.columns.iter().map(|column| column.min_width).sum()
    }

    /// The acceptance phrase "Anatomy renders" is modelled as all three named
    /// columns being present in the expected order with non-zero widths.
    pub fn anatomy_renders(&self) -> bool {
        self.columns[0].kind == DashboardColumnKind::Library
            && self.columns[1].kind == DashboardColumnKind::Discover
            && self.columns[2].kind == DashboardColumnKind::Account
            && self.columns.iter().all(|column| column.min_width > 0)
    }
}
