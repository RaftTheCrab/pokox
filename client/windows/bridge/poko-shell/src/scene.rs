//! INT-01: Safe Rust wrapper over `engine/scene/include/poko/scene/c_abi.h`
//! (`SCENE-CABI`). Loads a `.pkx` scene document, builds a `World`, and
//! queues/flushes deferred structural changes at tick boundaries.

use std::ffi::CString;
use std::os::raw::{c_char, c_int};
use std::ptr::NonNull;

#[repr(C)]
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum PokoSceneCode {
    Ok = 0,
    ErrArgument = 1,
    ErrIo = 2,
    ErrFormat = 3,
    ErrWorld = 4,
    ErrInternal = 5,
}

#[repr(C)]
#[derive(Clone, Copy)]
pub struct PokoSceneStatus {
    pub code: PokoSceneCode,
    pub message: [c_char; 160],
}

impl Default for PokoSceneStatus {
    fn default() -> Self {
        Self {
            code: PokoSceneCode::Ok,
            message: [0; 160],
        }
    }
}

#[repr(C)]
#[derive(Clone, Copy, Debug, Default)]
pub struct PokoSceneEntity {
    pub id: u32,
    pub parent: u32,
    pub components: u32,
    pub mesh_slot: u32,
    pub mesh_generation: u32,
    pub translation: [i32; 3],
    pub rotation: [i32; 9],
    pub scale: [i32; 3],
}

#[repr(C)]
pub struct PokoSceneDoc {
    _private: [u8; 0],
}

#[repr(C)]
pub struct PokoSceneAssets {
    _private: [u8; 0],
}

#[repr(C)]
pub struct PokoSceneWorld {
    _private: [u8; 0],
}

#[repr(C)]
pub struct PokoSceneCommands {
    _private: [u8; 0],
}

extern "C" {
    fn poko_scene_abi_version() -> u32;
    fn poko_scene_doc_load_file(
        path: *const c_char,
        status: *mut PokoSceneStatus,
    ) -> *mut PokoSceneDoc;
    fn poko_scene_doc_free(doc: *mut PokoSceneDoc);
    fn poko_scene_assets_create() -> *mut PokoSceneAssets;
    fn poko_scene_assets_free(assets: *mut PokoSceneAssets);
    fn poko_scene_assets_live(assets: *const PokoSceneAssets) -> usize;
    fn poko_scene_world_build(
        doc: *const PokoSceneDoc,
        assets: *mut PokoSceneAssets,
        status: *mut PokoSceneStatus,
    ) -> *mut PokoSceneWorld;
    fn poko_scene_world_free(world: *mut PokoSceneWorld);
    fn poko_scene_world_entity_count(world: *const PokoSceneWorld) -> usize;
    fn poko_scene_world_entity(
        world: *const PokoSceneWorld,
        index: usize,
        out: *mut PokoSceneEntity,
    ) -> c_int;
    fn poko_scene_commands_create() -> *mut PokoSceneCommands;
    fn poko_scene_commands_free(commands: *mut PokoSceneCommands);
    fn poko_scene_commands_spawn(
        commands: *mut PokoSceneCommands,
        id: u32,
        name: *const c_char,
        tags: *const *const c_char,
        tag_count: usize,
    ) -> c_int;
    fn poko_scene_commands_despawn(commands: *mut PokoSceneCommands, id: u32) -> c_int;
    fn poko_scene_commands_flush(
        commands: *mut PokoSceneCommands,
        doc: *mut PokoSceneDoc,
        assets: *mut PokoSceneAssets,
        applied: *mut usize,
        rejected: *mut usize,
        status: *mut PokoSceneStatus,
    ) -> *mut PokoSceneWorld;
}

/// RAII scene host over `SCENE-CABI`. Drop order guarantees `world` is freed
/// before `assets`, `commands`, and `doc`.
pub struct SceneHost {
    world: NonNull<PokoSceneWorld>,
    commands: NonNull<PokoSceneCommands>,
    assets: NonNull<PokoSceneAssets>,
    doc: NonNull<PokoSceneDoc>,
}

