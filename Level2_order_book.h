#pragma  once
#include <cstdint>
#include <string>
#include "read_big_endian_number.h"
#include "memory_pool.h"
#include "flat_map.h"
#include "flatBookSide.h"
#include <iostream>
#include "Order.h"
#include <unordered_map>
#include <map>

class Level2_Order_Book
{
    private:

        
    public:
        uint32_t stock_id_;
        std::string symbol_;
        Flat_map<20> orders_;
        Memory_pool<Order, 1<<20 > mem_pool;
        FlatBookSide<false>asks_;
        FlatBookSide<true> bids_;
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
{
    symbol_ =std::move(symbol);
    stock_id_ = stock_id;

}

bool Level2_Order_Book::Add_order(const uint8_t* p)
{
    uint64_t order_id = read_be::read_be64(p + 11);
    uint32_t shares = read_be::read_be32(p + 20);
    uint32_t price = read_be::read_be32(p + 32);
    Side side = p[19] == 'B' ? Side::Buy : Side::Sell;
    
    MemPoolNode<Order>*order_ptr = mem_pool.allocate(order_id,
    shares,
    price,
    stock_id_,
    side);

    if(order_ptr == nullptr)
    {
        std::cerr<<"memory pool full when allocated for order_id "<< order_id <<endl;
        return false;
    }
    
    orders_.add_order(order_id, order_ptr);
    
    if(side == Side::Buy)
    {
        bids_.find_or_insert(price, shares);
    }
    else
    {
        asks_.find_or_insert(price, shares);
    }

    return true;
}

bool Level2_Order_Book::Delete_order(const uint8_t* p)
{
    uint64_t order_id = read_be::read_be64(p + 11);
    MemPoolNode<Order>* node_ptr = orders_.find(order_id);

    if (node_ptr == nullptr)
        return false;

    if (node_ptr->data == nullptr) [[unlikely]]
    {
        std::cerr << "[Delete_order] node_ptr->data is null, order_id=" << order_id << '\n';
        return false;
    }

    Side side = node_ptr->data->side_;
    uint32_t price = node_ptr->data->price_;
    uint32_t shares = node_ptr->data->shares_;
    orders_.delete_order(order_id);
    mem_pool.deallocate(node_ptr);

    Price_level* level = (side == Side::Buy) ? bids_.find(price) : asks_.find(price);
    if (level == nullptr) [[unlikely]]
    {
        std::cerr << "[Delete_order] level not found: side="
                  << (side == Side::Buy ? 'B' : 'S')
                  << " price=" << price << " shares=" << shares
                  << " order_id=" << order_id
                  << " bids=" << bids_.size() << " asks=" << asks_.size() << '\n';
        return false;
    }

    if (level->shares_ == shares)
    {
        if (side == Side::Buy) 
            bids_.erase(price);
        else
             asks_.erase(price);
    }
    else
    {
        level->shares_ -= shares;
    }

    return true;
}

bool Level2_Order_Book::Execute_order(const uint8_t *p)
{
    uint64_t order_id = read_be::read_be64(p + 11);
    uint32_t shares = read_be::read_be32(p + 19);
    MemPoolNode<Order>* node_ptr = orders_.find(order_id);

    if (node_ptr == nullptr) [[unlikely]]
    {
        //std::cerr << "order ID :" << order_id << " does not exist\n";
        return false;
    }

    if (node_ptr->data->shares_ < shares) [[unlikely]]
    {
        std::cerr << "order ID :" << order_id << " executed more shares than stored\n";
        return false;
    }

    // 1. 先把所有需要用到的字段拷出来，再决定是否 deallocate
    Side side = node_ptr->data->side_;
    uint32_t price = node_ptr->data->price_;
    node_ptr->data->shares_ -= shares;

    if (node_ptr->data->shares_ == 0)
    {
        orders_.delete_order(order_id);
        mem_pool.deallocate(node_ptr);
    }

    // 2. 更新价格档位（顺手判空防呆）
    if (side == Side::Buy)
    {
        Price_level* level = bids_.find(price);
        if (level == nullptr) [[unlikely]] return false;
        if (level->shares_ == shares)
            bids_.erase(price);
        else
            level->shares_ -= shares;
    }
    else
    {
        Price_level* level = asks_.find(price);
        if (level == nullptr) [[unlikely]] return false;
        if (level->shares_ == shares)
            asks_.erase(price);
        else
            level->shares_ -= shares;
    }

    return true;
}


bool Level2_Order_Book:: Cancel_order(const uint8_t* p)
{
    uint64_t order_id = read_be::read_be64(p + 11);
    u_int32_t cancelshares_ = read_be::read_be32(p + 19);
    MemPoolNode<Order>* node_ptr = orders_.find(order_id);

    if(node_ptr != nullptr)[[likely]]
    {
        Side side = node_ptr->data->side_;
        uint32_t price = node_ptr->data->price_;

        if(node_ptr->data->shares_ < cancelshares_)
        {
            std::cerr<<"order ID :" <<order_id<<" cancled more shares than stored\n";
            return false;
        }

        node_ptr->data->shares_ -= cancelshares_;
        
        if(node_ptr->data->shares_ == 0)
        {
            orders_.delete_order(order_id);
            mem_pool.deallocate(node_ptr);
        }

        if(side == Side::Buy)
        {
            Price_level * NodePtr = bids_.find(price);
            if( NodePtr->shares_ == cancelshares_)
            {
                bids_.erase(price);
            }
            else
            {
                NodePtr->shares_ -= cancelshares_;
            }
        }

        else
        {
            Price_level* NodePtr = asks_.find(price);
            if( NodePtr->shares_ == cancelshares_)
            {
                asks_.erase(price);
            }
            else
            {
                NodePtr->shares_ -= cancelshares_;
            }
        }

        return true;
    }
    else
    {
        //std::cerr<<"Cancle order : order ID " <<order_id<<" does not exist "<<endl;
        return false;
    }
}

bool Level2_Order_Book::Replace_order(const uint8_t *p)
{
    uint64_t original_order_id_ = read_be::read_be64(p + 11);
    uint64_t neworder_id_ = read_be::read_be64(p + 19);
    uint32_t newshares_ = read_be::read_be32(p + 27);
    uint32_t newprice_ = read_be::read_be32(p + 31);
    
    MemPoolNode<Order>* original_node_ptr = orders_.find(original_order_id_);

    if(original_node_ptr != nullptr)[[likely]]
    {
        Side side = original_node_ptr->data->side_;
        uint32_t originalshares_ = original_node_ptr->data->shares_;
        uint32_t originalprice_ = original_node_ptr->data->price_;

        orders_.delete_order(original_order_id_);
        mem_pool.deallocate(original_node_ptr);

        if(side == Side::Buy)
        {
            Price_level* NodePtr = bids_.find(originalprice_);
            if( NodePtr->shares_ == originalshares_)
            {
                bids_.erase(originalprice_);
            }
            else
            {
                NodePtr->shares_ -= originalshares_;
            }
        }
        else
        {
            Price_level* NodePtr = asks_.find(originalprice_);
            if( NodePtr->shares_ == originalshares_)
            {
                asks_.erase(originalprice_);
            }
            else
            {
                NodePtr->shares_ -= originalshares_;
            }
        }
        
        MemPoolNode<Order>* newOrderNode = mem_pool.allocate(neworder_id_,newshares_,newprice_,stock_id_,side);
       if(newOrderNode == nullptr)
        {
            std::cerr<<"memory pool full when allocated for order_id "<< original_order_id_ <<endl;
            return false;
        }
        orders_.add_order(neworder_id_, newOrderNode);

        if(side == Side::Buy)
        {
            bids_.find_or_insert(newprice_,newshares_);
        }
        else
        {
            asks_.find_or_insert(newprice_,newshares_);
        }
        return true;
    }
    else
    {
        //std::cerr<<"The order ID "<<original_order_id_<<" does not refer to any order\n";
        return false;
    }  
}

bool Level2_Order_Book::Validate() const
{
    std::map<uint32_t, uint64_t> expected_asks;
    std::map<uint32_t, uint64_t, std::greater<uint32_t>> expected_bids;

    bool valid = true;
    orders_.for_each([&](uint64_t order_id, const MemPoolNode<Order>* node_ptr) 
    {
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

    if (!valid)
        return false;

    if (expected_bids.size() != bids_.size() || expected_asks.size() != asks_.size())
        return false;

    // 1. 校验每档的价格和股数完全一致
    for (const auto& [price, expected_shares] : expected_bids)
    {
        const Price_level* level = bids_.find(price);
        if (level == nullptr || level->shares_ != expected_shares)
            return false;
    }

    for (const auto& [price, expected_shares] : expected_asks)
    {
        const Price_level* level = asks_.find(price);
        if (level == nullptr || level->shares_ != expected_shares)
            return false;
    }

    // 2. 顺便校验 FlatBookSide 内部是否严格有序（BBO 在 back()）
    for (size_t i = 1; i < bids_.size(); ++i)
    {
        // Buy: 价格从低到高排列，末尾最高
        if (bids_[i - 1].price_ >= bids_[i].price_)
            return false;
    }
    for (size_t i = 1; i < asks_.size(); ++i)
    {
        // Sell: 价格从高到低排列，末尾最低
        if (asks_[i - 1].price_ <= asks_[i].price_)
            return false;
    }

    return true;
}

void Level2_Order_Book::Print_summary() const
{
    uint64_t bid_shares = 0;
    uint64_t ask_shares = 0;

    for (size_t i = 0; i < bids_.size(); ++i)
        bid_shares += bids_[i].shares_;

    for (size_t i = 0; i < asks_.size(); ++i)
        ask_shares += asks_[i].shares_;

    std::cout << "\nOrder book summary for " << symbol_ << ":\n"
              << "Active orders: " << orders_.size() << '\n'
              << "Bid levels: " << bids_.size()
              << " (total shares: " << bid_shares << ")\n"
              << "Ask levels: " << asks_.size()
              << " (total shares: " << ask_shares << ")\n";

    constexpr size_t SUMMARY_LEVELS = 5;

    // BBO 在数组末尾，所以从后往前打印 Top 5
    std::cout << "Top bids (price, shares):\n";
    if (bids_.size() == 0)
    {
        std::cout << "  (none)\n";
    }
    else
    {
        size_t count = 0;
        for (size_t i = bids_.size(); i > 0 && count < SUMMARY_LEVELS; --i, ++count)
        {
            const Price_level& level = bids_[i - 1];
            std::cout << "  " << level.price_ << ", " << level.shares_ << '\n';
        }
    }

    std::cout << "Top asks (price, shares):\n";
    if (asks_.size() == 0)
    {
        std::cout << "  (none)\n";
    }
    else
    {
        size_t count = 0;
        for (size_t i = asks_.size(); i > 0 && count < SUMMARY_LEVELS; --i, ++count)
        {
            const Price_level& level = asks_[i - 1];
            std::cout << "  " << level.price_ << ", " << level.shares_ << '\n';
        }
    }
}

Level2_Order_Book::~Level2_Order_Book(){}



