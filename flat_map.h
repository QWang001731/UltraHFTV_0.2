#include <cstdint>
#include "Order.h"
#include <vector>
#include <cassert>
#include "memory_pool.h"
#pragma once
using namespace std;

struct Slot
{
    uint64_t order_id = 0;
    MemPoolNode<Order>* order = nullptr;
};

template<size_t capacity_log2>
class Flat_map
{
    public:

        Flat_map()
        {
            assert(capacity_log2 >=2 && capacity_log2 <63);
            capacity_ = 1ULL << capacity_log2;
            table_.resize(capacity_);
            size_ = 0; 
            mask_ = capacity_ - 1;
        }

        bool add_order(uint64_t id,  MemPoolNode<Order>* const order)
        {
            if(size_ >= capacity_  * 7 / 10  || id == 0)
            {
                return false;
            }

            uint64_t slot_id = hash(id) & mask_;

            while ( table_[slot_id].order_id != 0 )
            {
                if(table_[slot_id].order_id == id)
                {
                    return false;
                }
                slot_id = ( slot_id + 1 ) & mask_;
            }

            assert (table_[slot_id].order_id == 0);

            table_[slot_id] = { id, order };
            
            size_++;

            return true;
        }

        MemPoolNode<Order>* find(uint64_t id) const noexcept
        {
            uint64_t slot_id = hash(id) & mask_;

            while (table_[slot_id].order_id != 0)
            {
                if(table_[slot_id].order_id == id)
                {
                    return table_[slot_id].order;
                }        
                else
                {
                    slot_id = ( slot_id + 1 ) & mask_;
                }
            }

            return nullptr;
        }


        bool delete_order(uint64_t order_id)
        {
            uint64_t slot_id = hash(order_id) & mask_;

            while (table_[slot_id].order_id != 0)
            {
                if(table_[slot_id].order_id != order_id)
                {
                    slot_id = ( slot_id + 1 ) & mask_;
                    continue;
                }

                uint64_t empty_slot = slot_id;
                table_[empty_slot].order_id = 0;
                
                uint64_t next_slot = ( slot_id + 1 ) & mask_;

                while ( table_[next_slot].order_id != 0 )
                {
                    uint64_t ideal_slot = hash(table_[next_slot].order_id) & mask_;
                    if( ((next_slot - ideal_slot ) & mask_)  >= ((next_slot - empty_slot) & mask_)) 
                    {
                        table_[empty_slot] = table_[next_slot];
                        empty_slot = next_slot;
                        table_[empty_slot].order_id = 0 ;
                    }

                    next_slot = (next_slot + 1 ) &mask_;
                }

                size_--;
                return true;
            }
            return false;
        }

        template <typename Fn>
        void for_each(Fn&& fn) const
        {
            for (size_t i = 0; i < capacity_; ++i)
            {
                if (table_[i].order_id != 0)
                    fn(table_[i].order_id, table_[i].order);
            }
        }

        inline size_t size() const noexcept
        {
            return table_.size();
        }

    private:
        vector<Slot>table_;
        uint64_t size_;
        uint64_t capacity_;
        uint64_t mask_;
        uint64_t hash(uint64_t x) const noexcept
        {
            x = (x ^ (x >> 32)) * 0x9e3779b97f4a7c15ULL;
            return x ^ (x >> 33);
        }
};
