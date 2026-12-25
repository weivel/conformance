//! The words service as an author in Rust writes it: the table, and the text that describes it, carried inside.

mod sized;
mod table;

use std::ffi::{CStr, CString, c_char, c_void};
use std::mem::size_of;
use std::panic::{AssertUnwindSafe, catch_unwind};
use std::ptr::{null, null_mut};

use sized::{read_sized, write_sized};
use table::{Count, Listener, Refusal, Status, Table, Weight};

const OK: Status = 0;
const NONE: Status = 1;
const MALFORMED: Status = 2;
const REFUSED: Status = 3;

const CONTRACTS: &str = concat!(include_str!("../../words.contracts"), "\0");

/// Why an operation did not answer OK.
enum Failure {
    /// Any other status, with nothing more to say.
    Status(Status),
    /// REFUSED: what is wrong, and what to do.
    Refused(&'static CStr, &'static CStr),
}

type Outcome = Result<(), Failure>;

const FAULT: Failure = Failure::Refused(c"the library met a fault of its own", c"report it to the library's author");

/// Runs what an operation does. A panic must not leave the library, so it becomes a refusal that says `on_panic`.
/// Every function of the table goes through here or `quietly`.
unsafe fn answer(refusal: *mut Refusal, on_panic: Failure, operation: impl FnOnce() -> Outcome) -> Status {
    match catch_unwind(AssertUnwindSafe(operation)).unwrap_or(Err(on_panic)) {
        Ok(()) => OK,
        Err(Failure::Status(status)) => status,
        Err(Failure::Refused(detail, fix)) => unsafe { refuse(refusal, detail, fix) },
    }
}

/// Runs a release, which answers nothing, so a panic inside ends there.
fn quietly(release: impl FnOnce()) {
    let _ = catch_unwind(AssertUnwindSafe(release));
}

/// A refusal below its first shape, or one still holding a refusal, is a malformed call.
unsafe fn refuse(refusal: *mut Refusal, detail: &'static CStr, fix: &'static CStr) -> Status {
    if refusal.is_null() {
        return REFUSED;
    }
    match unsafe { read_sized(refusal) } {
        Some(own) if own.detail.is_null() => {
            let filled = Refusal { detail: detail.as_ptr(), fix: fix.as_ptr(), ..own };
            unsafe { write_sized(refusal, &filled) };
            REFUSED
        }
        _ => MALFORMED,
    }
}

const fn malformed<T>() -> Result<T, Failure> {
    Err(Failure::Status(MALFORMED))
}

/// A text of the caller's, borrowed for the call.
unsafe fn bytes<'a>(text: *const c_char) -> Result<&'a [u8], Failure> {
    if text.is_null() {
        return malformed();
    }
    Ok(unsafe { CStr::from_ptr(text) }.to_bytes())
}

unsafe fn fill<T>(place: *mut T, value: T) -> Outcome {
    if place.is_null() {
        return malformed();
    }
    unsafe { place.write(value) };
    Ok(())
}

fn words_of(text: &[u8]) -> impl Iterator<Item = &[u8]> {
    text.split(|byte| *byte == b' ').filter(|word| !word.is_empty())
}

fn owned(word: &[u8]) -> CString {
    CString::new(word).expect("a word of a C text holds no NUL")
}

/// What an answered count points into, freed by its release.
struct Counted {
    lengths: Vec<u32>,
    longest: CString,
    shortest: CString,
}

impl Counted {
    fn of(text: &[u8]) -> Result<Self, Failure> {
        let mut words = words_of(text);
        let Some(first) = words.next() else {
            return Err(Failure::Refused(c"the text holds no word", c"hand in a text with a word"));
        };
        let (mut longest, mut shortest) = (first, first);
        let mut lengths = vec![first.len() as u32];
        for word in words {
            lengths.push(word.len() as u32);
            longest = if word.len() > longest.len() { word } else { longest };
            shortest = if word.len() < shortest.len() { word } else { shortest };
        }
        Ok(Self { lengths, longest: owned(longest), shortest: owned(shortest) })
    }
}

unsafe extern "C" fn count(_: *mut c_void, text: *const c_char, into: *mut Count, refusal: *mut Refusal) -> Status {
    unsafe {
        answer(refusal, FAULT, || {
            let text = bytes(text)?;
            let own = match read_sized(into) {
                Some(own) if own.storage.is_null() => own,
                _ => return malformed(),
            };
            let counted = Box::new(Counted::of(text)?);
            let filled = Count {
                size: own.size,
                words: counted.lengths.len() as u64,
                longest: counted.longest.as_ptr(),
                lengths: counted.lengths.as_ptr(),
                length_count: counted.lengths.len(),
                shortest: counted.shortest.as_ptr(),
                storage: Box::into_raw(counted).cast(),
            };
            write_sized(into, &filled);
            Ok(())
        })
    }
}

