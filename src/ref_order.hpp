#pragma once
#include<cstddef>
#include"bytes.hpp"
#include"itch.hpp"
#include<cstdint>

struct RefStats{
    std::uint64_t new_orders = 0;
    std::uint64_t increasing = 0;
    std::uint64_t below_max = 0;
    std::uint64_t largest_drop = 0;
    std::uint64_t gap_one =0 ;
    std::uint64_t largest_gap = 0;
    std::uint64_t min_ref = 0;
    std::uint64_t max_ref = 0;
};

struct RefReport{
    RefStats all;
    RefStats stream[4];
};


inline void add_ref(RefStats& today,std::size_t r){
    today.new_orders++;
    if(today.new_orders == 1){
        today.max_ref = r;
        today.min_ref = r;
        today.increasing++;
    }
    else{
        if(r > today.max_ref){
            if(r - today.max_ref == 1){
                today.gap_one++;
            }
            if(r - today.max_ref > today.largest_gap){
                today.largest_gap = r - today.max_ref;
            }
            today.max_ref = r;
            today.increasing++;
        }
        else{
            today.below_max++;
            if(r < today.min_ref)today.min_ref = r;
            if(today.max_ref - r > today.largest_drop){
                today.largest_drop = today.max_ref - r;
            }
        }
    }
}

inline RefReport ref_order_report(const std::uint8_t* p,std::size_t size){
    std::uint64_t pos = 0;
    RefReport report;

    while(pos+2 <= size){
        std::uint64_t r = report.all.max_ref;
        std::uint64_t length = read_be<std::uint16_t,2>(p+pos);
        if(2 + pos +length > size){
            break;
        }
        if(char(p[pos+2]) == 'A'){
            if(read_be<std::uint16_t,2>(p+pos) != 36){
                pos += length+2;
                continue;
            }
            else{
                r = read_be<std::uint64_t,8>(p+pos+11+2);
                add_ref(report.all,r);
                add_ref(report.stream[r%4],r);
            }
        }
        else if(char(p[pos+2]) == 'F'){
             if(read_be<std::uint16_t,2>(p+pos) != 40){
                    pos += length+2;
                    continue;
                }
                else{
                   r = read_be<std::uint64_t,8>(p+pos+2+11);
                     add_ref(report.all,r);
                     add_ref(report.stream[r%4],r);
                }
        }

        else if(char(p[pos+2]) == 'U'){
            if(read_be<std::uint16_t,2>(p+pos) != 35){
                    pos += length+2;
                    continue;
                }
                else{
                    r = read_be<std::uint64_t,8>(p+pos+2+19);
                    add_ref(report.all,r);
                    add_ref(report.stream[r%4],r);
                }
        }
        pos = pos + length + 2;
    }

    return report;
}

inline RefStats ref_order_stats(const std::uint8_t* p,std::size_t size){
        std::uint64_t pos = 0;
        RefStats today;

        while(pos + 2 <= size){
            std::uint64_t r = today.max_ref;
            std::uint16_t length = read_be<std::uint16_t,2>(p+pos);
            if(pos + length + 2 > size){
                break;
            }
           
            if(char(p[pos+2]) == 'A'){
                if(read_be<std::uint16_t,2>(p+pos) != 36){
                    pos += length+2;
                    continue;
                }
                else{
                   r = read_be<std::uint64_t,8>(p+pos+2+11);
                    add_ref(today,r);
                    }
                }
            else if(char(p[pos+2]) == 'F'){
                if(read_be<std::uint16_t,2>(p+pos) != 40){
                    pos += length+2;
                    continue;
                }
                else{
                   r = read_be<std::uint64_t,8>(p+pos+2+11);
                    add_ref(today,r);
                }
            }
            else if(char(p[pos+2]) == 'U'){
                if(read_be<std::uint16_t,2>(p+pos) != 35){
                    pos += length+2;
                    continue;
                }
                else{
                   r = read_be<std::uint64_t,8>(p+pos+2+19);
                    add_ref(today,r);
                }
            }
            pos = pos + length + 2;
        }
        return today;
}