#include<fstream>
#include<vector>
#include<iostream>
#include<chrono>
#include"book.hpp"

int main(int argc,char** argv){
    if(argc != 2){
        std:: cerr << "usage: book_baseline<file>" << '\n';
        return 1;
    }

    const char* path = argv[1];
    std:: ifstream in(path,std::ios::binary);
    if(!in){
        std :: cerr << "can not open the file" << '\n';
        return 1;
    }
    in.seekg(0,std::ios::end);
    std:: size_t size = in.tellg();
    in.seekg(0,std::ios::beg);

    std::vector<uint8_t> buffer(size);
    in.read(reinterpret_cast<char*>(buffer.data()),size);
    HashStore store;
    auto start = std::chrono::steady_clock::now();
    BookStats it = run_book<HashStore>(store,buffer.data(),size);
    auto end = std::chrono::steady_clock::now();
    auto time_ms = std::chrono::duration<double,std::milli>(end - start).count();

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
    std::cout << "elapsed_time: " << time_ms << '\n';

    return 0;

}