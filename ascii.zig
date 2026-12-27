// SPDX-License-Identifier: ISC

const std = @import("std");
const width = 16;
const Bytes = @Vector(width, u8);

fn firstNonprintable(data: *const [width]u8) ?usize {
    const bytes: Bytes = data.*;
    const shifted = bytes -% @as(Bytes, @splat(0x20));
    if (std.simd.firstTrue(shifted > @as(Bytes, @splat(0x7e - 0x20)))) |offset|
        return offset;
    return null;
}

// Stop before any control, DEL or UTF-8 byte. C limits len to the row.
export fn ascii_prefix(data: [*]const u8, len: usize) usize {
    var i: usize = 0;
    while (len - i >= width) : (i += width) {
        if (firstNonprintable(data[i..][0..width])) |offset|
            return i + offset;
    }
    if (i != 0) {
        // The last vector may overlap bytes already checked above.
        if (i < len) {
            const start = len - width;
            if (firstNonprintable(data[start..][0..width])) |offset|
                return start + offset;
        }
        return len;
    }
    while (i < len and data[i] >= 0x20 and data[i] <= 0x7e) i += 1;
    return i;
}

// String payloads may contain high bytes. Leave ESC, BEL and other C0
// controls to the parser, which handles them differently in each state.
export fn ansi_string_prefix(data: [*]const u8, len: usize) usize {
    var i: usize = 0;
    while (len - i >= width) : (i += width) {
        const bytes: Bytes = data[i..][0..width].*;
        if (std.simd.firstTrue(bytes < @as(Bytes, @splat(0x20)))) |offset|
            return i + offset;
    }
    while (i < len and data[i] >= 0x20) i += 1;
    return i;
}

// A compact grid cell is [attr, fg, bg, glyph, flags]. Each shuffle
// selects style bytes from the template and glyphs from the input vector.
const cell_size = 5;
const glyph = 3;

fn cellMask(comptime block: usize) @Vector(width, i32) {
    var mask: @Vector(width, i32) = undefined;
    for (0..width) |lane| {
        const byte = block * width + lane;
        mask[lane] = if (byte % cell_size == glyph)
            ~@as(i32, @intCast(byte / cell_size))
        else
            @intCast(byte % cell_size);
    }
    return mask;
}

fn storeCellsBlock(dst: [*]u8, src: *const [width]u8, style: Bytes) void {
    const text: Bytes = src.*;
    inline for (0..cell_size) |block| {
        const out: *align(1) Bytes = @ptrCast(dst + block * width);
        out.* = @shuffle(u8, style, text, cellMask(block));
    }
}

export fn ascii_store_cells(dst: [*]u8, src: [*]const u8, len: usize, entry: *const [cell_size]u8) void {
    var style: Bytes = @splat(0);
    inline for (0..cell_size) |j| style[j] = entry[j];

    var i: usize = 0;
    while (len - i >= width) : (i += width)
        storeCellsBlock(dst + i * cell_size, src[i..][0..width], style);
    if (i != 0) {
        // End at the last cell, rewriting any overlapping cells identically.
        if (i < len) {
            const start = len - width;
            storeCellsBlock(dst + start * cell_size, src[start..][0..width], style);
        }
        return;
    }
    while (i < len) : (i += 1) {
        dst[i * cell_size ..][0..cell_size].* = entry.*;
        dst[i * cell_size + glyph] = src[i];
    }
}

test "ASCII boundaries at every lane and in the tail" {
    var data: [53]u8 = undefined;
    @memset(&data, 'a');
    for (0..data.len) |i| {
        for (0..256) |byte| {
            data[i] = @intCast(byte);
            const expected = if (byte >= 0x20 and byte <= 0x7e) data.len else i;
            try std.testing.expectEqual(expected, ascii_prefix(&data, data.len));
            try std.testing.expectEqual(i, ascii_prefix(&data, i));
            const payload = if (byte >= 0x20) data.len else i;
            try std.testing.expectEqual(payload, ansi_string_prefix(&data, data.len));
            try std.testing.expectEqual(i, ansi_string_prefix(&data, i));
        }
        data[i] = 'a';
    }
}

test "unaligned compact cells preserve style and adjacent bytes" {
    const text = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
    const entry = [5]u8{ 0x81, 0x42, 0xff, 0, 0x03 };
    for (0..text.len + 1) |len| {
        var actual: [text.len * cell_size + 2]u8 = undefined;
        @memset(&actual, 0xcc);
        var expected = actual;
        for (text[0..len], 0..) |ch, i| {
            expected[1 + i * cell_size ..][0..5].* = .{ 0x81, 0x42, 0xff, ch, 0x03 };
        }
        ascii_store_cells(actual[1..].ptr, text.ptr, len, &entry);
        try std.testing.expectEqualSlices(u8, &expected, &actual);
    }
}
