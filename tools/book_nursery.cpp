#include<fstream>
#include<vector>
#include<iostream>
#include<chrono>
#include<string>
#include<algorithm>
#include"book.hpp"
#include"nursery_store.hpp"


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

int main(int argc,char** argv){
    if(argc != 3){
        std::cerr << "usage: bool_nursery<file>" << '\n';
        return 1;
    }

    auto x = std::stoull(argv[2]);
    if(x == 0 || (x&(x-1)) != 0){
        std::cerr << "invalid nursery size " << '\n';
        return 1;
    }

    const char* path = argv[1];

    std::ifstream in(path,std::ios::binary);
    if(!in){
        std::cerr << "can not open: " << path << '\n';
        return 1;
    }
    in.seekg(0,std::ios::end);
    std:: size_t size = in.tellg();
    in.seekg(0,std::ios::beg);

    std::vector<uint8_t> buffer(size);
    in.read(reinterpret_cast<char*>(buffer.data()),size);

    std::vector<double> time_ms;


    std::uint64_t check_first = 0;
    std::uint64_t book_msgs = 0;

    for(size_t i{};i < 5;++i){
        NurseryStore storage(x);
        auto start = std::chrono::steady_clock::now();
        BookStats it = run_book<NurseryStore>(storage,buffer.data(),size);
        auto end = std::chrono::steady_clock::now();

        if(i == 0){
            Print(it);
                auto a = storage.promotions();
                std::cout <<"promotions: " << a << '\n';
                std::cout << "window: " << x << '\n';
             check_first = it.checksum;
            book_msgs = it.adds + it.executes + it.cancels + it.deletes + it.replaces;
        }
         if(it.checksum != check_first){
            std::cout << "MISMATCH" << '\n';
            return 1;
        }
        auto recorded_time = std::chrono::duration<double,std::milli>(end - start).count();
        time_ms.push_back(recorded_time);
    }
    std::sort(time_ms.begin(),time_ms.end());
    std::cout << "fastest_time: " << time_ms[0] << '\n';
    std:: cout << "median_time: " << time_ms[2] << '\n';
    std::cout << "book_msgs: " << book_msgs << '\n';
    std::cout << "ns_per_book_msg: " << time_ms[2] * 1e6 / double(book_msgs) << '\n';

    return 0;
}