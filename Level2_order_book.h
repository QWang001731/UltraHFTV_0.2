#pragma once
#include <cstdint>
#include <iostream>
#include <map>
#include <string>
#include "read_big_endian_number.h"
#include "memory_pool.h"
#include "flat_map.h"
#include "tickBookSide.h"
#include "Order.h"

class Level2_Order_Book
{
public:
    uint32_t stock_id_;
    std::string symbol_;
    Flat_map<20> orders_;
    Memory_pool<Order, 1 << 20> mem_pool;

    TickBookSide<false> asks_;
    TickBookSide<true>  bids_;

    Level2_Order_Book(std::string symbol, uint32_t stock_id);
    ~Level2_Order_Book();
    bool Add_order(const uint8_t* p);
    bool Delete_order(const uint8_t* p);
    bool Execute_order(const uint8_t* p);
    bool Cancel_order(const uint8_t* p);
    bool Replace_order(const uint8_t* p);
    bool Validate() const;
    void Print_summary() const;
};

Level2_Order_Book::Level2_Order_Book(std::string symbol, uint32_t stock_id)
    : stock_id_(stock_id), symbol_(std::move(symbol))
{}

Level2_Order_Book::~Level2_Order_Book() = default;

bool Level2_Order_Book::Add_order(const uint8_t* p)
{
    const uint64_t order_id = read_be::read_be64(p + 11);
    const uint32_t shares   = read_be::read_be32(p + 20);
    const uint32_t price    = read_be::read_be32(p + 32);
    const Side     side     = (p[19] == 'B') ? Side::Buy : Side::Sell;

    MemPoolNode<Order>* order_ptr = mem_pool.allocate(order_id, shares, price, stock_id_, side);
    if (order_ptr == nullptr) [[unlikely]]
    {
        return false;
    }

    orders_.add_order(order_id, order_ptr);

    if (side == Side::Buy)
        bids_.add(price, shares);
    else
        asks_.add(price, shares);

    return true;
}

bool Level2_Order_Book::Delete_order(const uint8_t* p)
{
    const uint64_t order_id = read_be::read_be64(p + 11);
    MemPoolNode<Order>* node_ptr = orders_.find(order_id);
    if (node_ptr == nullptr) [[unlikely]]
    {
        return false;
    }

    const Side     side   = node_ptr->data->side_;
    const uint32_t price  = node_ptr->data->price_;
    const uint32_t shares = node_ptr->data->shares_;

    orders_.delete_order(order_id);
    mem_pool.deallocate(node_ptr);

    if (side == Side::Buy)
        bids_.reduce(price, shares);
    else
        asks_.reduce(price, shares);

    return true;
}

bool Level2_Order_Book::Execute_order(const uint8_t* p)
{
    const uint64_t order_id = read_be::read_be64(p + 11);
    const uint32_t shares   = read_be::read_be32(p + 19);
    MemPoolNode<Order>* node_ptr = orders_.find(order_id);
    if (node_ptr == nullptr) [[unlikely]]
    {
        return false;
    }

    Order* ord = node_ptr->data;
    if (ord->shares_ < shares) [[unlikely]]
    {
        return false;
    }

    const Side     side  = ord->side_;
    const uint32_t price = ord->price_;
    ord->shares_ -= shares;

    if (ord->shares_ == 0)
    {
        orders_.delete_order(order_id);
        mem_pool.deallocate(node_ptr);
    }

    if (side == Side::Buy)
        bids_.reduce(price, shares);
    else
        asks_.reduce(price, shares);

    return true;
}

bool Level2_Order_Book::Cancel_order(const uint8_t* p)
{
    const uint64_t order_id      = read_be::read_be64(p + 11);
    const uint32_t cancel_shares = read_be::read_be32(p + 19);
    MemPoolNode<Order>* node_ptr = orders_.find(order_id);
    if (node_ptr == nullptr) [[unlikely]]
    {
        return false;
    }

    Order* ord = node_ptr->data;
    if (ord->shares_ < cancel_shares) [[unlikely]]
    {
        return false;
    }

    const Side     side  = ord->side_;
    const uint32_t price = ord->price_;
    ord->shares_ -= cancel_shares;

    if (ord->shares_ == 0)
    {
        orders_.delete_order(order_id);
        mem_pool.deallocate(node_ptr);
    }

    if (side == Side::Buy)
        bids_.reduce(price, cancel_shares);
    else
        asks_.reduce(price, cancel_shares);

    return true;
}

