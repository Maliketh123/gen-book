#include "book.hpp"
#include "nursery_store.hpp"

#include <cstdint>
#include <cstdio>
#include <random>
#include <vector>

// ---- helpers that build a fake feed file in memory (same format as test_book) ----

static void put_be(std::vector<std::uint8_t>& v, std::size_t at, std::uint64_t x, int n) {
    for (int i = n - 1; i >= 0; --i) { v[at + i] = std::uint8_t(x & 0xFF); x >>= 8; }
}
static std::size_t begin_msg(std::vector<std::uint8_t>& f, char type, std::size_t length) {
    std::size_t start = f.size();
    f.resize(start + 2 + length, 0);
    put_be(f, start, length, 2);
    f[start + 2] = std::uint8_t(type);
    return start + 2;
}
static void A(std::vector<std::uint8_t>& f, std::uint64_t ref, char side, std::uint32_t shares,
              std::uint32_t price, std::uint16_t locate) {
    std::size_t b = begin_msg(f, 'A', 36);
    put_be(f, b + 1, locate, 2);
    put_be(f, b + 11, ref, 8);
    f[b + 19] = std::uint8_t(side);
    put_be(f, b + 20, shares, 4);
    put_be(f, b + 32, price, 4);
}
static void with_shares(std::vector<std::uint8_t>& f, char type, std::size_t length,
                        std::uint64_t ref, std::uint32_t n) {
    std::size_t b = begin_msg(f, type, length);
    put_be(f, b + 11, ref, 8);
    put_be(f, b + 19, n, 4);
}
static void E(std::vector<std::uint8_t>& f, std::uint64_t ref, std::uint32_t n) { with_shares(f, 'E', 31, ref, n); }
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

// ---- checking ----

static int failures = 0;

static void check(const char* test, const char* field, std::uint64_t got, std::uint64_t want) {
    if (got != want) {
        std::printf("FAIL %s: %s = %llu, expected %llu\n", test, field,
                    (unsigned long long)got, (unsigned long long)want);
        ++failures;
    }
}

static void check_order(const char* test, NurseryStore& s, std::uint64_t ref, std::uint32_t shares,
                        std::uint32_t price, char side, std::uint16_t locate) {
    Order* o = s.find(ref);
    if (o == nullptr) {
        std::printf("FAIL %s: order %llu not found\n", test, (unsigned long long)ref);
        ++failures;
        return;
    }
    check(test, "shares", o->shares, shares);
    check(test, "price", o->price, price);
    check(test, "side", std::uint64_t(o->side), std::uint64_t(side));
    check(test, "stock_locate", o->stock_locate, locate);
}

static void check_absent(const char* test, NurseryStore& s, std::uint64_t ref) {
    if (s.find(ref) != nullptr) {
        std::printf("FAIL %s: order %llu should not be found\n", test, (unsigned long long)ref);
        ++failures;
    }
}

static void check_same(const char* test, const BookStats& a, const BookStats& b) {
    check(test, "adds", b.adds, a.adds);
    check(test, "executes", b.executes, a.executes);
    check(test, "cancels", b.cancels, a.cancels);
    check(test, "deletes", b.deletes, a.deletes);
    check(test, "replaces", b.replaces, a.replaces);
    check(test, "missing", b.missing, a.missing);
    check(test, "duplicates", b.duplicates, a.duplicates);
    check(test, "live_end", b.live_end, a.live_end);
    check(test, "peak_live", b.peak_live, a.peak_live);
    check(test, "shares_end", b.shares_end, a.shares_end);
    check(test, "checksum", b.checksum, a.checksum);
}

