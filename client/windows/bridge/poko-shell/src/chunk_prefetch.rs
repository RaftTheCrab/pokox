//! CLI-18: bounded chunk prefetch scheduling for streamed game content.
//!
//! The scheduler only decides which content-addressed chunks should be fetched.
//! Transport and hash verification remain in the asset pipeline; this model
//! records a chunk as ready only after the caller reports successful verification.

use std::collections::{HashSet, VecDeque};

#[derive(Clone, Debug, PartialEq, Eq)]
pub struct ChunkRef {
    pub id: String,
    pub distance: u16,
    pub byte_size: u64,
}

impl ChunkRef {
    fn is_valid(&self) -> bool {
        !self.id.trim().is_empty() && self.byte_size > 0
    }
}

#[derive(Clone, Debug)]
pub struct ChunkPrefetcher {
    max_in_flight: usize,
    max_queued: usize,
    queue: VecDeque<ChunkRef>,
    queued: HashSet<String>,
    in_flight: HashSet<String>,
    ready: HashSet<String>,
}

impl ChunkPrefetcher {
    pub fn new(max_in_flight: usize, max_queued: usize) -> Self {
        Self {
            max_in_flight: max_in_flight.max(1),
            max_queued: max_queued.max(1),
            queue: VecDeque::new(),
            queued: HashSet::new(),
            in_flight: HashSet::new(),
            ready: HashSet::new(),
        }
    }

    pub fn queued_len(&self) -> usize { self.queue.len() }
    pub fn in_flight_len(&self) -> usize { self.in_flight.len() }
    pub fn is_ready(&self, id: &str) -> bool { self.ready.contains(id) }

    /// Replaces the look-ahead queue with the nearest valid unique chunks.
    /// Existing in-flight and ready chunks are not scheduled twice.
    pub fn plan(&mut self, mut candidates: Vec<ChunkRef>) {
        candidates.sort_by_key(|chunk| chunk.distance);
        self.queue.clear();
        self.queued.clear();
        for chunk in candidates {
            if !chunk.is_valid()
                || self.ready.contains(&chunk.id)
                || self.in_flight.contains(&chunk.id)
                || !self.queued.insert(chunk.id.clone())
            {
                continue;
            }
            self.queue.push_back(chunk);
            if self.queue.len() == self.max_queued { break; }
        }
    }

    pub fn take_next(&mut self) -> Option<ChunkRef> {
        if self.in_flight.len() >= self.max_in_flight { return None; }
        let chunk = self.queue.pop_front()?;
        self.queued.remove(&chunk.id);
        self.in_flight.insert(chunk.id.clone());
        Some(chunk)
    }

    /// Completes a fetch. Failed or unverified chunks remain non-ready and may
    /// be included in a later plan; only verified bytes enter the ready set.
    pub fn complete(&mut self, id: &str, verified: bool) -> bool {
        if !self.in_flight.remove(id) { return false; }
        if verified { self.ready.insert(id.to_string()); }
        true
    }

    pub fn invalidate(&mut self, id: &str) {
        self.ready.remove(id);
        self.in_flight.remove(id);
        if self.queued.remove(id) {
            self.queue.retain(|chunk| chunk.id != id);
        }
    }

    /// CLI-18 acceptance: queue and active fetches never exceed their caps and
    /// no identifier exists in more than one state.
    pub fn invariants_hold(&self) -> bool {
        self.queue.len() <= self.max_queued
            && self.in_flight.len() <= self.max_in_flight
            && self.queue.len() == self.queued.len()
            && self.queue.iter().all(|chunk| self.queued.contains(&chunk.id))
            && self.queued.is_disjoint(&self.in_flight)
            && self.queued.is_disjoint(&self.ready)
            && self.in_flight.is_disjoint(&self.ready)
    }
}
