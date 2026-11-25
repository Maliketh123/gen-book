#pragma once
#include<unordered_map>
#include"order.hpp"

template<class Map>
class MapStore{
    private:
    Map live;
    public:
    inline bool add(std::size_t ref,const Order& order){
       auto a = live.insert_or_assign(ref,order);
       if(a.second){
        return true;
       }
       return false;
    }
    inline void remove(std::size_t ref){
        live.erase(ref);
    }
    inline std::size_t size() const {
        return live.size();
    }

    inline Order* find(std::size_t ref){
       auto it = live.find(ref);
       if(it == live.end()){
        return nullptr;
       }
       else{
        return &it -> second;
       }
    }
};
using HashStore = MapStore<std::unordered_map<std::uint64_t,Order>>;



