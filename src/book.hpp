#pragma once
#include"hash_store.hpp"
#include"bytes.hpp"
#include<algorithm>
#include<chrono>
#include<vector>
#include<time.h>

struct BookStats{
    std::uint64_t adds = 0;
    std::uint64_t executes = 0;
    std::uint64_t cancels =0 ;
    std::uint64_t deletes = 0;
    std::uint64_t replaces =0 ;
    std::uint64_t missing =0 ;
    std::uint64_t duplicates =0 ;
    std::uint64_t live_end = 0;
    std::uint64_t peak_live = 0;
    std::uint64_t shares_end = 0;
    std::uint64_t checksum = 0;
};

// One order's contribution to the checksum: ref * 1000003 + shares * 31 + price.
inline std::uint64_t order_term(std::uint64_t ref, const Order& o){
    return ref * 1000003 + std::uint64_t(o.shares) * 31 + o.price;
}

// Applies one framed message (the body starts at p + pos + 2, `length` bytes long) to the store
// and the running statistics. Returns true if it was a book message (a valid A, F, U, E, C, X or D),
// false if it was skipped. This is the only place where message types are handled.
template<class T>
[[gnu::always_inline]] inline bool apply_message(T& store, BookStats& stats, const std::uint8_t* p, std::size_t pos,
                          [[maybe_unused]] std::size_t length){
    Order order;
        if(char(p[pos+2]) == 'A'){
            if(read_be<std::uint16_t,2>(p+pos) != 36){
                return false;
            }
            else{
                stats.adds++;
                   auto r = read_be<std::uint64_t,8>(p+pos+2+11);
                Order* ptr = store.find(r);
                if(ptr != nullptr){
                    stats.shares_end -= ptr -> shares;
                    stats.checksum -= order_term(r, *ptr);
            }
            order.side = char(p[2+pos+19]);
                order.stock_locate = read_be<std::uint16_t,2>(p+pos+2+1);
                order.shares = read_be<std::uint32_t,4>(p+pos+2+20);
                order.price = read_be<std::uint32_t,4>(p+pos+2+32);
                bool check = store.add(r,order);
                if(!check)stats.duplicates++;
                stats.peak_live = std::max(stats.peak_live,(std::uint64_t)store.size());
                stats.shares_end+=order.shares;
                stats.checksum += order_term(r, order);
            }
            
        }
        else if(char(p[pos+2]) == 'F'){
            if(read_be<std::uint16_t,2>(p+pos) != 40){
                return false;
            }
            else{
                stats.adds++;
                order.side = char(p[2+pos+19]);
                order.stock_locate = read_be<std::uint16_t,2>(p+pos+2+1);
                order.shares = read_be<std::uint32_t,4>(p+pos+2+20);
                order.price = read_be<std::uint32_t,4>(p+pos+2+32);
                auto r = read_be<std::uint64_t,8>(p+pos+2+11);
                stats.peak_live = std::max(stats.peak_live,(std::uint64_t)store.size());
                if(store.find(r) != nullptr){
                    stats.shares_end -= store.find(r) -> shares;
                    stats.checksum -= order_term(r, *store.find(r));
                }
                bool check = store.add(r,order);
                if(!check){
                    stats.duplicates++;
                }
                stats.peak_live = std::max(stats.peak_live,(std::uint64_t)store.size());
                stats.shares_end+=order.shares;
                stats.checksum += order_term(r, order);
            }
            
        }

        else if(char(p[pos+2]) == 'U'){
             if(read_be<std::uint16_t,2>(p+pos) != 35){
                return false;
            }
            else{
                auto r_old = read_be<std::uint64_t,8>(p+pos+2+11);
                auto r_new = read_be<std::uint64_t,8>(p+pos+2+19);
                Order* ptr = store.find(r_old);
                 stats.replaces++;
                if(ptr == nullptr){
                    stats.missing++;
                }
                else{
                    stats.shares_end -= ptr -> shares;
                    stats.checksum -= order_term(r_old, *ptr);
                   auto a = ptr -> side;
                   auto b = ptr -> stock_locate;
                   store.remove(r_old);
                   order.side = a;
                   order.stock_locate = b; 
                  order.shares = read_be<std::uint32_t,4>(p+pos+27+2);
                  stats.shares_end += order.shares;
                  order.price = read_be<std::uint32_t,4>(p+pos+31+2);
                   bool check = store.add(r_new,order);    
                   if(!check){
                    stats.duplicates++;
                   }
                   stats.checksum += order_term(r_new, order);
                }
            }
        }
        else if(char(p[pos+2]) == 'E'){
            if(read_be<std::uint16_t,2>(p+pos) != 31){
                return false;
            }
            else{
                stats.executes++;
                 auto r = read_be<std::uint64_t,8>(p+pos+11+2);
                 Order* ptr = store.find(r);
                if(ptr == nullptr){
                    stats.missing++;
                }
                else{
                    if(ptr -> shares <= read_be<std::uint32_t,4>(p+pos+2+19)){
                        stats.shares_end -= ptr -> shares;
                        stats.checksum -= order_term(r, *ptr);
                        store.remove(r);
                    }
                    else{
                        stats.shares_end -=read_be<std::uint32_t,4>(p+pos+2+19) ;
                        stats.checksum -= std::uint64_t(read_be<std::uint32_t,4>(p+pos+2+19)) * 31;
                         ptr -> shares -= read_be<std::uint32_t,4>(p+pos+2+19);
                    }
                }
            }
        }
        else if(char(p[pos+2]) == 'C'){
            if(read_be<std::uint16_t,2>(p+pos) != 36){
                return false;
            }
            else{
                stats.executes++;
                auto r = read_be<std::uint64_t,8>(p+pos+11+2);
                Order* ptr = store.find(r);
                if(ptr == nullptr){
                    stats.missing++;
                }
               else  if(ptr -> shares<=read_be<std::uint32_t,4>(p+pos+2+19)){
                  stats.shares_end -= ptr -> shares;
                  stats.checksum -= order_term(r, *ptr);
                    store.remove(r);
                }
                else{
                    ptr -> shares -= read_be<std::uint32_t,4>(p+pos+2+19);
                    stats.shares_end -= read_be<std::uint32_t,4>(p+pos+2+19);
                    stats.checksum -= std::uint64_t(read_be<std::uint32_t,4>(p+pos+2+19)) * 31;
                }
            }
        }
        else if(char(p[pos+2]) == 'X'){
            if(read_be<std::uint16_t,2>(p+pos) != 23){
                return false;
            }
            else{
                stats.cancels++;
                auto r = read_be<std::uint64_t,8>(p+pos+2+11);
                Order* ptr = store.find(r);
                if(ptr == nullptr){
                    stats.missing++;
                }
                else if(ptr -> shares <= read_be<std::uint32_t,4>(p+pos+2+19)){
                      stats.shares_end -= ptr -> shares;
                      stats.checksum -= order_term(r, *ptr);
                    store.remove(r);
                }
                else{
                    stats.shares_end -= read_be<std::uint32_t,4>(p+pos+2+19);
                    stats.checksum -= std::uint64_t(read_be<std::uint32_t,4>(p+pos+2+19)) * 31;
                    ptr -> shares -= read_be<std::uint32_t,4>(p+pos+2+19);
                }
            }
        }
        else if(char(p[pos+2]) == 'D'){
            if(read_be<std::uint16_t,2>(p+pos) != 19){
                return false;
            }
            else{
            auto r = read_be<std::uint64_t,8>(p+pos+2+11);
            Order* ptr = store.find(r);
            if(ptr == nullptr){
                stats.missing++;
            }
            else{
                  stats.shares_end -= ptr -> shares;
                  stats.checksum -= order_term(r, *ptr);
                    store.remove(r);
            }
             stats.deletes++;
                }
        }
        else{
            return false;
        }
        return true;
}

