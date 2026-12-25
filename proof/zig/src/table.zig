//! The structs of the words service, laid out as `words.contracts` says.

pub const Text = [*:0]const u8;

pub const Status = enum(u32) { ok = 0, none = 1, malformed = 2, refused = 3, out_of_memory = 4, _ };

pub const words_count = extern struct {
    size: u32,
    words: u64,
    longest: ?Text,
    lengths: ?[*]const u32,
    length_count: usize,
    storage: ?*anyopaque,
    shortest: ?Text,
};

pub const words_weight = extern struct {
    narrow: u32,
    wide: u64,
    negative: i64,
    real: f64,
    place: usize,
    name: ?Text,
};

pub const words_refusal = extern struct {
    size: u32,
    detail: ?Text,
    fix: ?Text,
    storage: ?*anyopaque,
};

pub const words_listener = extern struct {
    size: u32,
    context: ?*anyopaque,
    hear: ?*const fn (?*anyopaque, Text, u64) callconv(.c) Status,
    finish: ?*const fn (?*anyopaque, u64) callconv(.c) Status,
};

const Compare = fn (?*anyopaque, ?Text, ?Text, ?*u32) callconv(.c) Status;

pub const words_table = extern struct {
    size: u32,
    context: ?*anyopaque,
    count: *const fn (?*anyopaque, ?Text, ?*words_count, ?*words_refusal) callconv(.c) Status,
    add: *const fn (?*anyopaque, ?[*]const words_weight, usize, ?*words_weight) callconv(.c) Status,
    raise: *const fn (
        ?*anyopaque,
        u32,
        u64,
        i64,
        f64,
        usize,
        ?*u32,
        ?*u64,
        ?*i64,
        ?*f64,
        ?*usize,
    ) callconv(.c) Status,
    name_order: *const fn (?*anyopaque, u32, ?*?Text) callconv(.c) Status,
    begins: *const Compare,
    ends: *const Compare,
    letter: *const fn (?*anyopaque, ?Text, u64, ?*u32, ?*words_refusal) callconv(.c) Status,
    tell: *const fn (?*anyopaque, ?Text, ?*const words_listener, ?*u64) callconv(.c) Status,
    release_count: *const fn (?*anyopaque, ?*words_count) callconv(.c) void,
    release_refusal: *const fn (?*anyopaque, ?*words_refusal) callconv(.c) void,
};
