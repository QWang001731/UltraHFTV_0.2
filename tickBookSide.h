#pragma once
#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "Order.h"
#include "flatBookSide.h"

template<bool isBid>
class TickBookSide
{
public:
    static constexpr uint32_t TICK_SIZE = 100;         // $0.01 (ITCH 5.0 4位小数)
    static constexpr uint32_t WINDOW    = 32768;       // 覆盖 $0.00 ~ $327.67
    static constexpr uint32_t MAX_PRICE = WINDOW * TICK_SIZE;
    static constexpr uint32_t WORDS     = WINDOW >> 6; // 512 个 uint64_t (4 KB)

    TickBookSide() = default;

    inline void add(uint32_t price, uint32_t qty) noexcept
    {
        if (price < MAX_PRICE) [[likely]]
        {
            const uint32_t idx = price / TICK_SIZE;
            if (idx * TICK_SIZE == price) [[likely]]
            {
                if (shares_[idx] == 0)
                {
                    bitmap_[idx >> 6] |= (1ULL << (idx & 63));
                    ++hot_level_count_;
                    const int32_t sidx = static_cast<int32_t>(idx);
                    if constexpr (isBid)
                    {
                        if (sidx > best_hot_idx_) best_hot_idx_ = sidx;
                    }
                    else
                    {
                        if (sidx < best_hot_idx_) best_hot_idx_ = sidx;
                    }
                }
                shares_[idx] += qty;
                return;
            }
        }
        cold_.find_or_insert(price, qty);
    }

    inline void reduce(uint32_t price, uint32_t qty) noexcept
    {
        if (price < MAX_PRICE) [[likely]]
        {
            const uint32_t idx = price / TICK_SIZE;
            if (idx * TICK_SIZE == price) [[likely]]
            {
                uint32_t& s = shares_[idx];
                if (s > qty) [[likely]]
                {
                    s -= qty;
                    return;
                }
                if (s == 0) [[unlikely]] return;

                s = 0;
                bitmap_[idx >> 6] &= ~(1ULL << (idx & 63));
                --hot_level_count_;
                if (static_cast<int32_t>(idx) == best_hot_idx_) [[unlikely]]
                {
                    recompute_best_hot();
                }
                return;
            }
        }
        if (Price_level* lvl = cold_.find(price); lvl != nullptr) [[likely]]
        {
            if (lvl->shares_ <= qty) cold_.erase(price);
            else lvl->shares_ -= qty;
        }
    }

    inline void modify_same_price(uint32_t price, uint32_t old_qty, uint32_t new_qty) noexcept
    {
        if (price < MAX_PRICE) [[likely]]
        {
            const uint32_t idx = price / TICK_SIZE;
            if (idx * TICK_SIZE == price) [[likely]]
            {
                uint32_t& s = shares_[idx];
                s = s - old_qty + new_qty;
                if (s == 0) [[unlikely]]
                {
                    bitmap_[idx >> 6] &= ~(1ULL << (idx & 63));
                    --hot_level_count_;
                    if (static_cast<int32_t>(idx) == best_hot_idx_)
                    {
                        recompute_best_hot();
                    }
                }
                return;
            }
        }
        if (Price_level* lvl = cold_.find(price); lvl != nullptr) [[likely]]
        {
            lvl->shares_ = lvl->shares_ - old_qty + new_qty;
            if (lvl->shares_ == 0) [[unlikely]] cold_.erase(price);
        }
    }

    inline uint32_t find_shares(uint32_t price) const noexcept
    {
        if (price < MAX_PRICE) [[likely]]
        {
            const uint32_t idx = price / TICK_SIZE;
            if (idx * TICK_SIZE == price) [[likely]]
            {
                return shares_[idx];
            }
        }
        const Price_level* lvl = cold_.find(price);
        return lvl ? lvl->shares_ : 0;
    }

    inline size_t size() const noexcept
    {
        return hot_level_count_ + cold_.size();
    }

