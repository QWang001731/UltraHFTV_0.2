#define ORDER_BOOK_DEPTH 2048
#include <cassert>
template<bool isBid>
class FlatBookSide
{
    public:

        FlatBookSide()
        {
            levels.reserve(ORDER_BOOK_DEPTH);
        }

        Price_level* best()
        {
            return levels.empty() ? nullptr : &levels.back();
        }

        Price_level*find(uint32_t price) const
        {
            int stop = 64;
            int i;

            for( i = levels.size() - 1; i >= levels.size() - stop; i--)
            {
                if(levels[i].price_ == price)
                {
                    return &levels[i];
                }

                if(isBetter(price, levels[i].price_))
                {
                    break;
                }
            }

            if(i == levels.size() - stop - 1)
            {
                int lo = 0;
                int hi = i;
                int mid ;
                
                while (lo < hi)
                {
                    mid = (lo + hi) / 2;     

                    if(levels[mid] == price)
                    {
                        return &levels[mid]; 
                    }
                    else if(levels[mid] > price)
                    {
                        hi = mid -1 ;
                    }
                    else
                    {
                        lo = mid + 1;
                    }
                }
            }
            return nullptr;
        }

        Price_level& find_or_insert(uint32_t price,uint32_t qty)
        {           
            for(int i = levels.size() - 1; i >= 0; i--)
            {
                if(levels[i].price_ == price)
                {
                    levels[i].shares_ += qty;
                    return levels[i];
                }

                if(isBetter(price, levels[i].price_))
                {
                    assert(levels.size() < levels.capacity());
                    levels.insert(levels.begin() + i + 1 , {price, qty});
                    return levels[i + 1];
                }
            }           
            assert(levels.size() < levels.capacity());
            levels.insert(levels.begin(), {price, qty});
            
            return levels[0];
        }

        void erase(uint32_t price) noexcept
        {
            for (int i = levels.size()-1;i>=0;i--)
            {
                if(levels[i].price_ == price)
                {
                    levels.erase(levels.begin() + i);
                    return ;
                }

                if(isBetter(levels[i].price_, price))
                {
                    break;
                }
            }
            return;
        }

    private:
        bool isBetter(uint32_t a, uint32_t b)
        {
            if(isBid)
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