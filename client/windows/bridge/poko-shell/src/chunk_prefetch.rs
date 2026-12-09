//! CLI-18: bounded chunk prefetch queue for adjacent scene zones.
//!
//! The queue is deliberately transport-agnostic. The shell receives chunk
//! ids + distance from the scene streamer, calls `next_batch` when download
//! slots are available, and calls `complete`/`fail` when a request ends.
//! Duplicate ids are never queued or in flight twice.

use std::cmp::Ordering;
use std::collections::{HashMap, HashSet};

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct PrefetchRequest {
    pub chunk_id: String,
    /// Distance from the active zone. Zero is the active-zone boundary;
    /// adjacent zones are normally one.
    pub distance: u32,
    /// Stable tie-breaker: earlier requests win at equal distance.
    sequence: u64,
}

impl PrefetchRequest {
    pub fn sequence(&self) -> u64 {
        self.sequence
    }
}

#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PrefetchState {
    Queued,
    InFlight,
    Ready,
    Failed,
}

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ChunkPrefetchQueue {
    max_in_flight: usize,
    next_sequence: u64,
    queued: Vec<PrefetchRequest>,
    in_flight: HashSet<String>,
    terminal: HashMap<String, PrefetchState>,
}

impl ChunkPrefetchQueue {
    pub fn new(max_in_flight: usize) -> Self {
        Self {
            max_in_flight: max_in_flight.max(1),
            next_sequence: 0,
            queued: Vec::new(),
            in_flight: HashSet::new(),
            terminal: HashMap::new(),
        }
    }

    pub fn max_in_flight(&self) -> usize {
        self.max_in_flight
    }

    /// Queues a chunk once. Blank ids, already queued/in-flight chunks, and
    /// chunks that already reached Ready are refused. Failed chunks may retry.
    pub fn enqueue(&mut self, chunk_id: impl Into<String>, distance: u32) -> bool {
        let chunk_id = chunk_id.into();
        if chunk_id.trim().is_empty()
            || self.queued.iter().any(|item| item.chunk_id == chunk_id)
            || self.in_flight.contains(&chunk_id)
            || self.terminal.get(&chunk_id) == Some(&PrefetchState::Ready)
        {
            return false;
        }
        // Retrying a failed chunk removes the terminal failure state.
        self.terminal.remove(&chunk_id);
        self.queued.push(PrefetchRequest {
            chunk_id,
            distance,
            sequence: self.next_sequence,
        });
        self.next_sequence = self.next_sequence.saturating_add(1);
        true
    }

    pub fn queued_len(&self) -> usize {
        self.queued.len()
    }

    pub fn in_flight_len(&self) -> usize {
        self.in_flight.len()
    }

    /// Returns as many highest-priority requests as available download slots.
    /// Priority is shortest distance first, then FIFO sequence.
    pub fn next_batch(&mut self) -> Vec<PrefetchRequest> {
        let slots = self.max_in_flight.saturating_sub(self.in_flight.len());
        if slots == 0 || self.queued.is_empty() {
            return Vec::new();
        }
        self.queued.sort_by(|a, b| match a.distance.cmp(&b.distance) {
            Ordering::Equal => a.sequence.cmp(&b.sequence),
            other => other,
        });
        let take = slots.min(self.queued.len());
        let batch: Vec<_> = self.queued.drain(..take).collect();
        for request in &batch {
            self.in_flight.insert(request.chunk_id.clone());
        }
        batch
    }

    /// Marks an in-flight chunk ready and frees its download slot.
    pub fn complete(&mut self, chunk_id: &str) -> bool {
        if !self.in_flight.remove(chunk_id) {
            return false;
        }
        self.terminal.insert(chunk_id.to_string(), PrefetchState::Ready);
        true
    }

    /// Marks an in-flight chunk failed and frees its slot. It may be enqueued
    /// again explicitly; automatic retry is intentionally avoided.
    pub fn fail(&mut self, chunk_id: &str) -> bool {
        if !self.in_flight.remove(chunk_id) {
            return false;
        }
        self.terminal.insert(chunk_id.to_string(), PrefetchState::Failed);
        true
    }

    /// Removes a queued request. In-flight work cannot be cancelled here;
    /// cancellation belongs to the transport that owns the request handle.
    pub fn cancel_queued(&mut self, chunk_id: &str) -> bool {
        let Some(index) = self.queued.iter().position(|item| item.chunk_id == chunk_id) else {
            return false;
        };
        self.queued.remove(index);
        true
    }

    pub fn state(&self, chunk_id: &str) -> Option<PrefetchState> {
        if self.queued.iter().any(|item| item.chunk_id == chunk_id) {
            Some(PrefetchState::Queued)
        } else if self.in_flight.contains(chunk_id) {
            Some(PrefetchState::InFlight)
        } else {
            self.terminal.get(chunk_id).copied()
        }
    }

    /// CLI-18 acceptance predicate: the concurrency limit is non-zero and
    /// neither queued nor in-flight storage contains duplicate chunk ids.
    pub fn invariants_hold(&self) -> bool {
        if self.max_in_flight == 0 || self.in_flight.len() > self.max_in_flight {
            return false;
        }
        let mut seen = HashSet::new();
        self.queued.iter().all(|item| seen.insert(item.chunk_id.as_str()))
            && self.in_flight.iter().all(|id| seen.insert(id.as_str()))
    }
}
