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

// Stage 7: one replay, timed in batches of 1024 book messages; prints percentiles of ns per message.
// Percentile p is the sorted value at index floor(p * (n - 1)).
template<class T>
void percentile(T make,const std::vector<uint8_t>& buffer,const std::string& name){
    const std::size_t batch = 1024;
    std::vector<double> ns;
    auto store = make();
    BookStats it = run_book_batched(store,buffer.data(),buffer.size(),batch,ns);
    std::sort(ns.begin(),ns.end());
    auto at = [&](double q){ return ns[std::size_t(q * double(ns.size() - 1))]; };
    std::cout << "store: " << name << '\n';
    std::cout << "batch: " << batch << '\n';
    std::cout << "batches: " << ns.size() << '\n';
    std::cout << "checksum: " << it.checksum << '\n';
    if(ns.empty()) return;
    double sum = 0;
    for(double v : ns) sum += v;
    std::cout << "mean: " << sum / double(ns.size()) << '\n';
    std::cout << "p50: " << at(0.5) << '\n';
    std::cout << "p90: " << at(0.9) << '\n';
    std::cout << "p99: " << at(0.99) << '\n';
    std::cout << "p99.9: " << at(0.999) << '\n';
    std::cout << "max: " << ns.back() << '\n';
}

// Calls run(make, name) with a maker for the store called `kind`. W is read from argv[warg]
// for the nursery stores. Returns 0 on success, 1 on a bad store name or window.
template<class Run>
int with_store(const std::string& kind,int argc,char** argv,int warg,Run run){
    if(kind == "std")   { run([]{return HashStore{};},kind);  return 0; }
    if(kind == "Boost") { run([]{return BoostStore{};},kind); return 0; }
    if(kind == "Dense") { run([]{return DenseStore{};},kind); return 0; }
    if(kind == "nursery" || kind == "nursery_flat"){
        if(argc != warg + 1){
            std::cerr << "usage: book_bench <file> [latency] " << kind << " <W>" << '\n';
            return 1;
        }
        auto x = std::stoull(argv[warg]);
        if(x == 0 || (x&(x-1)) != 0){
            std::cerr << "invalid window length " << x << " (must be a power of two)" << '\n';
            return 1;
        }
        if(kind == "nursery") run([x]{return NurseryStore(x);},kind);
        else                  run([x]{return NurseryFlat(x);},kind);
        return 0;
    }
    std::cerr << "unknown store " << kind << '\n';
    return 1;
}

int main(int argc,char** argv){
    if(argc < 3){
        std::cerr << "usage: book_bench <file> [latency] <store> [W]" << '\n';
        return 1;
    }

    const char* path = argv[1];
    std::ifstream in(path,std::ios::binary);
    if(!in){
        std::cerr << "can not open " << path << '\n';
        return 1;
    }
    in.seekg(0,std::ios::end);
    std::size_t size = in.tellg();
    in.seekg(0,std::ios::beg);
    std::vector<uint8_t> buffer(size);
    in.read(reinterpret_cast<char*>(buffer.data()),size);

    std::string mode = argv[2];
    if(mode == "latency"){
        if(argc < 4){
            std::cerr << "usage: book_bench <file> latency <store> [W]" << '\n';
            return 1;
        }
        return with_store(argv[3],argc,argv,4,
            [&](auto make,const std::string& name){ percentile(make,buffer,name); });
    }
    return with_store(mode,argc,argv,3,
        [&](auto make,const std::string&){ bench(make,buffer); });
}
