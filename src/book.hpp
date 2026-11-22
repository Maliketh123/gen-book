#pragma once
#include"hash_store.hpp"
#include"bytes.hpp"
#include<algorithm>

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

template<class T>
BookStats run_book(T& store,const std::uint8_t* p,std::size_t size){
    Order order;
    BookStats stats;
    std::uint64_t pos =0;
    while(pos + 2 <= size){
        std::uint64_t length = read_be<std::uint16_t,2>(p+pos);
        if(length + pos + 2 > size){
            break;
        }

        if(char(p[pos+2]) == 'A'){
            if(read_be<std::uint16_t,2>(p+pos) != 36){
                pos += length + 2;
                continue;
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
                pos+=length+2;
                continue;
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
                pos+=length+2;
                continue;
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
                pos+=length+2;
                continue;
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
                pos+=length+2;
                continue;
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
                pos+=length+2;
                continue;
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
                pos+=length+2;
                continue;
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
        pos += length+2;
        stats.live_end = store.size();
    }
    return stats;
}
