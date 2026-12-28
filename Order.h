#pragma once
#include <cstdint>
enum class Side:uint8_t
{
    Buy,
    Sell
};

struct  Order 
{
    uint64_t order_id_;
    uint32_t shares_;
    uint32_t price_;
    uint32_t stock_id_;
    Side side_;
};

struct Price_level
{
    uint32_t price_ = 0;
    uint32_t shares_ = 0;
};
