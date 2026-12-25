//! The words service as an author in Rust writes it: the table, and the text that describes it, carried inside.

mod table;

use std::ffi::{CStr, CString, c_char, c_void};
use std::mem::size_of;
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::ptr::{null, null_mut};

use table::{Count, Listener, Refusal, Status, Table, Weight};

const OK: Status = 0;
const NONE: Status = 1;
const MALFORMED: Status = 2;
const REFUSED: Status = 3;

const CONTRACTS: &str = concat!(include_str!("../../words.contracts"), "\0");

/// What a refusal says: what is wrong, and what to do.
type Reason = (&'static CStr, &'static CStr);

const FAULT: Reason = (c"the library met a fault of its own", c"report it to the library's author");

/// Runs what an operation does. A panic must not leave the library, so it becomes a refusal that says `on_panic`.
unsafe fn answer(refusal: *mut Refusal, on_panic: Reason, operation: impl FnOnce() -> Result<Status, Reason>) -> Status {
    let (detail, fix) = match catch_unwind(AssertUnwindSafe(operation)) {
        Ok(Ok(status)) => return status,
        Ok(Err(reason)) => reason,
        Err(_) => on_panic,
    };
    if let Some(refusal) = unsafe { refusal.as_mut() }
        && refusal.size as usize >= size_of::<Refusal>()
    {
        refusal.detail = detail.as_ptr();
        refusal.fix = fix.as_ptr();
    }
    REFUSED
}

unsafe fn bytes<'a>(text: *const c_char) -> &'a [u8] {
    unsafe { CStr::from_ptr(text) }.to_bytes()
}

fn words_of(text: &[u8]) -> impl Iterator<Item = &[u8]> {
    text.split(|byte| *byte == b' ').filter(|word| !word.is_empty())
}

/// What an answered count points into, freed by its release.
struct Counted {
    lengths: Vec<u32>,
    longest: CString,
}

unsafe extern "C" fn count(_: *mut c_void, text: *const c_char, into: *mut Count, refusal: *mut Refusal) -> Status {
    unsafe {
        answer(refusal, FAULT, || {
            let text = bytes(text);
            let mut longest: &[u8] = &[];
            let mut lengths = Vec::new();
            for word in words_of(text) {
                lengths.push(word.len() as u32);
                if word.len() > longest.len() {
                    longest = word;
                }
            }
            if lengths.is_empty() {
                return Err((c"the text holds no word", c"hand in a text with a word"));
            }
            if ((*into).size as usize) < size_of::<Count>() {
                return Ok(MALFORMED);
            }
            let longest = CString::new(longest).expect("a word of a C text holds no NUL");
            let counted = Box::new(Counted { lengths, longest });
            (*into).words = counted.lengths.len() as u64;
            (*into).longest = counted.longest.as_ptr();
            (*into).lengths = counted.lengths.as_ptr();
            (*into).length_count = counted.lengths.len();
            (*into).storage = Box::into_raw(counted).cast();
            Ok(OK)
        })
    }
}

unsafe extern "C" fn add(_: *mut c_void, weights: *const Weight, weight_count: usize, sum: *mut Weight) -> Status {
    unsafe {
        answer(null_mut(), FAULT, || {
            let weights = if weight_count == 0 { &[] } else { std::slice::from_raw_parts(weights, weight_count) };
            let mut total = Weight { narrow: 0, wide: 0, negative: 0, real: 0.0, place: 0, name: null() };
            for weight in weights {
                total.narrow += weight.narrow;
                total.wide += weight.wide;
                total.negative += weight.negative;
                total.real += weight.real;
                total.place += weight.place;
                total.name = weight.name;
            }
            sum.write(total);
            Ok(OK)
        })
    }
}

unsafe extern "C" fn raise(
    _: *mut c_void,
    narrow: u32,
    wide: u64,
    negative: i64,
    real: f64,
    place: usize,
    narrow_raised: *mut u32,
    wide_raised: *mut u64,
    negative_raised: *mut i64,
    real_raised: *mut f64,
    place_raised: *mut usize,
) -> Status {
    unsafe {
        answer(null_mut(), FAULT, || {
            *narrow_raised = narrow + 1;
            *wide_raised = wide + 1;
            *negative_raised = negative + 1;
            *real_raised = real + 1.0;
            *place_raised = place + 1;
            Ok(OK)
        })
    }
}

unsafe extern "C" fn name_order(_: *mut c_void, order: u32, name: *mut *const c_char) -> Status {
    let found = match order {
        1 => c"ascending",
        2 => c"descending",
        _ => return NONE,
    };
    unsafe { *name = found.as_ptr() };
    OK
}

unsafe extern "C" fn begins(_: *mut c_void, text: *const c_char, part: *const c_char, into: *mut u32) -> Status {
    unsafe { *into = bytes(text).starts_with(bytes(part)).into() };
    OK
}

unsafe extern "C" fn ends(_: *mut c_void, text: *const c_char, part: *const c_char, into: *mut u32) -> Status {
    unsafe { *into = bytes(text).ends_with(bytes(part)).into() };
    OK
}

/// A place past the end panics here on purpose, to show that a panic inside becomes a refusal outside.
unsafe extern "C" fn letter(
    _: *mut c_void,
    text: *const c_char,
    at: u64,
    letter: *mut u32,
    refusal: *mut Refusal,
) -> Status {
    let past_the_end = (c"the text ends before that place", c"ask for a place inside the text");
    unsafe {
        answer(refusal, past_the_end, || {
            *letter = bytes(text)[at as usize].into();
            Ok(OK)
        })
    }
}

unsafe extern "C" fn tell(_: *mut c_void, text: *const c_char, listener: *const Listener, told: *mut u64) -> Status {
    unsafe {
        answer(null_mut(), FAULT, || {
            *told = 0;
            for word in words_of(bytes(text)) {
                let word = CString::new(word).expect("a word of a C text holds no NUL");
                let status = ((*listener).hear)((*listener).context, word.as_ptr(), *told);
                if status != OK {
                    return Ok(status);
                }
                *told += 1;
            }
            Ok(OK)
        })
    }
}

unsafe extern "C" fn release_count(_: *mut c_void, count: *mut Count) {
    unsafe {
        if !(*count).storage.is_null() {
            drop(Box::from_raw((*count).storage.cast::<Counted>()));
        }
        (*count).words = 0;
        (*count).longest = null();
        (*count).lengths = null();
        (*count).length_count = 0;
        (*count).storage = null_mut();
    }
}

/// A refusal's texts are constants, so there is nothing to free.
unsafe extern "C" fn release_refusal(_: *mut c_void, refusal: *mut Refusal) {
    unsafe {
        (*refusal).detail = null();
        (*refusal).fix = null();
        (*refusal).storage = null_mut();
    }
}

static TABLE: Table = Table {
    size: size_of::<Table>() as u32,
    context: null_mut(),
    count,
    add,
    raise,
    name_order,
    begins,
    ends,
    letter,
    tell,
    release_count,
    release_refusal,
};

#[unsafe(no_mangle)]
pub extern "C" fn words_contracts() -> *const c_char {
    CONTRACTS.as_ptr().cast()
}

#[unsafe(no_mangle)]
pub extern "C" fn words_table_of() -> *const c_void {
    (&raw const TABLE).cast()
}
