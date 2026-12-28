#pragma once
#include <cassert>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "Order.h"

#define ORDER_BOOK_DEPTH 32768

template<bool isBid>
class FlatBookSide
{
    public:
        FlatBookSide()
        {
            levels.reserve(ORDER_BOOK_DEPTH);
        }

        Price_level* best() noexcept
        {
            return levels.empty() ? nullptr : &levels.back();
        }

        const Price_level* best() const noexcept
        {
            return levels.empty() ? nullptr : &levels.back();
        }

        Price_level* find(uint32_t price) noexcept
        {
            return const_cast<Price_level*>(static_cast<const FlatBookSide*>(this)->find(price));
        }

        const Price_level* find(uint32_t price) const noexcept
        {
            const ptrdiff_t n = static_cast<ptrdiff_t>(levels.size());
            if (n == 0)
            {
                return nullptr;
            }

            constexpr ptrdiff_t kLinearScan = 64;
            const ptrdiff_t stop = (n > kLinearScan) ? (n - kLinearScan) : 0;

            for (ptrdiff_t i = n - 1; i >= stop; --i)
            {
                if (levels[i].price_ == price)
                {
                    return &levels[i];
                }
                if (isBetter(price, levels[i].price_))
                {
                    return nullptr;
                }
            }

            if (stop > 0)
            {
                ptrdiff_t lo = 0;
                ptrdiff_t hi = stop - 1;
                while (lo <= hi)
                {
                    const ptrdiff_t mid = lo + (hi - lo) / 2;
                    if (levels[mid].price_ == price)
                    {
                        return &levels[mid];
                    }
                    if (isBetter(price, levels[mid].price_))
                    {
                        lo = mid + 1;
                    }
                    else
                    {
                        hi = mid - 1;
                    }
                }
            }

            return nullptr;
        }

        Price_level& find_or_insert(uint32_t price, uint32_t qty)
        {
            for (ptrdiff_t i = static_cast<ptrdiff_t>(levels.size()) - 1; i >= 0; --i)
            {
                if (levels[i].price_ == price)
                {
                    levels[i].shares_ += qty;
                    return levels[i];
                }
                if (isBetter(price, levels[i].price_))
                {
                    assert(levels.size() < levels.capacity());
                    levels.insert(levels.begin() + i + 1, {price, qty});
                    return levels[i + 1];
                }
            }

            assert(levels.size() < levels.capacity());
            levels.insert(levels.begin(), {price, qty});
            return levels[0];
        }

        const Price_level& operator[](size_t i) const noexcept { return levels[i]; }

        void erase(uint32_t price) noexcept
        {
            for (ptrdiff_t i = static_cast<ptrdiff_t>(levels.size()) - 1; i >= 0; --i)
            {
                if (levels[i].price_ == price)
                {
                    levels.erase(levels.begin() + i);
                    return;
                }
                if (isBetter(price, levels[i].price_))
                {
                    break;
                }
            }
        }

        inline size_t size() const noexcept
        {
            return levels.size();
        }

    private:
        static constexpr bool isBetter(uint32_t a, uint32_t b) noexcept
        {
            if constexpr (isBid)
            {
                return a > b;
            }
            else
            {
                return a < b;
            }
        }

        std::vector<Price_level> levels;
};
