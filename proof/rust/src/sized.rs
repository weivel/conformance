//! The caller's structs, which may be shorter or longer than ours: their leading `size` says how much of them there is.
//! They are only ever read and written through raw pointers, since a reference to one shorter than ours is undefined
//! behaviour before anything is read through it.

use std::mem::{MaybeUninit, size_of};
use std::ptr::{copy_nonoverlapping, from_ref, write_bytes};

const SIZE_BYTES: usize = size_of::<u32>();

/// A struct that begins with its `size: u32`, and for which all zero is a valid value.
///
/// # Safety
/// Both must hold, and the type must be `#[repr(C)]`.
pub unsafe trait Sized32: Sized {
    /// The bytes up to the end of the last member of its first shape, below which a call is malformed.
    const FIRST_SHAPE: usize;
}

/// The size the caller's struct states, `None` for NULL or a struct below its first shape.
unsafe fn size_held<T: Sized32>(callers: *const T) -> Option<usize> {
    if callers.is_null() {
        return None;
    }
    let size = unsafe { callers.cast::<u32>().read() } as usize;
    (size >= T::FIRST_SHAPE).then_some(size)
}

/// The caller's struct as ours, everything the caller does not have being zero; `None` for a malformed one.
pub unsafe fn read_sized<T: Sized32>(callers: *const T) -> Option<T> {
    let held = unsafe { size_held(callers) }?;
    let mut own = MaybeUninit::<T>::zeroed();
    unsafe {
        copy_nonoverlapping(callers.cast::<u8>(), own.as_mut_ptr().cast::<u8>(), held.min(size_of::<T>()));
        Some(own.assume_init())
    }
}

/// Fills what the caller has of the struct, but its `size`, and zeroes what the caller has beyond ours.
pub unsafe fn write_sized<T: Sized32>(callers: *mut T, own: &T) {
    let Some(held) = (unsafe { size_held(callers) }) else {
        return;
    };
    let shared = held.min(size_of::<T>());
    let (to, from) = (callers.cast::<u8>(), from_ref(own).cast::<u8>());
    unsafe {
        copy_nonoverlapping(from.add(SIZE_BYTES), to.add(SIZE_BYTES), shared - SIZE_BYTES);
        write_bytes(to.add(shared), 0, held - shared);
    }
}
