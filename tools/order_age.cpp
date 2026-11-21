#include<fstream>
#include<iostream>
#include"order_age.hpp"
#include<vector>
#include<chrono>
#include<iomanip>

int main(int argc,char** argv){
    if(argc != 2){
        std::cerr << "usage : order_age <file>" << '\n';
        return 1;
    }

    const char* path = argv[1];
    std::ifstream in(path,std::ios::binary);
    if(!in){
        std::cerr << "can not open  " << path << '\n';
        return 1;
    }
    in.seekg(0,std::ios::end);
    std::size_t size = in.tellg();
    in.seekg(0,std::ios::beg);

    std::vector<uint8_t> buffer(size);
    in.read(reinterpret_cast<char*>(buffer.data()),size);
    

    auto start = std::chrono::steady_clock::now();
    AgeStats res = order_ages(buffer.data(),size);
    auto end = std::chrono::steady_clock::now();

    auto time_ms = std::chrono::duration<double,std::milli>(end - start).count();

  std::cout << "touches   " << res.touches << '\n';
std::cout << "future    " << res.future  << '\n';
std::cout << "max_age   " << res.max_age << '\n';

std::uint64_t aged = res.touches - res.future;   // touches that have an age

//understand this later 
int last = -1;
for (int k = 64; k >= 0; --k) {
    if (res.bucket[k] != 0) { last = k; break; }
}

std::cout << std::fixed << std::setprecision(2);
std::uint64_t running = 0;
for (int k = 0; k <= last; ++k) {
    std::uint64_t upper = (k == 0) ? 0 : (k == 64 ? ~std::uint64_t{0}
                                                  : (std::uint64_t{1} << k) - 1);
    running += res.bucket[k];
    double pct = 100.0 * double(running) / double(aged);
    std::cout << "<= " << std::setw(20) << std::left << upper
              << std::setw(12) << res.bucket[k] << pct << '\n';
}
}