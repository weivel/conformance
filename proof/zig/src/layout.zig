//! Prints where this library's compiler put each member and function, as `weivel-library layout` writes them.

const std = @import("std");
const table = @import("table.zig");

fn isFunction(comptime T: type) bool {
    return switch (@typeInfo(T)) {
        .optional => |optional| isFunction(optional.child),
        .pointer => |pointer| @typeInfo(pointer.child) == .@"fn",
        else => false,
    };
}

fn printStruct(writer: *std.Io.Writer, comptime name: []const u8) !void {
    const T = @field(table, name);
    try writer.print("struct {s} {d}\n", .{ name, @sizeOf(T) });
    const members = @typeInfo(T).@"struct";
    inline for (members.field_names, members.field_types) |member, Member| {
        const offset = @offsetOf(T, member);
        if (comptime isFunction(Member)) {
            try writer.print("operation {s} {s} {d}\n", .{ name, member, offset });
        } else {
            try writer.print("member {s} {s} {d} {d}\n", .{ name, member, offset, @sizeOf(Member) });
        }
    }
}

pub fn main(init: std.process.Init) !void {
    var buffer: [1024]u8 = undefined;
    var stdout: std.Io.File.Writer = .init(.stdout(), init.io, &buffer);
    const writer = &stdout.interface;
    try printStruct(writer, "words_count");
    try printStruct(writer, "words_weight");
    try printStruct(writer, "words_refusal");
    try printStruct(writer, "words_table");
    try printStruct(writer, "words_listener");
    try writer.flush();
}
