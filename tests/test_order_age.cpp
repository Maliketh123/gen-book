#include "order_age.hpp"

#include <cstdint>
#include <cstdio>
#include <vector>

// ---- helpers that build a fake feed file in memory ----

static void put_be(std::vector<std::uint8_t>& v, std::size_t at, std::uint64_t x, int n) {
    for (int i = n - 1; i >= 0; --i) { v[at + i] = std::uint8_t(x & 0xFF); x >>= 8; }
}

// Append one framed message: 2-byte big-endian length, then a body of `length`
// bytes whose first byte is `type`, with an 8-byte big-endian `ref` at body offset 11.
static void add_msg(std::vector<std::uint8_t>& f, char type, std::size_t length, std::uint64_t ref) {
    std::size_t start = f.size();
    f.resize(start + 2 + length, 0);
    put_be(f, start, length, 2);
    f[start + 2] = std::uint8_t(type);
    if (length >= 19) put_be(f, start + 2 + 11, ref, 8);
}

static void A(std::vector<std::uint8_t>& f, std::uint64_t r) { add_msg(f, 'A', 36, r); }
static void F(std::vector<std::uint8_t>& f, std::uint64_t r) { add_msg(f, 'F', 40, r); }
static void E(std::vector<std::uint8_t>& f, std::uint64_t r) { add_msg(f, 'E', 31, r); }
static void C(std::vector<std::uint8_t>& f, std::uint64_t r) { add_msg(f, 'C', 36, r); }
static void X(std::vector<std::uint8_t>& f, std::uint64_t r) { add_msg(f, 'X', 23, r); }
static void D(std::vector<std::uint8_t>& f, std::uint64_t r) { add_msg(f, 'D', 19, r); }
static void U(std::vector<std::uint8_t>& f, std::uint64_t old_r, std::uint64_t new_r) {
    add_msg(f, 'U', 35, old_r);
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

// `want_buckets` lists (bucket, count) pairs; every other bucket must be 0.
static void expect(const char* test, const std::vector<std::uint8_t>& f,
                   std::uint64_t touches, std::uint64_t future, std::uint64_t max_age,
                   std::vector<std::pair<int, std::uint64_t>> want_buckets) {
    AgeStats a = order_ages(f.data(), f.size());
    check(test, "touches", a.touches, touches);
    check(test, "future", a.future, future);
    check(test, "max_age", a.max_age, max_age);
    std::uint64_t want[65] = {};
    for (auto [k, n] : want_buckets) want[k] = n;
    for (int k = 0; k < 65; ++k) {
        if (a.bucket[k] != want[k]) {
            std::printf("FAIL %s: bucket[%d] = %llu, expected %llu\n", test, k,
                        (unsigned long long)a.bucket[k], (unsigned long long)want[k]);
            ++failures;
        }
    }
}

int main() {
    {   // The worked example from the problem statement.
        std::vector<std::uint8_t> f;
        A(f, 4); A(f, 8); A(f, 5); X(f, 4); A(f, 12); D(f, 8); E(f, 5); U(f, 12, 16); D(f, 4); D(f, 9);
        expect("worked example", f, 6, 1, 3, {{0, 2}, {1, 2}, {2, 1}});
    }
    {   // Empty file.
        std::vector<std::uint8_t> f;
        expect("empty file", f, 0, 0, 0, {});
    }
    {   // Only new orders: no touches at all.
        std::vector<std::uint8_t> f;
        A(f, 4); F(f, 8); A(f, 5);
        expect("no touches", f, 0, 0, 0, {});
    }
    {   // U: the old reference is touched BEFORE the new one is added.
        // If the new reference 8 were added first, order 4 would get age 1 instead of 0.
        std::vector<std::uint8_t> f;
        A(f, 4); U(f, 4, 8); D(f, 8);
        expect("U touch before add", f, 2, 0, 0, {{0, 2}});
    }
    {   // U: the touched reference is the OLD one (offset 11), the new one (offset 19) is added.
        std::vector<std::uint8_t> f;
        A(f, 4); A(f, 8); U(f, 4, 12);   // touch 4 (age 1), add 12
        D(f, 12);                        // 12 exists now: age 0, not future
        expect("U old touched, new added", f, 2, 0, 1, {{0, 1}, {1, 1}});
    }
    {   // Ages are measured inside the order's own stream, not against the overall max.
        std::vector<std::uint8_t> f;
        A(f, 1); A(f, 4); A(f, 8); A(f, 12); A(f, 16);
        D(f, 1);   // stream 1 max is 1: age 0 (not (16-1)/4)
        D(f, 4);   // stream 0 max is 16: age (16-4)/4 = 3
        expect("own stream", f, 2, 0, 3, {{0, 1}, {2, 1}});
    }
    {   // Bucket boundaries: ages 1, 2, 3, 4, 7, 8 -> buckets 1, 2, 2, 3, 3, 4.
        std::vector<std::uint8_t> f;
        for (std::uint64_t r = 4; r <= 36; r += 4) A(f, r);   // stream 0 max = 36
        D(f, 32); D(f, 28); D(f, 24); D(f, 20); D(f, 8); D(f, 4);
        expect("bucket boundaries", f, 6, 0, 8, {{1, 1}, {2, 2}, {3, 2}, {4, 1}});
    }
    {   // All five touch types count: E, C, X, D and the old reference of U.
        std::vector<std::uint8_t> f;
        A(f, 4); E(f, 4); C(f, 4); X(f, 4); D(f, 4); U(f, 4, 8);
        expect("all touch types", f, 5, 0, 0, {{0, 5}});
    }
    {   // A touch for a reference its stream has not reached yet is future, with no bucket.
        std::vector<std::uint8_t> f;
        D(f, 7);              // stream 3 has no orders at all
        A(f, 4); D(f, 8);     // stream 0 has only reached 4
        expect("future", f, 2, 2, 0, {});
    }
    {   // Wrong lengths are skipped: E must be 31, C 36, X 23, D 19, U 35, A 36.
        std::vector<std::uint8_t> f;
        A(f, 4);
        add_msg(f, 'E', 30, 4); add_msg(f, 'C', 31, 4); add_msg(f, 'X', 24, 4); add_msg(f, 'D', 20, 4);
        add_msg(f, 'U', 36, 4);
        add_msg(f, 'A', 40, 100);   // not a valid add, so 100 is never added
        D(f, 100);                  // -> future
        expect("wrong lengths skipped", f, 1, 1, 0, {});
    }
    {   // A touch cut off at the end of the file is not counted.
        std::vector<std::uint8_t> f;
        A(f, 4); D(f, 4); D(f, 4);
        f.resize(f.size() - 5);
        expect("truncated last message", f, 1, 0, 0, {{0, 1}});
    }
    {   // Other message types are ignored and do not stop the scan.
        std::vector<std::uint8_t> f;
        add_msg(f, 'S', 12, 0); A(f, 4); add_msg(f, 'R', 39, 0); A(f, 8); add_msg(f, 'P', 44, 0); D(f, 4);
        expect("other types ignored", f, 1, 0, 1, {{1, 1}});
    }
    {   // A very large age: 2^40 lands in bucket 41.
        std::vector<std::uint8_t> f;
        std::uint64_t big = 4 + 4 * (1ull << 40);
        A(f, 4); A(f, big); D(f, 4);
        expect("large age", f, 1, 0, 1ull << 40, {{41, 1}});
    }

    if (failures == 0) std::printf("all tests passed\n");
    return failures == 0 ? 0 : 1;
}
