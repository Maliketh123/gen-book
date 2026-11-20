#include"ref_order.hpp"
#include<iostream>
#include<vector>
#include<chrono>
#include<fstream>

int main(int argc,char** argv){
    if(argc != 2){
        std::cerr << "usage: ref_order <file>\n";
        return 2;
    }
    const char* path = argv[1];

    std::ifstream in(path,std::ios::binary);

    if(!in){
        std::cerr << "cannot open " << '\n';
        return 1;
    }
    in.seekg(0,std::ios::end);
    std::size_t size = in.tellg();
   in.seekg(0,std::ios::beg);
    std::vector<std::uint8_t> buffer(size);
    in.read(reinterpret_cast<char*>(buffer.data()),size);

    auto start = std::chrono::steady_clock::now();
    RefStats s = ref_order_stats(buffer.data(),size);
    auto end = std::chrono::steady_clock::now();
    auto ms = std::chrono::duration<double,std::milli>(end - start).count();

    std::cout << "new_orders: " << s.new_orders << '\n';
    std::cout << "increasing: " << s.increasing << '\n';
    std::cout << "below_max: " << s.below_max << '\n';
    std::cout << "largest_drop: " << s.largest_drop << '\n';
    std::cout << "gap_one: " << s.gap_one << '\n';
    std::cout << "largest_gap: " << s.largest_gap << '\n';
    std::cout << "min_ref: " << s.min_ref << '\n';
    std::cout << "max_ref: " << s.max_ref << '\n';
    std::cout << "Elapsed_time: " << ms << '\n';
    return 0;
}