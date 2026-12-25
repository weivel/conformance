//! The words service as an author in Zig writes it: the table, and the text that describes it, carried inside.
//! A panic in Zig ends the program and cannot be caught, so every fault here is answered as a status, and every
//! pointer a caller hands in may be null.

const std = @import("std");
const sized = @import("sized.zig");
const table = @import("table.zig");

const Status = table.Status;
const Text = table.Text;
const words_count = table.words_count;
const words_listener = table.words_listener;
const words_refusal = table.words_refusal;
const words_weight = table.words_weight;

const allocator = std.heap.page_allocator;
const contracts: [:0]const u8 = @embedFile("words.contracts");

/// Refuses with a reason; a refusal below its first shape, or still holding one, is a malformed call.
fn refuse(refusal: ?*words_refusal, detail: Text, fix: Text) Status {
    const into = refusal orelse return .refused;
    var own = sized.read(words_refusal, "storage", into) orelse return .malformed;
    if (own.detail != null) return .malformed;
    own.detail = detail;
    own.fix = fix;
    sized.write(words_refusal, into, own);
    return .refused;
}

fn wordsOf(text: Text) std.mem.TokenIterator(u8, .scalar) {
    return std.mem.tokenizeScalar(u8, std.mem.span(text), ' ');
}

/// What an answered count points into, freed by its release.
const Counted = struct {
    lengths: []u32,
    longest: [:0]u8,
    shortest: [:0]u8,

    fn make(text: Text, words: usize) !*Counted {
        const counted = try allocator.create(Counted);
        errdefer allocator.destroy(counted);
        counted.lengths = try allocator.alloc(u32, words);
        errdefer allocator.free(counted.lengths);
        var left = wordsOf(text);
        var longest: []const u8 = left.peek().?;
        var shortest = longest;
        for (counted.lengths) |*length| {
            const word = left.next().?;
            length.* = @intCast(word.len);
            if (word.len > longest.len) longest = word;
            if (word.len < shortest.len) shortest = word;
        }
        counted.longest = try allocator.dupeSentinel(u8, longest, 0);
        errdefer allocator.free(counted.longest);
        counted.shortest = try allocator.dupeSentinel(u8, shortest, 0);
        return counted;
    }

    fn free(counted: *Counted) void {
        allocator.free(counted.lengths);
        allocator.free(counted.longest);
        allocator.free(counted.shortest);
        allocator.destroy(counted);
    }
};

fn count(_: ?*anyopaque, text: ?Text, answer: ?*words_count, refusal: ?*words_refusal) callconv(.c) Status {
    const given = text orelse return .malformed;
    const into = answer orelse return .malformed;
    var own = sized.read(words_count, "storage", into) orelse return .malformed;
    if (own.storage != null) return .malformed;
    var words: usize = 0;
    var left = wordsOf(given);
    while (left.next()) |_| words += 1;
    if (words == 0) return refuse(refusal, "the text holds no word", "hand in a text with a word");
    const counted = Counted.make(given, words) catch return .out_of_memory;
    own.words = words;
    own.longest = counted.longest.ptr;
    own.lengths = counted.lengths.ptr;
    own.length_count = words;
    own.storage = counted;
    own.shortest = counted.shortest.ptr;
    sized.write(words_count, into, own);
    return .ok;
}

/// An element of an array has no `size` and never grows, so it is read and written whole.
fn add(_: ?*anyopaque, weights: ?[*]const words_weight, weight_count: usize, sum: ?*words_weight) callconv(.c) Status {
    const into = sum orelse return .malformed;
    if (weights == null and weight_count > 0) return .malformed;
    into.* = std.mem.zeroes(words_weight);
    const given = weights orelse return .ok;
    for (given[0..weight_count]) |weight| {
        into.narrow +%= weight.narrow;
        into.wide +%= weight.wide;
        into.negative +%= weight.negative;
        into.real += weight.real;
        into.place +%= weight.place;
        into.name = weight.name;
    }
    return .ok;
}

