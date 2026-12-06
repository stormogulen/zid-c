//! C ABI for zid: one fixed OrderedId profile, generators in caller-owned
//! storage, integer error codes.
//!
//! `include/zid.h` is the single source of truth. build.zig translates it
//! into the `zid_h` module, the id profile below is built from its
//! constants, and the comptime checks fail the build if the header's
//! sizes or lengths stop matching the Zig side.
//!
//! Boundary rules:
//!
//! - Signatures use only C types from the header and optional pointers,
//!   and every pointer is checked for NULL before use.
//! - No error unions cross the boundary: every error becomes a code.
//! - One deliberate exception: zid's always-on "ids strictly increase"
//!   check still panics: it invokes Zig's panic handler, which aborts
//!   the process by default. Continuing would hand the caller a
//!   duplicate id, which is worse than stopping.

const std = @import("std");
const zid = @import("zid");
const h = @import("zid_h");

// -- the profile

/// The id type every C caller gets, built from the header's constants so
/// the two can't disagree.
pub const Id = zid.OrderedId(.{
    .timestamp_bits = h.ZID_TIMESTAMP_BITS,
    .node_bits = h.ZID_NODE_BITS,
    .sequence_bits = h.ZID_SEQUENCE_BITS,
    .tag = struct {},
    .epoch = .fromUnixMillis(h.ZID_EPOCH_UNIX_MILLIS),
    .name = "zid",
});

/// Every generator reads this one clock. A generator holds a pointer to
/// its clock, and C copies structs freely, so a clock stored inside the
/// generator's storage would leave a pointer into whatever the C caller
/// last copied it from. A process-wide clock never moves.
const Clock = zid.MonotonicClock;

const SingleGen = zid.Generator(Id, Clock);
/// `void` on 32-bit targets, where AtomicGenerator is a compile error by
/// design; the atomic functions return ZID_ERR_UNSUPPORTED there.
const AtomicGen = if (zid.atomic_generator_supported) zid.AtomicGenerator(Id, Clock) else void;

comptime {
    if (std.math.maxInt(Id.Node) != h.ZID_NODE_MAX) {
        @compileError("zid.h: ZID_NODE_MAX doesn't match ZID_NODE_BITS");
    }
    if (Id.encoded_len != h.ZID_STR_LEN) {
        @compileError(std.fmt.comptimePrint("zid.h: ZID_STR_LEN is {d}, but ids encode to {d} characters", .{ h.ZID_STR_LEN, Id.encoded_len }));
    }
    if (@bitSizeOf(Id.Node) > 16 or @bitSizeOf(Id.Sequence) > 16) {
        @compileError("zid.h: zid_parts_t's uint16_t node and sequence are too narrow for the profile");
    }
    checkFits(SingleGen, h.zid_generator_t, "zid_generator_t");
    if (zid.atomic_generator_supported) checkFits(AtomicGen, h.zid_atomic_generator_t, "zid_atomic_generator_t");
}

/// The header's opaque storage must hold the generator, aligned.
fn checkFits(comptime Generator: type, comptime Storage: type, comptime name: []const u8) void {
    if (@sizeOf(Generator) > @sizeOf(Storage)) {
        @compileError(std.fmt.comptimePrint("zid.h: {s} is {d} bytes, the generator needs {d}", .{ name, @sizeOf(Storage), @sizeOf(Generator) }));
    }
    if (@alignOf(Generator) > @alignOf(Storage)) {
        @compileError(std.fmt.comptimePrint("zid.h: {s} is aligned to {d}, the generator needs {d}", .{ name, @alignOf(Storage), @alignOf(Generator) }));
    }
}

// -- the process clock

// A library has no `main` to hand it an `Io`, so it keeps a statically
// initialized one, as std itself does for debug output. It is only used
// to read clocks. In the inspected std.Io.Threaded implementation,
// nowPosix and the corresponding platform implementations discard their
// userdata and use stateless platform clock calls; concurrent reads
// therefore do not access mutable Threaded state. This documents an
// implementation detail of the inspected std implementation, not a
// guarantee of the std.Io interface.
var process_io: std.Io.Threaded = .init_single_threaded;
var process_clock: ?Clock = null;

const ClockState = enum(u8) { unset, initializing, ready };
var clock_state: std.atomic.Value(ClockState) = .init(.unset);

/// The process clock, initialized on first use. Thread-safe: the first
/// caller anchors it; anyone arriving meanwhile waits until it is ready.
fn processClock() *Clock {
    if (clock_state.load(.acquire) != .ready) {
        if (clock_state.cmpxchgStrong(.unset, .initializing, .acquire, .acquire) == null) {
            process_clock = Clock.init(process_io.io());
            clock_state.store(.ready, .release);
        } else {
            while (clock_state.load(.acquire) != .ready) std.atomic.spinLoopHint();
        }
    }
    return &process_clock.?;
}

// -- version

export fn zid_abi_version() c_int {
    return h.ZID_ABI_VERSION;
}

// -- generators

fn nodeFrom(node: u16) ?Id.Node {
    return std.math.cast(Id.Node, node);
}