// A random feed: four interleaved increasing streams like the real data, with
// executes, cancels, deletes and replaces on recent and old orders, plus a few
// missing references and duplicate adds.
static std::vector<std::uint8_t> random_feed(std::uint32_t seed, int messages) {
    std::mt19937_64 rng(seed);
    std::vector<std::uint8_t> f;
    std::uint64_t next[4] = {4, 1, 2, 3};
    std::vector<std::uint64_t> live;
    auto new_ref = [&](int k) { std::uint64_t r = next[k]; next[k] += 4 * (1 + rng() % 3); return r; };
    for (int i = 0; i < messages; ++i) {
        int what = int(rng() % 100);
        if (what < 40 || live.empty()) {
            std::uint64_t r = new_ref(int(rng() % 4));
            A(f, r, (rng() & 1) ? 'B' : 'S', std::uint32_t(1 + rng() % 500),
              std::uint32_t(100 + rng() % 900), std::uint16_t(1 + rng() % 50));
            live.push_back(r);
        } else if (what < 45) {
            // duplicate add of a live reference (may sit in a box or in the old generation)
            std::uint64_t r = live[rng() % live.size()];
            A(f, r, 'B', std::uint32_t(1 + rng() % 500), std::uint32_t(100 + rng() % 900), 7);
        } else if (what < 48) {
            D(f, 999999937ull + rng() % 1000);   // missing reference
        } else {
            // mostly recent orders, sometimes old ones
            std::size_t idx = (rng() % 4 == 0) ? rng() % live.size()
                                               : live.size() - 1 - rng() % std::min<std::size_t>(live.size(), 8);
            std::uint64_t r = live[idx];
            int t = int(rng() % 4);
            if (t == 0) E(f, r, std::uint32_t(1 + rng() % 300));
            else if (t == 1) X(f, r, std::uint32_t(1 + rng() % 300));
            else if (t == 2) { D(f, r); live.erase(live.begin() + long(idx)); }
            else {
                std::uint64_t nr = new_ref(int(rng() % 4));
                U(f, r, nr, std::uint32_t(1 + rng() % 500), std::uint32_t(100 + rng() % 900));
                live[idx] = nr;
            }
        }
    }
    return f;
}

