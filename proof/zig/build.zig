const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    const library = b.createModule(.{
        .root_source_file = b.path("src/words.zig"),
        .target = target,
        .optimize = optimize,
    });
    library.addAnonymousImport("words.contracts", .{ .root_source_file = b.path("../words.contracts") });
    b.installArtifact(b.addLibrary(.{ .name = "words", .linkage = .dynamic, .root_module = library }));

    const layout = b.createModule(.{
        .root_source_file = b.path("src/layout.zig"),
        .target = target,
        .optimize = optimize,
    });
    b.installArtifact(b.addExecutable(.{ .name = "words_layout", .root_module = layout }));
}
