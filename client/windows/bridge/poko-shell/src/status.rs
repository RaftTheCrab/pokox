//! CLI-12: status bar and toast notification view-models.

use std::collections::VecDeque;

/// Connection states. Connecting and Degraded are shown by the egui status
/// bar; they are not yet exercised by the acceptance test but are part of the
/// public model.
#[allow(dead_code)] // Connecting and Degraded used by the egui rendering layer.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum ConnectionState {
    Offline,
    Connecting,
    Online,
    Degraded,
}

impl Default for ConnectionState {
    fn default() -> Self {
        ConnectionState::Offline
    }
}

impl ConnectionState {
    pub fn label(self) -> &'static str {
        match self {
            ConnectionState::Offline => "Offline",
            ConnectionState::Connecting => "Connecting",
            ConnectionState::Online => "Online",
            ConnectionState::Degraded => "Degraded",
        }
    }
}

/// Notification severity. Success and Warning are shown by the egui toast
/// system; suppressed here until the rendering layer is wired up.
#[allow(dead_code)] // Success and Warning used by the egui rendering layer.
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum NotificationKind {
    Info,
    Success,
    Warning,
    Error,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct Notification {
    pub id: String,
    pub kind: NotificationKind,
    pub message: String,
}

/// The dashboard status bar. Build id and version are separate so developer
/// builds can expose a short commit without pretending it is a release.
#[derive(Clone, Debug, Default, PartialEq, Eq)]
pub struct StatusBar {
    connection: ConnectionState,
    build_version: String,
    build_id: String,
    notifications: VecDeque<Notification>,
}

impl StatusBar {
    pub const MAX_NOTIFICATIONS: usize = 32;

    pub fn set_connection(&mut self, connection: ConnectionState) {
        self.connection = connection;
    }

    pub fn connection(&self) -> ConnectionState {
        self.connection
    }

    pub fn set_build(&mut self, version: impl Into<String>, id: impl Into<String>) {
        self.build_version = version.into();
        self.build_id = id.into();
    }

    pub fn build_label(&self) -> Option<String> {
        if self.build_version.trim().is_empty() || self.build_id.trim().is_empty() {
            None
        } else {
            Some(format!("{} ({})", self.build_version, self.build_id))
        }
    }

    /// CLI-12 acceptance: connection and build are both available to render.
    pub fn connection_and_build_shown(&self) -> bool {
        self.build_label().is_some()
    }

    pub fn push_notification(&mut self, notification: Notification) -> bool {
        if notification.id.trim().is_empty()
            || notification.message.trim().is_empty()
            || self
                .notifications
                .iter()
                .any(|queued| queued.id == notification.id)
        {
            return false;
        }
        if self.notifications.len() == Self::MAX_NOTIFICATIONS {
            self.notifications.pop_front();
        }
        self.notifications.push_back(notification);
        true
    }

    pub fn notifications(&self) -> &VecDeque<Notification> {
        &self.notifications
    }

    pub fn dismiss_notification(&mut self, id: &str) -> bool {
        let Some(index) = self.notifications.iter().position(|item| item.id == id) else {
            return false;
        };
        self.notifications.remove(index);
        true
    }
}
