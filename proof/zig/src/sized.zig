//! The caller's structs, which may be shorter or longer than ours: their leading `size` says how much of them there is.
//! They are read and written as bytes, as far as they go, and never as a whole struct of ours.

const std = @import("std");

/// The size the caller's struct states, null for one that ends before `last`, the last member of its first shape.
fn sizeHeld(comptime T: type, comptime last: []const u8, callers: *const T) ?usize {
    const size: usize = @as(*const u32, @ptrCast(callers)).*;
    const first_shape = @offsetOf(T, last) + @sizeOf(@FieldType(T, last));
    return if (size >= first_shape) size else null;
}

/// The caller's struct as ours, everything the caller does not have being zero; null for one below its first shape.
pub fn read(comptime T: type, comptime last: []const u8, callers: *const T) ?T {
    const held = sizeHeld(T, last, callers) orelse return null;
    var own = std.mem.zeroes(T);
    const shared = @min(held, @sizeOf(T));
    const from: [*]const u8 = @ptrCast(callers);
    @memcpy(std.mem.asBytes(&own)[0..shared], from[0..shared]);
    return own;
}

/// Fills what the caller has of the struct, but its `size`, and zeroes what the caller has beyond ours. The struct was
/// read before, so its `size` was looked at.
pub fn write(comptime T: type, callers: *T, own: T) void {
    const held: usize = @as(*const u32, @ptrCast(callers)).*;
    const shared = @min(held, @sizeOf(T));
    const to: [*]u8 = @ptrCast(callers);
    const start = @sizeOf(u32);
    @memcpy(to[start..shared], std.mem.asBytes(&own)[start..shared]);
    @memset(to[shared..held], 0);
}
