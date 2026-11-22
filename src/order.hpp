#pragma once
#include<cstdint>

struct Order{
    char side;
    std::uint16_t stock_locate;
    std::uint32_t shares;
    std::uint32_t price;
};
