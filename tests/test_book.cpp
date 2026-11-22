#include "book.hpp"

#include <cstdint>
#include <cstdio>
#include <vector>

// ---- helpers that build a fake feed file in memory ----

static void put_be(std::vector<std::uint8_t>& v, std::size_t at, std::uint64_t x, int n) {
    for (int i = n - 1; i >= 0; --i) { v[at + i] = std::uint8_t(x & 0xFF); x >>= 8; }
}

// Start a framed message of `length` body bytes with type `type`; returns the body offset.
static std::size_t begin_msg(std::vector<std::uint8_t>& f, char type, std::size_t length) {
    std::size_t start = f.size();
    f.resize(start + 2 + length, 0);
    put_be(f, start, length, 2);
    f[start + 2] = std::uint8_t(type);
    return start + 2;
}

static void add_like(std::vector<std::uint8_t>& f, char type, std::size_t length, std::uint64_t ref,
                     char side, std::uint32_t shares, std::uint32_t price, std::uint16_t locate) {
    std::size_t b = begin_msg(f, type, length);
    put_be(f, b + 1, locate, 2);
    put_be(f, b + 11, ref, 8);
    f[b + 19] = std::uint8_t(side);
    put_be(f, b + 20, shares, 4);
    for (int i = 0; i < 8; ++i) f[b + 24 + i] = 'X';
    put_be(f, b + 32, price, 4);
}
static void A(std::vector<std::uint8_t>& f, std::uint64_t ref, char side, std::uint32_t shares,
              std::uint32_t price, std::uint16_t locate) {
    add_like(f, 'A', 36, ref, side, shares, price, locate);
}
static void F(std::vector<std::uint8_t>& f, std::uint64_t ref, char side, std::uint32_t shares,
              std::uint32_t price, std::uint16_t locate) {
    add_like(f, 'F', 40, ref, side, shares, price, locate);
}
static void with_shares(std::vector<std::uint8_t>& f, char type, std::size_t length,
                        std::uint64_t ref, std::uint32_t n) {
    std::size_t b = begin_msg(f, type, length);
    put_be(f, b + 11, ref, 8);
    put_be(f, b + 19, n, 4);
}
static void E(std::vector<std::uint8_t>& f, std::uint64_t ref, std::uint32_t n) { with_shares(f, 'E', 31, ref, n); }
static void C(std::vector<std::uint8_t>& f, std::uint64_t ref, std::uint32_t n) { with_shares(f, 'C', 36, ref, n); }
static void X(std::vector<std::uint8_t>& f, std::uint64_t ref, std::uint32_t n) { with_shares(f, 'X', 23, ref, n); }
static void D(std::vector<std::uint8_t>& f, std::uint64_t ref) {
    std::size_t b = begin_msg(f, 'D', 19);
    put_be(f, b + 11, ref, 8);
}
static void U(std::vector<std::uint8_t>& f, std::uint64_t old_ref, std::uint64_t new_ref,
              std::uint32_t shares, std::uint32_t price) {
    std::size_t b = begin_msg(f, 'U', 35);
    put_be(f, b + 11, old_ref, 8);
    put_be(f, b + 19, new_ref, 8);
    put_be(f, b + 27, shares, 4);
    put_be(f, b + 31, price, 4);
}