    // 供 Validate() 使用（冷路径）
    template<typename Fn>
    void for_each_level(Fn&& fn) const
    {
        for (uint32_t w = 0; w < WORDS; ++w)
        {
            uint64_t mask = bitmap_[w];
            while (mask != 0)
            {
                const uint32_t bit = static_cast<uint32_t>(__builtin_ctzll(mask));
                const uint32_t idx = (w << 6) | bit;
                fn(idx * TICK_SIZE, shares_[idx]);
                mask &= (mask - 1);
            }
        }
        for (size_t i = 0; i < cold_.size(); ++i)
        {
            fn(cold_[i].price_, cold_[i].shares_);
        }
    }

    // 供 Print_summary() 使用（冷路径，按最优价到次优价返回前 k 档）
    std::vector<Price_level> top_levels(size_t k) const
    {
        std::vector<Price_level> res;
        res.reserve(k * 2);

        // 从热区位图取最多 k 个最优档
        if constexpr (isBid)
        {
            if (best_hot_idx_ >= 0)
            {
                for (int32_t w = best_hot_idx_ >> 6; w >= 0 && res.size() < k; --w)
                {
                    uint64_t mask = bitmap_[w];
                    while (mask != 0 && res.size() < k)
                    {
                        const uint32_t bit = 63u - static_cast<uint32_t>(__builtin_clzll(mask));
                        const uint32_t idx = (static_cast<uint32_t>(w) << 6) | bit;
                        res.push_back({.price_ = idx * TICK_SIZE, .shares_ = shares_[idx]});
                        mask &= ~(1ULL << bit);
                    }
                }
            }
        }
        else
        {
            if (best_hot_idx_ < static_cast<int32_t>(WINDOW))
            {
                for (int32_t w = best_hot_idx_ >> 6; w < static_cast<int32_t>(WORDS) && res.size() < k; ++w)
                {
                    uint64_t mask = bitmap_[w];
                    while (mask != 0 && res.size() < k)
                    {
                        const uint32_t bit = static_cast<uint32_t>(__builtin_ctzll(mask));
                        const uint32_t idx = (static_cast<uint32_t>(w) << 6) | bit;
                        res.push_back({.price_ = idx * TICK_SIZE, .shares_ = shares_[idx]});
                        mask &= (mask - 1);
                    }
                }
            }
        }

        // 合并冷区最多 k 个最优档
        for (size_t taken = 0, i = cold_.size(); i > 0 && taken < k; --i, ++taken)
        {
            res.push_back(cold_[i - 1]);
        }

        std::sort(res.begin(), res.end(), [](const Price_level& a, const Price_level& b) {
            if constexpr (isBid) return a.price_ > b.price_;
            else return a.price_ < b.price_;
        });
        if (res.size() > k) res.resize(k);
        return res;
    }

private:
    inline void recompute_best_hot() noexcept
    {
        if (hot_level_count_ == 0)
        {
            best_hot_idx_ = isBid ? -1 : static_cast<int32_t>(WINDOW);
            return;
        }
        if constexpr (isBid)
        {
            for (int32_t w = best_hot_idx_ >> 6; w >= 0; --w)
            {
                const uint64_t mask = bitmap_[w];
                if (mask != 0)
                {
                    best_hot_idx_ = (w << 6) + (63 - __builtin_clzll(mask));
                    return;
                }
            }
            best_hot_idx_ = -1;
        }
        else
        {
            for (int32_t w = best_hot_idx_ >> 6; w < static_cast<int32_t>(WORDS); ++w)
            {
                const uint64_t mask = bitmap_[w];
                if (mask != 0)
                {
                    best_hot_idx_ = (w << 6) + __builtin_ctzll(mask);
                    return;
                }
            }
            best_hot_idx_ = static_cast<int32_t>(WINDOW);
        }
    }

    uint32_t shares_[WINDOW]{};
    uint64_t bitmap_[WORDS]{};
    size_t   hot_level_count_ = 0;
    int32_t  best_hot_idx_    = isBid ? -1 : static_cast<int32_t>(WINDOW);
    FlatBookSide<isBid> cold_;
};