template<class T>
BookStats run_book(T& store,const std::uint8_t* p,std::size_t size){
    BookStats stats;
    std::uint64_t pos =0;
    while(pos + 2 <= size){
        std::uint64_t length = read_be<std::uint16_t,2>(p+pos);
        if(length + pos + 2 > size){
            break;
        }
        apply_message(store, stats, p, pos, length);
        pos += length+2;
        stats.live_end = store.size();
    }
    return stats;
}


// Current time in ns. On macOS, std::chrono::steady_clock (libstdc++) only has 1 us resolution,
// so the batch timer uses the system's raw uptime clock there (about 42 ns resolution).
inline std::uint64_t now_ns(){
#if defined(__APPLE__)
    return clock_gettime_nsec_np(CLOCK_UPTIME_RAW);
#else
    return std::uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
        std::chrono::steady_clock::now().time_since_epoch()).count());
#endif
}

// The same replay, timed in batches of `batch` consecutive book messages. For every batch, the
// time per message in ns is appended to `ns_per_msg` (the last batch may be shorter).
template<class T>
BookStats run_book_batched(T& store,const std::uint8_t* p,std::size_t size,std::size_t batch,
                           std::vector<double>& ns_per_msg){
    BookStats stats;
    ns_per_msg.clear();
    ns_per_msg.reserve(size / 21 / batch + 2);   // a book message is at least 21 bytes framed
    std::uint64_t pos = 0;
    std::size_t in_batch = 0;
    std::uint64_t t0 = now_ns();
    while(pos + 2 <= size){
        std::uint64_t length = read_be<std::uint16_t,2>(p+pos);
        if(length + pos + 2 > size){
            break;
        }
        if(apply_message(store, stats, p, pos, length)){
            if(++in_batch == batch){
                std::uint64_t t1 = now_ns();
                ns_per_msg.push_back(double(t1 - t0) / double(in_batch));
                in_batch = 0;
                t0 = t1;
            }
        }
        pos += length+2;
        stats.live_end = store.size();
    }
    if(in_batch > 0){
        std::uint64_t t1 = now_ns();
        ns_per_msg.push_back(double(t1 - t0) / double(in_batch));
    }
    return stats;
}