static std::uint64_t term(std::uint64_t ref, std::uint64_t shares, std::uint64_t price) {
    return ref * 1000003 + shares * 31 + price;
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

struct Want {
    std::uint64_t adds = 0, executes = 0, cancels = 0, deletes = 0, replaces = 0,
                  missing = 0, duplicates = 0, live_end = 0, peak_live = 0,
                  shares_end = 0, checksum = 0;
};

static void check_stats(const char* test, const BookStats& s, const Want& w) {
    check(test, "adds", s.adds, w.adds);
    check(test, "executes", s.executes, w.executes);
    check(test, "cancels", s.cancels, w.cancels);
    check(test, "deletes", s.deletes, w.deletes);
    check(test, "replaces", s.replaces, w.replaces);
    check(test, "missing", s.missing, w.missing);
    check(test, "duplicates", s.duplicates, w.duplicates);
    check(test, "live_end", s.live_end, w.live_end);
    check(test, "peak_live", s.peak_live, w.peak_live);
    check(test, "shares_end", s.shares_end, w.shares_end);
    check(test, "checksum", s.checksum, w.checksum);
}

// Check one order inside the store after the replay.
static void check_order(const char* test, HashStore& store, std::uint64_t ref, std::uint32_t shares,
                        std::uint32_t price, char side, std::uint16_t locate) {
    Order* o = store.find(ref);
    if (o == nullptr) {
        std::printf("FAIL %s: order %llu not in store\n", test, (unsigned long long)ref);
        ++failures;
        return;
    }
    check(test, "shares", o->shares, shares);
    check(test, "price", o->price, price);
    check(test, "side", std::uint64_t(o->side), std::uint64_t(side));
    check(test, "stock_locate", o->stock_locate, locate);
}

static void check_absent(const char* test, HashStore& store, std::uint64_t ref) {
    if (store.find(ref) != nullptr) {
        std::printf("FAIL %s: order %llu should not be in store\n", test, (unsigned long long)ref);
        ++failures;
    }
}

int main() {
    // ---- HashStore on its own ----
    {
        HashStore s;
        Order a{'B', 1, 100, 500};
        Order b{'S', 2, 50, 510};
        check("store empty", "size", s.size(), 0);
        if (s.find(4) != nullptr) { std::printf("FAIL store empty: find should be nullptr\n"); ++failures; }
        check("store add new", "returned", s.add(4, a), 1);
        check("store add second", "returned", s.add(8, b), 1);
        check("store size 2", "size", s.size(), 2);
        check("store add duplicate", "returned", s.add(4, b), 0);
        check("store size after duplicate", "size", s.size(), 2);
        check_order("store duplicate replaced", s, 4, 50, 510, 'S', 2);
        s.find(8)->shares = 7;   // change through the pointer
        check_order("store change through pointer", s, 8, 7, 510, 'S', 2);
        s.remove(4);
        check_absent("store remove", s, 4);
        check("store size after remove", "size", s.size(), 1);
    }

    // ---- run_book ----
    {   // The worked example from the problem statement.
        std::vector<std::uint8_t> f;
        A(f, 4, 'B', 100, 500, 1);
        A(f, 8, 'S', 50, 510, 1);
        E(f, 4, 30);
        X(f, 8, 50);
        U(f, 4, 12, 200, 505);
        A(f, 5, 'S', 10, 520, 2);
        D(f, 5);
        C(f, 12, 20);
        D(f, 9);
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w;
        w.adds = 3; w.executes = 2; w.cancels = 1; w.deletes = 2; w.replaces = 1;
        w.missing = 1; w.live_end = 1; w.peak_live = 2; w.shares_end = 180;
        w.checksum = 12006121;
        check_stats("worked example", s, w);
        check_order("worked example order 12", store, 12, 180, 505, 'B', 1);
        check_absent("worked example order 4", store, 4);
        check_absent("worked example order 8", store, 8);
        check_absent("worked example order 5", store, 5);
    }
    {   // Empty file.
        std::vector<std::uint8_t> f;
        HashStore store;
        check_stats("empty file", run_book(store, f.data(), f.size()), Want{});
    }
    {   // F is an add, like A.
        std::vector<std::uint8_t> f;
        F(f, 4, 'S', 70, 300, 9);
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w; w.adds = 1; w.live_end = 1; w.peak_live = 1; w.shares_end = 70; w.checksum = term(4, 70, 300);
        check_stats("F add", s, w);
        check_order("F add order", store, 4, 70, 300, 'S', 9);
    }
    {   // Executing exactly all shares removes the order; partial execution keeps it.
        std::vector<std::uint8_t> f;
        A(f, 4, 'B', 100, 500, 1);
        A(f, 8, 'B', 100, 500, 1);
        E(f, 4, 100);   // 4 reaches 0 -> gone
        E(f, 8, 99);    // 8 keeps 1
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w; w.adds = 2; w.executes = 2; w.live_end = 1; w.peak_live = 2; w.shares_end = 1;
        w.checksum = term(8, 1, 500);
        check_stats("execute to zero", s, w);
        check_absent("execute to zero order 4", store, 4);
        check_order("execute to zero order 8", store, 8, 1, 500, 'B', 1);
    }
    {   // Removing more shares than the order has: gone, never wraps around.
        std::vector<std::uint8_t> f;
        A(f, 4, 'B', 30, 500, 1);
        A(f, 8, 'B', 30, 500, 1);
        A(f, 12, 'B', 30, 500, 1);
        E(f, 4, 50); C(f, 8, 50); X(f, 12, 50);
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w; w.adds = 3; w.executes = 2; w.cancels = 1; w.peak_live = 3;
        check_stats("too many shares", s, w);
        check_absent("too many shares 4", store, 4);
        check_absent("too many shares 8", store, 8);
        check_absent("too many shares 12", store, 12);
    }
    {   // Every touch type on a missing order counts as missing and is still counted by type.
        std::vector<std::uint8_t> f;
        A(f, 4, 'B', 10, 500, 1);
        E(f, 100, 1); C(f, 101, 1); X(f, 102, 1); D(f, 103); U(f, 104, 200, 5, 5);
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w; w.adds = 1; w.executes = 2; w.cancels = 1; w.deletes = 1; w.replaces = 1;
        w.missing = 5; w.live_end = 1; w.peak_live = 1; w.shares_end = 10; w.checksum = term(4, 10, 500);
        check_stats("missing touches", s, w);
        check_absent("missing U adds nothing", store, 200);
    }
    {   // U moves the order to the new reference, with new shares/price and the OLD side/locate.
        std::vector<std::uint8_t> f;
        A(f, 4, 'S', 100, 500, 7);
        A(f, 8, 'B', 60, 400, 3);   // a different order added last, to catch a stale scratch Order
        U(f, 4, 16, 250, 499);
        E(f, 16, 50);               // the new reference must now be live
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w; w.adds = 2; w.executes = 1; w.replaces = 1; w.live_end = 2; w.peak_live = 2;
        w.shares_end = 200 + 60; w.checksum = term(16, 200, 499) + term(8, 60, 400);
        check_stats("replace", s, w);
        check_absent("replace old gone", store, 4);
        check_order("replace new order", store, 16, 200, 499, 'S', 7);
        check_order("replace other untouched", store, 8, 60, 400, 'B', 3);
    }
    {   // Adding a reference that is already live is a duplicate; the new order replaces the old.
        std::vector<std::uint8_t> f;
        A(f, 4, 'B', 100, 500, 1);
        A(f, 4, 'S', 40, 600, 2);
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w; w.adds = 2; w.duplicates = 1; w.live_end = 1; w.peak_live = 1; w.shares_end = 40;
        w.checksum = term(4, 40, 600);
        check_stats("duplicate add", s, w);
        check_order("duplicate add order", store, 4, 40, 600, 'S', 2);
    }
    {   // peak_live is the largest number live at once, not the number of adds.
        std::vector<std::uint8_t> f;
        A(f, 4, 'B', 1, 1, 1); A(f, 8, 'B', 1, 1, 1); A(f, 12, 'B', 1, 1, 1);
        D(f, 4); D(f, 8);
        A(f, 16, 'B', 1, 1, 1);
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w; w.adds = 4; w.deletes = 2; w.live_end = 2; w.peak_live = 3; w.shares_end = 2;
        w.checksum = term(12, 1, 1) + term(16, 1, 1);
        check_stats("peak live", s, w);
    }
    {   // Other message types are ignored: not missing, not counted.
        std::vector<std::uint8_t> f;
        begin_msg(f, 'S', 12);
        A(f, 4, 'B', 10, 500, 1);
        begin_msg(f, 'R', 39);
        begin_msg(f, 'P', 44);
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w; w.adds = 1; w.live_end = 1; w.peak_live = 1; w.shares_end = 10; w.checksum = term(4, 10, 500);
        check_stats("other types ignored", s, w);
    }
    {   // Wrong lengths are skipped and not counted.
        std::vector<std::uint8_t> f;
        A(f, 4, 'B', 10, 500, 1);
        add_like(f, 'A', 40, 8, 'B', 10, 500, 1);   // A must be 36
        with_shares(f, 'E', 30, 4, 10);              // E must be 31
        with_shares(f, 'X', 31, 4, 10);              // X must be 23
        begin_msg(f, 'D', 20);                       // D must be 19
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w; w.adds = 1; w.live_end = 1; w.peak_live = 1; w.shares_end = 10; w.checksum = term(4, 10, 500);
        check_stats("wrong lengths", s, w);
    }
    {   // A message cut off at the end is not applied.
        std::vector<std::uint8_t> f;
        A(f, 4, 'B', 10, 500, 1);
        D(f, 4);
        f.resize(f.size() - 5);
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w; w.adds = 1; w.live_end = 1; w.peak_live = 1; w.shares_end = 10; w.checksum = term(4, 10, 500);
        check_stats("truncated last message", s, w);
    }
    {   // Large 64-bit references work as keys.
        std::vector<std::uint8_t> f;
        std::uint64_t big = 0xFFFFFFFF00000004ull;
        A(f, big, 'B', 10, 500, 1);
        A(f, 4, 'B', 20, 500, 1);
        D(f, 4);
        HashStore store;
        BookStats s = run_book(store, f.data(), f.size());
        Want w; w.adds = 2; w.deletes = 1; w.live_end = 1; w.peak_live = 2; w.shares_end = 10;
        w.checksum = term(big, 10, 500);
        check_stats("large references", s, w);
        check_order("large reference order", store, big, 10, 500, 'B', 1);
    }

    if (failures == 0) std::printf("all tests passed\n");
    return failures == 0 ? 0 : 1;
}
