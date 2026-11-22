const std = @import("std");

pub fn build(b: *std.Build) void {
    const target = b.standardTargetOptions(.{});
    const optimize = b.standardOptimizeOption(.{});

    const zid = b.dependency("zid", .{ .target = target, .optimize = optimize });

    // `zig build` installs zig-out/lib/libzid.a and zig-out/include/zid.h.
    // The header is the single source of truth: it is translated into the
    // `zid_h` module, and src/c_api.zig builds its id profile from it and
    // checks its sizes against it at compile time.
    const zid_h = b.addTranslateC(.{
        .root_source_file = b.path("include/zid.h"),
        .target = target,
        .optimize = optimize,
    });
    const c_api_module = b.createModule(.{
        .root_source_file = b.path("src/c_api.zig"),
        .target = target,
        .optimize = optimize,
    });
    c_api_module.addImport("zid", zid.module("zid"));
    c_api_module.addImport("zid_h", zid_h.createModule());

    const libzid = b.addLibrary(.{
        .linkage = .static,
        .name = "zid",
        .root_module = c_api_module,
    });
    b.installArtifact(libzid);
    b.getInstallStep().dependOn(&b.addInstallHeaderFile(b.path("include/zid.h"), "zid.h").step);

    // Compiles the library without running anything, for targets CI can't
    // execute (including 32-bit, where the atomic functions are stubs).
    b.step("check", "Compile the C library").dependOn(&libzid.step);

    const test_step = b.step("test", "Build and run every example's checks");

    // examples/c/main.c exercises every C function, including the NULL and
    // bad-input paths.
    const run_c = addExample(b, target, optimize, libzid, "zid-c-example", "examples/c/main.c", false);
    test_step.dependOn(&run_c.step);
    b.step("run", "The C API from C: every function, including bad inputs").dependOn(&run_c.step);

    // The header from C++: its extern "C" guards and alignas.
    const run_cpp = addExample(b, target, optimize, libzid, "zid-cpp-example", "examples/cpp/main.cpp", true);
    test_step.dependOn(&run_cpp.step);

    // One atomic generator shared by pthreads; Windows has no pthreads.
    if (target.result.os.tag != .windows) {
        const run_threads = addExample(b, target, optimize, libzid, "zid-c-threads", "examples/c_threads/main.c", false);
        test_step.dependOn(&run_threads.step);
    }

    // examples/standalone: a plain C build against the *installed* header and
    // library, the way an outside project uses them (its Makefile shows the
    // same with any `cc`). Only for native builds, where the result can run.
    if (target.query.isNative() and target.result.os.tag != .windows) {
        const cc = b.addSystemCommand(&.{ b.graph.zig_exe, "cc", "-std=c11", "-Wall", "-Wextra", "-Werror" });
        cc.addArg(b.fmt("-I{s}", .{b.getInstallPath(.header, "")}));
        cc.addFileArg(b.path("examples/standalone/main.c"));
        cc.addArg(b.getInstallPath(.lib, "libzid.a"));
        cc.addArg("-o");
        const standalone = cc.addOutputFileArg("standalone");
        cc.step.dependOn(b.getInstallStep());
        // Share the build's caches instead of making new ones in the cwd.
        if (b.cache_root.path) |path| cc.setEnvironmentVariable("ZIG_LOCAL_CACHE_DIR", path);
        if (b.graph.global_cache_root.path) |path| cc.setEnvironmentVariable("ZIG_GLOBAL_CACHE_DIR", path);

        const run_standalone = std.Build.Step.Run.create(b, "run standalone");
        run_standalone.addFileArg(standalone);
        test_step.dependOn(&run_standalone.step);
    }
}

/// A C or C++ example linked against libzid, returned as a run step.
fn addExample(
    b: *std.Build,
    target: std.Build.ResolvedTarget,
    optimize: std.builtin.OptimizeMode,
    libzid: *std.Build.Step.Compile,
    name: []const u8,
    source: []const u8,
    cpp: bool,
) *std.Build.Step.Run {
    const exe = b.addExecutable(.{
        .name = name,
        .root_module = b.createModule(.{
            .target = target,
            .optimize = optimize,
            .link_libc = true,
            .link_libcpp = cpp,
        }),
    });
    const flags: []const []const u8 = if (cpp)
        &.{ "-std=c++17", "-Wall", "-Wextra", "-Werror" }
    else
        &.{ "-std=c11", "-Wall", "-Wextra", "-Werror" };
    exe.root_module.addCSourceFile(.{ .file = b.path(source), .flags = flags });
    exe.root_module.addIncludePath(b.path("include"));
    exe.root_module.linkLibrary(libzid);
    return b.addRunArtifact(exe);
}
