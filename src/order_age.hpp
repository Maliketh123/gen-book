#pragma once
#include"ref_order.hpp"
#include<bit>
#include<array>

struct AgeStats {
    std::uint64_t touches = 0;
    std::uint64_t future = 0;
    std::uint64_t max_age = 0;
    std::array<std::uint64_t,65> bucket{0};

};

inline void add_touch(AgeStats& a,RefStats stream[4],std::size_t r){
    a.touches++;
    if(stream[r%4].max_ref < r)a.future++;

    else{
        auto age = (stream[r%4].max_ref - r)/4;
        if(age > a.max_age)a.max_age = age;
        if(age == 0){
            auto buck = 0;
             a.bucket[buck]++;
        }
        else{
            auto buck = std::bit_width(age);
             a.bucket[buck]++;
        }
    }
}

inline AgeStats order_ages(const std::uint8_t* p,std::size_t size){
    std::uint64_t pos = 0;
    RefStats stream[4];
    AgeStats a;
    while(pos + 2 <= size){
        std::uint16_t length = read_be<std::uint16_t,2>(p+pos);
        if(pos + length + 2 > size){
            break;
        }
        if(char(p[pos+2]) == 'A'){
            if(read_be<std::uint16_t,2>(p+pos) != 36){
                pos += length + 2;
                continue;
            }
            else{
                std::uint64_t r = read_be<std::uint64_t,8>(p+pos+2+11);
                add_ref(stream[r%4],r);
            }
        }
        else if(char(p[pos+2]) == 'F'){
            if(read_be<std::uint16_t,2>(p + pos) != 40){
                pos += length + 2;
                continue;
            }
            else{
                auto r = read_be<std::uint64_t,8>(p+pos+2+11);
                add_ref(stream[r%4],r);
            }
        }
        else if(char(p[pos+2]) == 'U'){
            if(read_be<std::uint16_t,2>(p+pos) != 35){
                pos += length + 2;
                continue;
            }
            else{
                auto r = read_be<std::uint64_t,8>(p+pos+2+11);
                add_touch(a,stream,r);
                r = read_be<std::uint64_t,8>(p + pos+ 2 + 19);
                add_ref(stream[r%4],r);
            }
        }

        else if(char(p[pos+2]) == 'E'){
            if(read_be<std::uint16_t,2>(p+pos) != 31){
                pos += 2 +length;
                continue;
            }
            else{
                auto r = read_be<std::uint64_t,8>(p+pos+2+11);
                add_touch(a,stream,r);
            }
        }
        else if(char(p[pos+2]) == 'C'){
            if(read_be<std::uint16_t,2>(p+pos) != 36){
                pos += 2 + length;
                continue;
            }
            else{
                auto r= read_be<std::uint64_t,8>(p+pos+2+11);
                add_touch(a,stream,r);
            }
        }
        else if(char(p[pos+2]) == 'X'){
              if(read_be<std::uint16_t,2>(p+pos) != 23){
                pos += 2 + length;
                continue;
            }
             else{
                auto r= read_be<std::uint64_t,8>(p+pos+2+11);
                add_touch(a,stream,r);
            }
        }
        else if(char(p[pos+2]) == 'D'){
             if(read_be<std::uint16_t,2>(p+pos) != 19){
                pos += 2 + length;
                continue;
            }
             else{
                auto r= read_be<std::uint64_t,8>(p+pos+2+11);
                add_touch(a,stream,r);
            }
        }
        pos += length + 2;
    }
    return a;
}