fn nextErrorCode(err: zid.NextError) c_int {
    return switch (err) {
        error.ClockMovedBackwards => h.ZID_ERR_CLOCK_MOVED_BACKWARDS,
        error.SequenceExhausted => h.ZID_ERR_SEQUENCE_EXHAUSTED,
        error.BeforeEpoch => h.ZID_ERR_BEFORE_EPOCH,
        error.TimestampOverflow => h.ZID_ERR_TIMESTAMP_OVERFLOW,
    };
}

fn singleGen(storage: *h.zid_generator_t) *SingleGen {
    return @ptrCast(@alignCast(storage));
}

export fn zid_generator_init(storage: ?*h.zid_generator_t, node: u16) c_int {
    const gen = singleGen(storage orelse return h.ZID_ERR_INVALID_ARG);
    const typed_node = nodeFrom(node) orelse return h.ZID_ERR_INVALID_NODE;
    gen.* = .init(.{ .clock = processClock(), .node = typed_node });
    return h.ZID_OK;
}

export fn zid_generator_init_after(storage: ?*h.zid_generator_t, node: u16, last_id: u64) c_int {
    const gen = singleGen(storage orelse return h.ZID_ERR_INVALID_ARG);
    const typed_node = nodeFrom(node) orelse return h.ZID_ERR_INVALID_NODE;
    const last = Id.fromRaw(last_id) catch return h.ZID_ERR_RESERVED_BITS_SET;
    gen.* = SingleGen.initAfter(.{ .clock = processClock(), .node = typed_node }, last) catch |err| switch (err) {
        error.NodeMismatch => return h.ZID_ERR_NODE_MISMATCH,
    };
    return h.ZID_OK;
}

export fn zid_generator_next(storage: ?*h.zid_generator_t, out_id: ?*u64) c_int {
    const gen = singleGen(storage orelse return h.ZID_ERR_INVALID_ARG);
    const out = out_id orelse return h.ZID_ERR_INVALID_ARG;
    out.* = (gen.next() catch |err| return nextErrorCode(err)).raw();
    return h.ZID_OK;
}

export fn zid_atomic_supported() c_int {
    return @intFromBool(zid.atomic_generator_supported);
}

export fn zid_atomic_generator_init(storage: ?*h.zid_atomic_generator_t, node: u16) c_int {
    if (comptime !zid.atomic_generator_supported) return h.ZID_ERR_UNSUPPORTED;
    const gen: *AtomicGen = @ptrCast(@alignCast(storage orelse return h.ZID_ERR_INVALID_ARG));
    const typed_node = nodeFrom(node) orelse return h.ZID_ERR_INVALID_NODE;
    gen.* = .init(.{ .clock = processClock(), .node = typed_node });
    return h.ZID_OK;
}

export fn zid_atomic_generator_next(storage: ?*h.zid_atomic_generator_t, out_id: ?*u64) c_int {
    if (comptime !zid.atomic_generator_supported) return h.ZID_ERR_UNSUPPORTED;
    const gen: *AtomicGen = @ptrCast(@alignCast(storage orelse return h.ZID_ERR_INVALID_ARG));
    const out = out_id orelse return h.ZID_ERR_INVALID_ARG;
    out.* = (gen.next() catch |err| return nextErrorCode(err)).raw();
    return h.ZID_OK;
}

// -- ids

export fn zid_to_string(id: u64, buf: ?[*]u8, buf_len: usize) c_int {
    const out = buf orelse return h.ZID_ERR_INVALID_ARG;
    if (buf_len < h.ZID_STR_BUFFER_SIZE) return h.ZID_ERR_INVALID_LENGTH;
    const checked = Id.fromRaw(id) catch return h.ZID_ERR_RESERVED_BITS_SET;
    out[0..Id.encoded_len].* = checked.toString();
    out[Id.encoded_len] = 0;
    return h.ZID_OK;
}

export fn zid_parse(str: ?[*]const u8, len: usize, out_id: ?*u64) c_int {
    const out = out_id orelse return h.ZID_ERR_INVALID_ARG;
    // Length first: (NULL, 0) is a common C idiom, and it is a wrong length,
    // not a bad pointer. Slicing a NULL pointer, even to 0 bytes, never happens.
    if (len != Id.encoded_len) return h.ZID_ERR_INVALID_LENGTH;
    const text = str orelse return h.ZID_ERR_INVALID_ARG;
    const id = Id.parse(text[0..len]) catch |err| return switch (err) {
        error.InvalidLength => h.ZID_ERR_INVALID_LENGTH,
        error.InvalidCharacter => h.ZID_ERR_INVALID_CHARACTER,
        error.ValueTooLarge => h.ZID_ERR_VALUE_TOO_LARGE,
        error.ReservedBitsSet => h.ZID_ERR_RESERVED_BITS_SET,
    };
    out.* = id.raw();
    return h.ZID_OK;
}

export fn zid_unpack(id: u64, out_parts: ?*h.zid_parts_t) c_int {
    const out = out_parts orelse return h.ZID_ERR_INVALID_ARG;
    const checked = Id.fromRaw(id) catch return h.ZID_ERR_RESERVED_BITS_SET;
    const parts = checked.decode();
    out.* = .{
        .timestamp_millis = checked.unixMillis(),
        .node = parts.node,
        .sequence = parts.sequence,
    };
    return h.ZID_OK;
}
