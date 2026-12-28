#include <cstdint>
#include <cstring>
#include <string>
#include <unordered_map>
#include <map>
#include "read_big_endian_number.h"
#include "memory_pool.h"
#include "flat_map.h"
#include "flatBookSide.h"
#include <iostream>
#pragma  once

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
    uint32_t shares_=0;
    uint32_t price_=0;
};

class Level2_Order_Book
{
    private:
        uint32_t stock_id_;
        std::string symbol_;
        Flat_map<20> orders_;
        Memory_pool<Order, 1<<20> mem_pool;
        FlatBookSide<false>asks_;
        FlatBookSide<true> bids_;
        
    public:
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
    side,
    stock_id_);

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

    if( node_ptr == nullptr)
    {
        return false;
    }
    else
    {
        Side side = node_ptr->data->side_;
        uint32_t price = node_ptr->data->price_;
        uint32_t shares = node_ptr->data->shares_;
        orders_.delete_order(order_id);
        mem_pool.deallocate(node_ptr);
        
        if(side == Side::Buy)
        {
            MemPoolNode<Order>* NodePtr = bids_.find(price);
            if( NodePtr->data->shares_ == shares)
            {
                bids_.erase(price);
            }
            else
            {
                NodePtr->data->shares_ -= shares;
            }
        }
        else
        {
            MemPoolNode<Order>* NodePtr = asks_.find(price);
            if( NodePtr->data->shares_ == shares)
            {
                asks_.erase(price);
            }
            else
            {
                NodePtr->data->shares_ -= shares;
            }
        }
        return true;
    }
}

bool Level2_Order_Book::Execute_order(const uint8_t *p)
{
    uint64_t order_id = read_be::read_be64(p + 11);
    uint32_t shares = read_be::read_be32(p + 19);
    MemPoolNode<Order>* node_ptr = orders_.find(order_id);
    
    if(node_ptr != nullptr)[[likely]]
    {        
        if(node_ptr -> data->shares_ < shares)
        {
            std::cerr<<"order ID :" <<order_id<<" execueted more shares than stored\n";
            return false;
        }
        node_ptr -> data->shares_ -= shares;

        if(node_ptr -> data->shares_ == 0)
        {
            orders_.delete_order(order_id);
            mem_pool.deallocate(node_ptr);
        }

        Side side = node_ptr->data->side_;
        uint32_t price = node_ptr->data->price_;
        
        if(side == Side::Buy)
        {
            MemPoolNode<Order>* NodePtr = bids_.find(price);
            if( NodePtr->data->shares_ == shares)
            {
                bids_.erase(price);
            }
            else
            {
                NodePtr->data->shares_ -= shares;
            }
        }
        else
        {
            MemPoolNode<Order>* NodePtr = asks_.find(price);
            if( NodePtr->data->shares_ == shares)
            {
                asks_.erase(price);
            }
            else
            {
                NodePtr->data->shares_ -= shares;
            }
        }
        return true;
    }

    else
    {
        std::cerr<<"order ID :" <<order_id<<" does not exist\n";
        return false;
    }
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
            orders_.erase(order_id);
        }

        if(side == Side::Buy)
        {
            MemPoolNode<Order>* NodePtr = bids_.find(price);
            if( NodePtr->data->shares_ == shares)
            {
                bids_.erase(price);
            }
            else
            {
                NodePtr->data->shares_ -= shares;
            }
        }

        else
        {
            MemPoolNode<Order>* NodePtr = asks_.find(price);
            if( NodePtr->data->shares_ == shares)
            {
                asks_.erase(price);
            }
            else
            {
                NodePtr->data->shares_ -= shares;
            }
        }

        return true;
    }
    else
    {
        std::cerr<<"Cancle order : order ID " <<order_id<<" does not exist "<<endl;
        return false;
    }
}

