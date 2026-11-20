#include "ref_order.hpp"

#include <cstdint>
#include <cstdio>
#include <vector>

// ---- helpers that build a fake feed file in memory ----

static void put_be(std::vector<std::uint8_t>& v, std::size_t at, std::uint64_t x, int n) {
    for (int i = n - 1; i >= 0; --i) { v[at + i] = std::uint8_t(x & 0xFF); x >>= 8; }
}

// Append one framed message: 2-byte big-endian length, then a body of `length`
// bytes whose first byte is `type`. If `ref_offset` >= 0, an 8-byte big-endian
// `ref` is written at that body offset.
static void add_msg(std::vector<std::uint8_t>& f, char type, std::size_t length,
                    int ref_offset = -1, std::uint64_t ref = 0) {
    std::size_t start = f.size();
    f.resize(start + 2 + length, 0);
    put_be(f, start, length, 2);
    f[start + 2] = std::uint8_t(type);
    if (ref_offset >= 0) put_be(f, start + 2 + ref_offset, ref, 8);
}

static void A(std::vector<std::uint8_t>& f, std::uint64_t r) { add_msg(f, 'A', 36, 11, r); }
static void F(std::vector<std::uint8_t>& f, std::uint64_t r) { add_msg(f, 'F', 40, 11, r); }
static void D(std::vector<std::uint8_t>& f, std::uint64_t r) { add_msg(f, 'D', 19, 11, r); }
static void U(std::vector<std::uint8_t>& f, std::uint64_t old_r, std::uint64_t new_r) {
    add_msg(f, 'U', 35, 11, old_r);
    put_be(f, f.size() - 35 + 19, new_r, 8);
}

// ---- checking ----

static int failures = 0;

static void check(const char* test, const char* field, std::uint64_t got, std::uint64_t want) {
    if (got != want) {
        std::printf("FAIL %s: %s = %llu, expected %llu\n", test, field,
                    (unsigned long long)got, (unsigned long long)want);
        ++failures;
    }
}

static void expect(const char* test, const std::vector<std::uint8_t>& f,
                   std::uint64_t new_orders, std::uint64_t increasing, std::uint64_t below_max,
                   std::uint64_t largest_drop, std::uint64_t gap_one, std::uint64_t largest_gap,
                   std::uint64_t min_ref, std::uint64_t max_ref) {
    RefStats s = ref_order_stats(f.data(), f.size());
    check(test, "new_orders", s.new_orders, new_orders);
    check(test, "increasing", s.increasing, increasing);
    check(test, "below_max", s.below_max, below_max);
    check(test, "largest_drop", s.largest_drop, largest_drop);
    check(test, "gap_one", s.gap_one, gap_one);
    check(test, "largest_gap", s.largest_gap, largest_gap);
    check(test, "min_ref", s.min_ref, min_ref);
    check(test, "max_ref", s.max_ref, max_ref);
}

int main() {
    {   // The worked example from the problem statement.
        std::vector<std::uint8_t> f;
        A(f, 5); A(f, 6); F(f, 8); D(f, 5); A(f, 7); U(f, 6, 9); A(f, 10);
        expect("worked example", f, 6, 5, 1, 1, 3, 2, 5, 10);
    }
    {   // Empty file: everything is 0.
        std::vector<std::uint8_t> f;
        expect("empty file", f, 0, 0, 0, 0, 0, 0, 0, 0);
    }
    {   // A file with only other message types counts nothing.
        std::vector<std::uint8_t> f;
        add_msg(f, 'S', 12); D(f, 5); add_msg(f, 'E', 31, 11, 5); add_msg(f, 'X', 23, 11, 5);
        expect("no new orders", f, 0, 0, 0, 0, 0, 0, 0, 0);
    }
    {   // One reference: increasing, no gap, min = max.
        std::vector<std::uint8_t> f;
        A(f, 42);
        expect("single reference", f, 1, 1, 0, 0, 0, 0, 42, 42);
    }
    {   // U counts the NEW reference (offset 19), not the old one (offset 11).
        std::vector<std::uint8_t> f;
        U(f, 100, 7);
        expect("U uses new reference", f, 1, 1, 0, 0, 0, 0, 7, 7);
    }
    {   // F is counted like A.
        std::vector<std::uint8_t> f;
        F(f, 3); F(f, 4); F(f, 9);
        expect("F messages", f, 3, 3, 0, 0, 1, 5, 3, 9);
    }
    {   // A reference smaller than everything: below max, drop from max, new min.
        std::vector<std::uint8_t> f;
        A(f, 10); A(f, 12); A(f, 3);
        expect("new minimum", f, 3, 2, 1, 9, 0, 2, 3, 12);
    }
    {   // A repeated reference is below max with drop 0.
        std::vector<std::uint8_t> f;
        A(f, 5); A(f, 8); A(f, 8);
        expect("duplicate reference", f, 3, 2, 1, 0, 0, 3, 5, 8);
    }
    {   // Largest gap and largest drop keep the maximum, not the last value.
        std::vector<std::uint8_t> f;
        A(f, 100); A(f, 150); A(f, 151); A(f, 120); A(f, 149); A(f, 160);
        expect("largest is kept", f, 6, 4, 2, 31, 1, 50, 100, 160);
    }
    {   // Wrong lengths are skipped: 'A' must be 36, 'F' 40, 'U' 35.
        std::vector<std::uint8_t> f;
        A(f, 5);
        add_msg(f, 'A', 40, 11, 1000);
        add_msg(f, 'F', 36, 11, 2000);
        add_msg(f, 'U', 36, 19, 3000);
        A(f, 6);
        expect("wrong lengths skipped", f, 2, 2, 0, 0, 1, 1, 5, 6);
    }
    {   // A message cut off at the end of the file is not counted.
        std::vector<std::uint8_t> f;
        A(f, 5); A(f, 6);
        f.resize(f.size() - 16);   // the second A now has only 20 of its 36 bytes
        expect("truncated last message", f, 1, 1, 0, 0, 0, 0, 5, 5);
    }
    {   // A lone length byte at the end of the file is ignored.
        std::vector<std::uint8_t> f;
        A(f, 5);
        f.push_back(0x00);
        expect("one stray byte", f, 1, 1, 0, 0, 0, 0, 5, 5);
    }
    {   // Large 64-bit references, near the top of the range.
        std::vector<std::uint8_t> f;
        std::uint64_t big = 0xFFFFFFFFFFFFFF00ull;
        A(f, big); A(f, big + 1); A(f, 1);
        expect("large references", f, 3, 2, 1, big + 1 - 1, 1, 1, 1, big + 1);
    }

    if (failures == 0) std::printf("all tests passed\n");
    return failures == 0 ? 0 : 1;
}
