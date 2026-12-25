//! The structs of the words service, laid out as `words.contracts` says.

use std::ffi::{c_char, c_void};

pub type Status = u32;

#[repr(C)]
pub struct Count {
    pub size: u32,
    pub words: u64,
    pub longest: *const c_char,
    pub lengths: *const u32,
    pub length_count: usize,
    pub storage: *mut c_void,
}

#[repr(C)]
pub struct Weight {
    pub narrow: u32,
    pub wide: u64,
    pub negative: i64,
    pub real: f64,
    pub place: usize,
    pub name: *const c_char,
}

#[repr(C)]
pub struct Refusal {
    pub size: u32,
    pub detail: *const c_char,
    pub fix: *const c_char,
    pub storage: *mut c_void,
}

#[repr(C)]
pub struct Listener {
    pub size: u32,
    pub context: *mut c_void,
    pub hear: unsafe extern "C" fn(*mut c_void, *const c_char, u64) -> Status,
}

type Compare = unsafe extern "C" fn(*mut c_void, *const c_char, *const c_char, *mut u32) -> Status;

#[repr(C)]
pub struct Table {
    pub size: u32,
    pub context: *mut c_void,
    pub count: unsafe extern "C" fn(*mut c_void, *const c_char, *mut Count, *mut Refusal) -> Status,
    pub add: unsafe extern "C" fn(*mut c_void, *const Weight, usize, *mut Weight) -> Status,
    #[allow(clippy::type_complexity)]
    pub raise: unsafe extern "C" fn(
        *mut c_void,
        u32,
        u64,
        i64,
        f64,
        usize,
        *mut u32,
        *mut u64,
        *mut i64,
        *mut f64,
        *mut usize,
    ) -> Status,
    pub name_order: unsafe extern "C" fn(*mut c_void, u32, *mut *const c_char) -> Status,
    pub begins: Compare,
    pub ends: Compare,
    pub letter: unsafe extern "C" fn(*mut c_void, *const c_char, u64, *mut u32, *mut Refusal) -> Status,
    pub tell: unsafe extern "C" fn(*mut c_void, *const c_char, *const Listener, *mut u64) -> Status,
    pub release_count: unsafe extern "C" fn(*mut c_void, *mut Count),
    pub release_refusal: unsafe extern "C" fn(*mut c_void, *mut Refusal),
}

/// The table is written once and never changed, and its context is null.
unsafe impl Sync for Table {}