/// An element of an array has no `size` and never grows, so it is read and written whole.
unsafe extern "C" fn add(_: *mut c_void, weights: *const Weight, weight_count: usize, sum: *mut Weight) -> Status {
    unsafe {
        answer(null_mut(), FAULT, || {
            let weights = match (weights.is_null(), weight_count) {
                (_, 0) => &[],
                (true, _) => return malformed(),
                (false, _) => std::slice::from_raw_parts(weights, weight_count),
            };
            let mut total = Weight { narrow: 0, wide: 0, negative: 0, real: 0.0, place: 0, name: null() };
            for weight in weights {
                total.narrow = total.narrow.wrapping_add(weight.narrow);
                total.wide = total.wide.wrapping_add(weight.wide);
                total.negative = total.negative.wrapping_add(weight.negative);
                total.real += weight.real;
                total.place = total.place.wrapping_add(weight.place);
                total.name = weight.name;
            }
            fill(sum, total)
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
            fill(narrow_raised, narrow.wrapping_add(1))?;
            fill(wide_raised, wide.wrapping_add(1))?;
            fill(negative_raised, negative.wrapping_add(1))?;
            fill(real_raised, real + 1.0)?;
            fill(place_raised, place.wrapping_add(1))
        })
    }
}

unsafe extern "C" fn name_order(_: *mut c_void, order: u32, name: *mut *const c_char) -> Status {
    unsafe {
        answer(null_mut(), FAULT, || {
            let found = match order {
                1 => c"ascending",
                2 => c"descending",
                _ => return Err(Failure::Status(NONE)),
            };
            fill(name, found.as_ptr())
        })
    }
}

unsafe extern "C" fn begins(_: *mut c_void, text: *const c_char, part: *const c_char, into: *mut u32) -> Status {
    unsafe { answer(null_mut(), FAULT, || fill(into, bytes(text)?.starts_with(bytes(part)?).into())) }
}

unsafe extern "C" fn ends(_: *mut c_void, text: *const c_char, part: *const c_char, into: *mut u32) -> Status {
    unsafe { answer(null_mut(), FAULT, || fill(into, bytes(text)?.ends_with(bytes(part)?).into())) }
}

/// A place past the end panics here on purpose, to show that a panic inside becomes a refusal outside.
unsafe extern "C" fn letter(
    _: *mut c_void,
    text: *const c_char,
    at: u64,
    letter: *mut u32,
    refusal: *mut Refusal,
) -> Status {
    let past_the_end = Failure::Refused(c"the text ends before that place", c"ask for a place inside the text");
    unsafe { answer(refusal, past_the_end, || fill(letter, bytes(text)?[at as usize].into())) }
}

fn heard(status: Status) -> Outcome {
    if status == OK { Ok(()) } else { Err(Failure::Status(status)) }
}

/// The listener's `size` says which functions it has: one it was built without is `None` in our copy, and not called.
unsafe extern "C" fn tell(_: *mut c_void, text: *const c_char, listener: *const Listener, told: *mut u64) -> Status {
    unsafe {
        answer(null_mut(), FAULT, || {
            let text = bytes(text)?;
            let Some(Listener { context, hear: Some(hear), finish, .. }) = read_sized(listener) else {
                return malformed();
            };
            let mut words = 0;
            for word in words_of(text) {
                heard(hear(context, owned(word).as_ptr(), words))?;
                words += 1;
            }
            if let Some(finish) = finish {
                heard(finish(context, words))?;
            }
            fill(told, words)
        })
    }
}

/// Frees what the answer holds and leaves it empty, its `size` kept; nothing for NULL or an empty one.
unsafe extern "C" fn release_count(_: *mut c_void, count: *mut Count) {
    quietly(|| unsafe {
        let Some(own) = read_sized(count) else {
            return;
        };
        if !own.storage.is_null() {
            drop(Box::from_raw(own.storage.cast::<Counted>()));
        }
        write_sized(
            count,
            &Count {
                size: own.size,
                words: 0,
                longest: null(),
                lengths: null(),
                length_count: 0,
                storage: null_mut(),
                shortest: null(),
            },
        );
    });
}

/// A refusal's texts are constants, so there is nothing to free.
unsafe extern "C" fn release_refusal(_: *mut c_void, refusal: *mut Refusal) {
    quietly(|| unsafe {
        if let Some(own) = read_sized(refusal) {
            write_sized(refusal, &Refusal { size: own.size, detail: null(), fix: null(), storage: null_mut() });
        }
    });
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
