//! The words service as an author in Zig writes it: the table, and the text that describes it, carried inside.
//! A panic in Zig ends the program and cannot be caught, so every fault here is answered as a status.

const std = @import("std");
const table = @import("table.zig");

const Status = table.Status;
const Text = table.Text;
const words_count = table.words_count;
const words_refusal = table.words_refusal;
const words_weight = table.words_weight;

const allocator = std.heap.page_allocator;
const contracts: [:0]const u8 = @embedFile("words.contracts");

fn refuse(refusal: ?*words_refusal, detail: Text, fix: Text) Status {
    if (refusal) |into| {
        if (into.size >= @sizeOf(words_refusal)) {
            into.detail = detail;
            into.fix = fix;
        }
    }
    return .refused;
}

fn wordsOf(text: Text) std.mem.TokenIterator(u8, .scalar) {
    return std.mem.tokenizeScalar(u8, std.mem.span(text), ' ');
}

/// What an answered count points into, freed by its release.
const Counted = struct {
    lengths: []u32,
    longest: [:0]u8,

    fn make(text: Text, words: usize) !*Counted {
        const counted = try allocator.create(Counted);
        errdefer allocator.destroy(counted);
        counted.lengths = try allocator.alloc(u32, words);
        errdefer allocator.free(counted.lengths);
        var longest: []const u8 = "";
        var left = wordsOf(text);
        for (counted.lengths) |*length| {
            const word = left.next().?;
            length.* = @intCast(word.len);
            if (word.len > longest.len) longest = word;
        }
        counted.longest = try allocator.dupeSentinel(u8, longest, 0);
        return counted;
    }

    fn free(counted: *Counted) void {
        allocator.free(counted.lengths);
        allocator.free(counted.longest);
        allocator.destroy(counted);
    }
};

fn count(_: ?*anyopaque, text: Text, answer: *words_count, refusal: ?*words_refusal) callconv(.c) Status {
    var words: usize = 0;
    var left = wordsOf(text);
    while (left.next()) |_| words += 1;
    if (words == 0) return refuse(refusal, "the text holds no word", "hand in a text with a word");
    if (answer.size < @sizeOf(words_count)) return .malformed;
    const counted = Counted.make(text, words) catch return .out_of_memory;
    answer.words = words;
    answer.longest = counted.longest.ptr;
    answer.lengths = counted.lengths.ptr;
    answer.length_count = words;
    answer.storage = counted;
    return .ok;
}

fn add(_: ?*anyopaque, weights: ?[*]const words_weight, weight_count: usize, sum: *words_weight) callconv(.c) Status {
    sum.* = .{ .narrow = 0, .wide = 0, .negative = 0, .real = 0, .place = 0, .name = null };
    const given = weights orelse return .ok;
    for (given[0..weight_count]) |weight| {
        sum.narrow +%= weight.narrow;
        sum.wide +%= weight.wide;
        sum.negative +%= weight.negative;
        sum.real += weight.real;
        sum.place +%= weight.place;
        sum.name = weight.name;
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
    narrow_raised: *u32,
    wide_raised: *u64,
    negative_raised: *i64,
    real_raised: *f64,
    place_raised: *usize,
) callconv(.c) Status {
    narrow_raised.* = narrow +% 1;
    wide_raised.* = wide +% 1;
    negative_raised.* = negative +% 1;
    real_raised.* = real + 1;
    place_raised.* = place +% 1;
    return .ok;
}

fn nameOrder(_: ?*anyopaque, order: u32, name: *?Text) callconv(.c) Status {
    name.* = switch (order) {
        1 => "ascending",
        2 => "descending",
        else => return .none,
    };
    return .ok;
}

fn begins(_: ?*anyopaque, text: Text, part: Text, answer: *u32) callconv(.c) Status {
    answer.* = @intFromBool(std.mem.startsWith(u8, std.mem.span(text), std.mem.span(part)));
    return .ok;
}

fn ends(_: ?*anyopaque, text: Text, part: Text, answer: *u32) callconv(.c) Status {
    answer.* = @intFromBool(std.mem.endsWith(u8, std.mem.span(text), std.mem.span(part)));
    return .ok;
}

fn letterAt(_: ?*anyopaque, text: Text, at: u64, letter: *u32, refusal: ?*words_refusal) callconv(.c) Status {
    const bytes = std.mem.span(text);
    if (at >= bytes.len) return refuse(refusal, "the text ends before that place", "ask for a place inside the text");
    letter.* = bytes[@intCast(at)];
    return .ok;
}

fn tell(_: ?*anyopaque, text: Text, listener: *const table.words_listener, told: *u64) callconv(.c) Status {
    told.* = 0;
    var left = wordsOf(text);
    while (left.next()) |found| {
        const word = allocator.dupeSentinel(u8, found, 0) catch return .out_of_memory;
        defer allocator.free(word);
        const status = listener.hear(listener.context, word.ptr, told.*);
        if (status != .ok) return status;
        told.* += 1;
    }
    return .ok;
}

fn releaseCount(_: ?*anyopaque, answer: *words_count) callconv(.c) void {
    if (answer.storage) |storage| {
        const counted: *Counted = @ptrCast(@alignCast(storage));
        counted.free();
    }
    answer.* = .{
        .size = @sizeOf(words_count),
        .words = 0,
        .longest = null,
        .lengths = null,
        .length_count = 0,
        .storage = null,
    };
}

/// A refusal's texts are constants, so there is nothing to free.
fn releaseRefusal(_: ?*anyopaque, refusal: *words_refusal) callconv(.c) void {
    refusal.* = .{ .size = @sizeOf(words_refusal), .detail = null, .fix = null, .storage = null };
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