fn raise(
    _: ?*anyopaque,
    narrow: u32,
    wide: u64,
    negative: i64,
    real: f64,
    place: usize,
    narrow_raised: ?*u32,
    wide_raised: ?*u64,
    negative_raised: ?*i64,
    real_raised: ?*f64,
    place_raised: ?*usize,
) callconv(.c) Status {
    (narrow_raised orelse return .malformed).* = narrow +% 1;
    (wide_raised orelse return .malformed).* = wide +% 1;
    (negative_raised orelse return .malformed).* = negative +% 1;
    (real_raised orelse return .malformed).* = real + 1;
    (place_raised orelse return .malformed).* = place +% 1;
    return .ok;
}

fn nameOrder(_: ?*anyopaque, order: u32, name: ?*?Text) callconv(.c) Status {
    const into = name orelse return .malformed;
    into.* = switch (order) {
        1 => "ascending",
        2 => "descending",
        else => return .none,
    };
    return .ok;
}

fn begins(_: ?*anyopaque, text: ?Text, part: ?Text, answer: ?*u32) callconv(.c) Status {
    const whole = std.mem.span(text orelse return .malformed);
    const wanted = std.mem.span(part orelse return .malformed);
    const into = answer orelse return .malformed;
    into.* = @intFromBool(std.mem.startsWith(u8, whole, wanted));
    return .ok;
}

fn ends(_: ?*anyopaque, text: ?Text, part: ?Text, answer: ?*u32) callconv(.c) Status {
    const whole = std.mem.span(text orelse return .malformed);
    const wanted = std.mem.span(part orelse return .malformed);
    const into = answer orelse return .malformed;
    into.* = @intFromBool(std.mem.endsWith(u8, whole, wanted));
    return .ok;
}

fn letterAt(_: ?*anyopaque, text: ?Text, at: u64, letter: ?*u32, refusal: ?*words_refusal) callconv(.c) Status {
    const bytes = std.mem.span(text orelse return .malformed);
    const into = letter orelse return .malformed;
    if (at >= bytes.len) return refuse(refusal, "the text ends before that place", "ask for a place inside the text");
    into.* = bytes[@intCast(at)];
    return .ok;
}

/// The listener's `size` says which functions it has: one it was built without is null in our copy, and not called.
fn tell(_: ?*anyopaque, text: ?Text, listener: ?*const words_listener, told: ?*u64) callconv(.c) Status {
    const given = text orelse return .malformed;
    const own = sized.read(words_listener, "hear", listener orelse return .malformed) orelse return .malformed;
    const hear = own.hear orelse return .malformed;
    const into = told orelse return .malformed;
    var heard: u64 = 0;
    var left = wordsOf(given);
    while (left.next()) |found| {
        const word = allocator.dupeSentinel(u8, found, 0) catch return .out_of_memory;
        defer allocator.free(word);
        const status = hear(own.context, word.ptr, heard);
        if (status != .ok) return status;
        heard += 1;
    }
    if (own.finish) |finish| {
        const status = finish(own.context, heard);
        if (status != .ok) return status;
    }
    into.* = heard;
    return .ok;
}

/// Frees what the answer holds and leaves it empty, its `size` kept; nothing for null or an empty one.
fn releaseCount(_: ?*anyopaque, answer: ?*words_count) callconv(.c) void {
    const into = answer orelse return;
    const own = sized.read(words_count, "storage", into) orelse return;
    if (own.storage) |storage| {
        const counted: *Counted = @ptrCast(@alignCast(storage));
        counted.free();
    }
    sized.write(words_count, into, std.mem.zeroes(words_count));
}

/// A refusal's texts are constants, so there is nothing to free.
fn releaseRefusal(_: ?*anyopaque, refusal: ?*words_refusal) callconv(.c) void {
    const into = refusal orelse return;
    if (sized.read(words_refusal, "storage", into) != null) {
        sized.write(words_refusal, into, std.mem.zeroes(words_refusal));
    }
}

const words_table: table.words_table = .{
    .size = @sizeOf(table.words_table),
    .context = null,
    .count = count,
    .add = add,
    .raise = raise,
    .name_order = nameOrder,
    .begins = begins,
    .ends = ends,
    .letter = letterAt,
    .tell = tell,
    .release_count = releaseCount,
    .release_refusal = releaseRefusal,
};

export fn words_contracts() Text {
    return contracts.ptr;
}

export fn words_table_of() *const anyopaque {
    return &words_table;
}
