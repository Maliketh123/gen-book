#include<fstream>
#include<vector>
#include<chrono>
#include<iostream>
#include<string>
#include<algorithm>
#include"book.hpp"
#include"hash_store.hpp"
#include"nursery_store.hpp"
#include <boost/unordered/unordered_flat_map.hpp>
#include <ankerl/unordered_dense.h>

using BoostStore = MapStore<boost::unordered_flat_map<std::uint64_t, Order>>;
using DenseStore = MapStore<ankerl::unordered_dense::map<std::uint64_t, Order>>;
using NurseryFlat = BasicNursery<DenseStore>;

void Print(BookStats& it){
    std::cout << "adds: " << it.adds << '\n';
    std::cout << "executes: "  << it.executes << '\n';
    std::cout << "cancels: " << it.cancels << '\n';
    std::cout << "deletes: " << it.deletes << '\n';
    std::cout << "replaces: " << it.replaces<< '\n';
    std::cout << "missing: " << it.missing << '\n';
    std::cout << "duplicates: " << it.duplicates << '\n';
    std::cout << "live_end: " << it.live_end << '\n'; 
    std::cout << "peak_live: " << it.peak_live << '\n';
    std::cout <<"shares_end: " << it.shares_end << '\n';
    std::cout << "checksum: " <<it.checksum << '\n';
}

template<class T>
void bench(T make,const std::vector<uint8_t>& buffer){
     std::vector<double> time_ms;
    std::uint64_t check_first = 0;
    std::uint64_t book_msgs = 0;
   for(size_t i{};i<5;++i){
         auto store = make();
        auto start = std::chrono::steady_clock::now();
        
        BookStats it = run_book(store,buffer.data(),buffer.size());

        auto end = std::chrono::steady_clock::now();
        if(i == 0){
            Print(it);
            check_first = it.checksum;
            book_msgs = it.adds + it.executes + it.cancels + it.deletes + it.replaces;
        }
        if(it.checksum != check_first){
            std::cout << "MISMATCH" << '\n';
            return;
        }
         auto recorded_time = std::chrono::duration<double,std::milli>(end - start).count();
        time_ms.push_back(recorded_time);
    }
     std::sort(time_ms.begin(),time_ms.end());
    std::cout << "fastest_time: " << time_ms[0] << '\n';
    std:: cout << "median_time: " << time_ms[2] << '\n';
    std::cout << "book_msgs: " << book_msgs << '\n';
    std::cout << "ns_per_book_msg: " << time_ms[2] * 1e6 / double(book_msgs) << '\n';
}

int main(int argc,char** argv){
    if(argc < 3){
        std:: cerr << "usage: book_baseline<file> <store> [W]" << '\n';
        return 1;
    }

    const char* path = argv[1];
   std::string kind = argv[2];
    std:: ifstream in(path,std::ios::binary);
    if(!in){
        std :: cerr << "can not open " << path << '\n';
        return 1;
    }

    in.seekg(0,std::ios::end);
    std:: size_t size = in.tellg();

    in.seekg(0,std::ios::beg);

    std::vector<uint8_t> buffer(size);

    in.read(reinterpret_cast<char*>(buffer.data()),size);
    
    if(kind == "std"){
        bench([]{return HashStore{};},buffer);
    }
    else if(kind == "Boost"){
        bench([]{return BoostStore{};},buffer);
    }
    else if(kind == "Dense"){
        bench([]{return DenseStore{};},buffer);
    }
    else if(kind == "nursery_flat"){
        if(argc != 4){
            std::cerr << "Invalid argument " << '\n';
            return 1;
        }
         auto x = std::stoull(argv[3]);
        if(x == 0 || (x&(x-1)) != 0){
            std::cerr << "invalid window length " << '\n';
            return 1;
        }
        bench([x]{return NurseryFlat(x);},buffer);
    }
    else{
        std::cerr << "Unknown Branch " << '\n';
        return 1;
    }
       
    return 0;
}