bool Level2_Order_Book::Replace_order(const uint8_t* p)
{
    const uint64_t original_order_id = read_be::read_be64(p + 11);
    const uint64_t new_order_id      = read_be::read_be64(p + 19);
    const uint32_t new_shares        = read_be::read_be32(p + 27);
    const uint32_t new_price         = read_be::read_be32(p + 31);

    MemPoolNode<Order>* node_ptr = orders_.find(original_order_id);
    if (node_ptr == nullptr) [[unlikely]]
    {
        return false;
    }

    Order* ord = node_ptr->data;
    const Side     side            = ord->side_;
    const uint32_t original_shares = ord->shares_;
    const uint32_t original_price  = ord->price_;

    ord->order_id_ = new_order_id;
    ord->shares_   = new_shares;
    ord->price_    = new_price;

    if (new_order_id != original_order_id) [[likely]]
    {
        orders_.delete_order(original_order_id);
        orders_.add_order(new_order_id, node_ptr);
    }

    if (new_price == original_price)
    {
        if (side == Side::Buy)
            bids_.modify_same_price(original_price, original_shares, new_shares);
        else
            asks_.modify_same_price(original_price, original_shares, new_shares);
    }
    else
    {
        if (side == Side::Buy)
        {
            bids_.reduce(original_price, original_shares);
            bids_.add(new_price, new_shares);
        }
        else
        {
            asks_.reduce(original_price, original_shares);
            asks_.add(new_price, new_shares);
        }
    }

    return true;
}

bool Level2_Order_Book::Validate() const
{
    std::map<uint32_t, uint64_t> expected_asks;
    std::map<uint32_t, uint64_t, std::greater<uint32_t>> expected_bids;

    bool valid = true;
    orders_.for_each([&](uint64_t order_id, const MemPoolNode<Order>* node_ptr) {
        if (!valid) return;
        if (node_ptr == nullptr || node_ptr->data == nullptr)
        {
            valid = false;
            return;
        }
        const Order& order = *(node_ptr->data);
        if (order.order_id_ != order_id || order.shares_ == 0)
        {
            valid = false;
            return;
        }
        if (order.side_ == Side::Buy)
            expected_bids[order.price_] += order.shares_;
        else
            expected_asks[order.price_] += order.shares_;
    });

    if (!valid) return false;
    if (expected_bids.size() != bids_.size() || expected_asks.size() != asks_.size())
        return false;

    for (const auto& [price, expected_shares] : expected_bids)
    {
        if (bids_.find_shares(price) != expected_shares) return false;
    }
    for (const auto& [price, expected_shares] : expected_asks)
    {
        if (asks_.find_shares(price) != expected_shares) return false;
    }

    // 反向确认没有 0 股残留档位
    bids_.for_each_level([&](uint32_t, uint32_t shares) {
        if (shares == 0) valid = false;
    });
    asks_.for_each_level([&](uint32_t, uint32_t shares) {
        if (shares == 0) valid = false;
    });

    return valid;
}

void Level2_Order_Book::Print_summary() const
{
    uint64_t bid_shares = 0;
    uint64_t ask_shares = 0;

    bids_.for_each_level([&](uint32_t, uint32_t shares) { bid_shares += shares; });
    asks_.for_each_level([&](uint32_t, uint32_t shares) { ask_shares += shares; });

    std::cout << "\nOrder book summary for " << symbol_ << ":\n"
              << "Active orders: " << orders_.size() << '\n'
              << "Bid levels: " << bids_.size()
              << " (total shares: " << bid_shares << ")\n"
              << "Ask levels: " << asks_.size()
              << " (total shares: " << ask_shares << ")\n";

    constexpr size_t SUMMARY_LEVELS = 5;
    auto top_bids = bids_.top_levels(SUMMARY_LEVELS);
    auto top_asks = asks_.top_levels(SUMMARY_LEVELS);

    std::cout << "Top bids (price, shares):\n";
    if (top_bids.empty())
    {
        std::cout << "  (none)\n";
    }
    else
    {
        for (const auto& lvl : top_bids)
            std::cout << "  " << lvl.price_ << ", " << lvl.shares_ << '\n';
    }

    std::cout << "Top asks (price, shares):\n";
    if (top_asks.empty())
    {
        std::cout << "  (none)\n";
    }
    else
    {
        for (const auto& lvl : top_asks)
            std::cout << "  " << lvl.price_ << ", " << lvl.shares_ << '\n';
    }
}
