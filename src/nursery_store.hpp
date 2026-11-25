#pragma once
#include"hash_store.hpp"
#include"order.hpp"
#include<optional>
#include<vector>
#include<cstdint> 
#include<array>
#include<algorithm>

struct Slot{
    std::uint64_t r;
    Order order;
};

template<class Old>
class BasicNursery{
    private:
      Old live;
    std::size_t window;
  std::vector<std::vector<std::optional<Slot>>> nursery_store;
  std::array<std::uint64_t,4> max_ref_stream{};
  std::uint64_t Promotions = 0;
  std::uint64_t Count = 0;
    public:
    explicit BasicNursery(std::size_t W) : window(W),nursery_store(4,std::vector<std::optional<Slot>>(W)){};
    inline void remove(std::uint64_t r){
         auto& box =   nursery_store[r%4][((r/4)&(window - 1))];
            if(box.has_value() && box -> r == r){
                box = std::nullopt;
                Count--;
            }
            else{
                Order* ptr = live.find(r);
                if(ptr != nullptr){
                    Count--;
                    live.remove(r);
                }
            }
    }

   inline bool add(std::uint64_t r,const Order& order){
    Slot slot;
    slot.r = r;
    slot.order = order;
     auto& box =   nursery_store[r%4][((r/4)&(window - 1))];
     // r is bigger than every ref ever added in its stream, so it cannot be live anywhere:
     // the lookup in the old generation can be skipped.
     bool is_new = r > max_ref_stream[r%4];
        if(!box.has_value()){
            if(is_new || live.find(r) == nullptr){
                box = slot;
                Count++;
                max_ref_stream[r%4] = std::max(r,max_ref_stream[r%4]);
                return true;
            }
            else{
                live.add(r,order);
                return false;
            }
        }
        else if(box -> r == r){
             box -> order   = order;
             return false;
        }
        else{
            if(is_new || live.find(r) == nullptr){
                Promotions++;
                live.add(box -> r,box -> order);
                box -> r = r;
                box -> order = order;
                Count++;
                max_ref_stream[r%4] = std::max(r,max_ref_stream[r%4]);
                return true;
            }
            else{
                live.add(r,order);
                return false;
            }
        }
    }
    inline Order* find(std::uint64_t r){
       auto& box = nursery_store[r%4][((r/4)&(window - 1))];
       if(box.has_value() && box -> r == r){
        return &box->order;
       }
        return live.find(r);
    }
    inline std::size_t size() const{
            return Count;
}
    inline std::uint64_t promotions() const{
        return Promotions;
    }
};
using NurseryStore = BasicNursery<HashStore>;