bool Level2_Order_Book::Replace_order(const uint8_t *p)
{
    uint64_t original_order_id_ = read_be::read_be64(p + 11);
    uint64_t neworder_id_ = read_be::read_be64(p + 19);
    uint32_t newshares_ = read_be::read_be32(p + 27);
    uint32_t newprice_ = read_be::read_be32(p + 31);
    
    OrderNode* original_node_ptr = orders_.find(original_order_id_);

    if(original_node_ptr != nullptr)[[likely]]
    {
        Side side = original_node_ptr->data->side_;
        uint32_t originalshares_ = original_node_ptr->data->shares_;
        uint32_t originalprice_ = original_node_ptr->data->price_;

        orders_.erase(original_order_id_);
        mem_pool.deallocate(original_node_ptr);

        if(side == Side::Buy)
        {
            MemPoolNode<Order>* NodePtr = bids_.find(price);
            if( NodePtr->data->shares_ == originalshares_)
            {
                bids_.erase(price);
            }
            else
            {
                NodePtr->data->shares_ -= originalshares_;
            }
        }
        else
        {
            MemPoolNode<Order>* NodePtr = asks_.find(price);
            if( NodePtr->data->shares_ == originalshares_)
            {
                asks_.erase(price);
            }
            else
            {
                NodePtr->data->shares_ -= originalshares_;
            }
        }
        
        OrderNode* newOrderNode = mem_pool.allocate(neworder_id_,newshares_,newprice_,side,stock_id_);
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
        std::cerr<<"The order ID "<<original_order_id_<<" does not refer to any order\n";
        return false;
    }  
}


bool Level2_Order_Book::Validate() const
{
    std::map<uint32_t, uint64_t> expectedasks_;
    std::map<uint32_t, uint64_t, std::greater<uint32_t>> expectedbids_;

    for (const auto& [order_id, order] : orders_)
    {
        if (order.shares_ == 0)
            return false;

        if (order.side_ == Side::Buy)
            expectedbids_[order.price_] += order.shares_;
        else
            expectedasks_[order.price_] += order.shares_;
    }

    if (expectedbids_.size() != bids_.size())
        return false;

    if (expectedasks_.size() != asks_.size())
        return false;

    for (const auto& [price, expectedshares_] : expectedbids_)
    {
        auto it = bids_.find(price);

        if (it == bids_.end())
            return false;

        if (it->second.shares_ != expectedshares_)
            return false;
    }

    for (const auto& [price, expectedshares_] : expectedasks_)
    {
        auto it = asks_.find(price);

        if (it == asks_.end())
            return false;

        if (it->second.shares_ != expectedshares_)
            return false;
    }

    return true;
}

void Level2_Order_Book::Print_summary() const
{
    uint64_t bidshares_ = 0;
    uint64_t askshares_ = 0;

    for (const auto& [price, level] : bids_)
        bidshares_ += level.shares_;

    for (const auto& [price, level] : asks_)
        askshares_ += level.shares_;

    std::cout << "\nOrder book summary for " << symbol_ << ":\n"
              << "Active orders: " << orders_.size() << '\n'
              << "Bid levels: " << bids_.size()
              << " (total shares: " << bidshares_ << ")\n"
              << "Ask levels: " << asks_.size()
              << " (total shares: " << askshares_ << ")\n";

    constexpr size_t SUMMARY_LEVELS = 5;

    std::cout << "Top bids (price, shares):\n";
    size_t levels_printed = 0;
    for (const auto& [price, level] : bids_)
    {
        std::cout << "  " << price << ", " << level.shares_ << '\n';
        if (++levels_printed == SUMMARY_LEVELS)
            break;
    }
    if (levels_printed == 0)
        std::cout << "  (none)\n";

    std::cout << "Top asks (price, shares):\n";
    levels_printed = 0;
    for (const auto& [price, level] : asks_)
    {
        std::cout << "  " << price << ", " << level.shares_ << '\n';
        if (++levels_printed == SUMMARY_LEVELS)
            break;
    }
    if (levels_printed == 0)
        std::cout << "  (none)\n";
}

Level2_Order_Book::~Level2_Order_Book()
{
    
}