impl SceneHost {
    /// Loads `path` via `poko_scene_doc_load_file` and builds the initial `World`.
    pub fn load_file(path: &str) -> Result<Self, PokoSceneCode> {
        // SAFETY: C ABI calls check null/bounds and never unwind across FFI.
        unsafe {
            if poko_scene_abi_version() != 1 {
                return Err(PokoSceneCode::ErrInternal);
            }
            let c_path = CString::new(path).map_err(|_| PokoSceneCode::ErrArgument)?;
            let mut status = PokoSceneStatus::default();
            let doc_ptr = poko_scene_doc_load_file(c_path.as_ptr(), &mut status);
            let Some(doc) = NonNull::new(doc_ptr) else {
                return Err(status.code);
            };
            let Some(assets) = NonNull::new(poko_scene_assets_create()) else {
                poko_scene_doc_free(doc.as_ptr());
                return Err(PokoSceneCode::ErrInternal);
            };
            let Some(commands) = NonNull::new(poko_scene_commands_create()) else {
                poko_scene_assets_free(assets.as_ptr());
                poko_scene_doc_free(doc.as_ptr());
                return Err(PokoSceneCode::ErrInternal);
            };
            let world_ptr = poko_scene_world_build(doc.as_ptr(), assets.as_ptr(), &mut status);
            let Some(world) = NonNull::new(world_ptr) else {
                poko_scene_commands_free(commands.as_ptr());
                poko_scene_assets_free(assets.as_ptr());
                poko_scene_doc_free(doc.as_ptr());
                return Err(status.code);
            };
            Ok(Self {
                world,
                commands,
                assets,
                doc,
            })
        }
    }

    pub fn entity_count(&self) -> usize {
        unsafe { poko_scene_world_entity_count(self.world.as_ptr()) }
    }

    pub fn live_assets(&self) -> usize {
        unsafe { poko_scene_assets_live(self.assets.as_ptr()) }
    }

    pub fn entity(&self, index: usize) -> Option<PokoSceneEntity> {
        let mut out = PokoSceneEntity::default();
        let ok = unsafe { poko_scene_world_entity(self.world.as_ptr(), index, &mut out) };
        if ok != 0 {
            Some(out)
        } else {
            None
        }
    }

    pub fn queue_spawn(&mut self, id: u32, name: &str) -> bool {
        let Ok(c_name) = CString::new(name) else {
            return false;
        };
        unsafe {
            poko_scene_commands_spawn(
                self.commands.as_ptr(),
                id,
                c_name.as_ptr(),
                std::ptr::null(),
                0,
            ) != 0
        }
    }

    pub fn queue_despawn(&mut self, id: u32) -> bool {
        unsafe { poko_scene_commands_despawn(self.commands.as_ptr(), id) != 0 }
    }

    pub fn tick_flush(&mut self) -> Result<(usize, usize), PokoSceneCode> {
        let mut applied = 0usize;
        let mut rejected = 0usize;
        let mut status = PokoSceneStatus::default();
        unsafe {
            let next_ptr = poko_scene_commands_flush(
                self.commands.as_ptr(),
                self.doc.as_ptr(),
                self.assets.as_ptr(),
                &mut applied,
                &mut rejected,
                &mut status,
            );
            let Some(next_world) = NonNull::new(next_ptr) else {
                return Err(status.code);
            };
            poko_scene_world_free(self.world.as_ptr());
            self.world = next_world;
            Ok((applied, rejected))
        }
    }
}

impl Drop for SceneHost {
    fn drop(&mut self) {
        unsafe {
            poko_scene_world_free(self.world.as_ptr());
            poko_scene_commands_free(self.commands.as_ptr());
            poko_scene_assets_free(self.assets.as_ptr());
            poko_scene_doc_free(self.doc.as_ptr());
        }
    }
}