int main() {
    // ---- NurseryStore on its own: the worked example from the problem statement (W = 2) ----
    {
        NurseryStore s(2);
        Order o4{'B', 1, 100, 500}, o8{'S', 1, 50, 510}, o12{'B', 2, 10, 520}, o16{'S', 3, 5, 530};
        check("ex A4", "returned", s.add(4, o4), 1);
        check("ex A4", "size", s.size(), 1);
        check("ex A8", "returned", s.add(8, o8), 1);
        check("ex A8", "size", s.size(), 2);
        check("ex A12", "returned", s.add(12, o12), 1);   // 4 is promoted
        check("ex A12", "size", s.size(), 3);
        check("ex A12", "promotions", s.promotions(), 1);
        check_order("ex 4 after promotion", s, 4, 100, 500, 'B', 1);
        check_order("ex 12 in box", s, 12, 10, 520, 'B', 2);
        s.find(4)->shares = 70;                            // E 4 changes it in the old generation
        check_order("ex E4", s, 4, 70, 500, 'B', 1);
        s.remove(8);
        check_absent("ex D8", s, 8);
        check("ex D8", "size", s.size(), 2);
        check("ex A16", "returned", s.add(16, o16), 1);    // box 0 is free: no promotion
        check("ex A16", "size", s.size(), 3);
        check("ex A16", "promotions", s.promotions(), 1);
        check_order("ex 4 still old", s, 4, 70, 500, 'B', 1);
        check_order("ex 12 still in box", s, 12, 10, 520, 'B', 2);
        check_order("ex 16 in box", s, 16, 5, 530, 'S', 3);
    }
    {   // remove(r) must not touch a different order sharing the box.
        NurseryStore s(2);
        Order a{'B', 1, 1, 1};
        s.add(4, a); s.add(12, a);     // 4 promoted, 12 in box 1
        s.remove(4);
        check_absent("remove old gen", s, 4);
        check_order("remove keeps box", s, 12, 1, 1, 'B', 1);
        check("remove old gen", "size", s.size(), 1);
        s.remove(12);
        check_absent("remove box", s, 12);
        check("remove box", "size", s.size(), 0);
        s.remove(12);                  // nothing left to remove
        check("remove twice", "size", s.size(), 0);
    }
    {   // Duplicate in the box: replaced in place, no promotion, size unchanged.
        NurseryStore s(4);
        s.add(4, Order{'B', 1, 10, 100});
        check("dup in box", "returned", s.add(4, Order{'S', 2, 20, 200}), 0);
        check("dup in box", "size", s.size(), 1);
        check("dup in box", "promotions", s.promotions(), 0);
        check_order("dup in box order", s, 4, 20, 200, 'S', 2);
    }
    {   // Duplicate of a promoted order whose box now holds another order.
        NurseryStore s(2);
        s.add(4, Order{'B', 1, 10, 100});
        s.add(12, Order{'B', 1, 1, 1});            // 4 promoted
        check("dup in old gen", "returned", s.add(4, Order{'S', 9, 30, 300}), 0);
        check("dup in old gen", "size", s.size(), 2);
        check_order("dup in old gen order", s, 4, 30, 300, 'S', 9);
        check_order("dup in old gen box", s, 12, 1, 1, 'B', 1);
    }
    {   // Duplicate of a promoted order whose box is empty again.
        NurseryStore s(2);
        s.add(4, Order{'B', 1, 10, 100});
        s.add(12, Order{'B', 1, 1, 1});            // 4 promoted
        s.remove(12);                              // box 1 empty, 4 still in old generation
        check("dup empty box", "returned", s.add(4, Order{'S', 9, 30, 300}), 0);
        check("dup empty box", "size", s.size(), 1);
        check_order("dup empty box order", s, 4, 30, 300, 'S', 9);
        s.remove(4);
        check_absent("dup empty box gone", s, 4);
        check("dup empty box gone", "size", s.size(), 0);
    }
    {   // Different streams never share a box.
        NurseryStore s(1);
        s.add(4, Order{'B', 1, 1, 1});
        s.add(5, Order{'B', 1, 2, 2});
        s.add(6, Order{'B', 1, 3, 3});
        s.add(7, Order{'B', 1, 4, 4});
        check("streams", "promotions", s.promotions(), 0);
        check("streams", "size", s.size(), 4);
    }

    // ---- run_book with NurseryStore must match HashStore exactly, for any W ----
    {
        std::vector<std::uint8_t> f;
        A(f, 4, 'B', 100, 500, 1); A(f, 8, 'S', 50, 510, 1); E(f, 4, 30); X(f, 8, 50);
        U(f, 4, 12, 200, 505); A(f, 5, 'S', 10, 520, 2); D(f, 5);
        with_shares(f, 'C', 36, 12, 20); D(f, 9);
        HashStore h;
        BookStats want = run_book(h, f.data(), f.size());
        for (std::size_t w : {1u, 2u, 4u, 1024u}) {
            NurseryStore n(w);
            check_same("worked example vs HashStore", want, run_book(n, f.data(), f.size()));
            check_order("worked example order 12", n, 12, 180, 505, 'B', 1);
        }
    }
    for (std::uint32_t seed = 1; seed <= 20; ++seed) {
        std::vector<std::uint8_t> f = random_feed(seed, 3000);
        HashStore h;
        BookStats want = run_book(h, f.data(), f.size());
        for (std::size_t w : {1u, 2u, 4u, 8u, 64u, 4096u}) {
            NurseryStore n(w);
            BookStats got = run_book(n, f.data(), f.size());
            char name[64];
            std::snprintf(name, sizeof name, "random seed %u W %zu", seed, w);
            check_same(name, want, got);
            check(name, "size", n.size(), h.size());
        }
    }

    if (failures == 0) std::printf("all tests passed\n");
    return failures == 0 ? 0 : 1;
}
