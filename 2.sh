g++ -std=c++20 -O3 -march=native -Wall -Wextra -fmax-errors=10\
  dpdk_market_data_handler_with_mem_pool.cc \
  -o dpdk_market_data_handler \
  $(pkg-config --cflags --libs libdpdk)

  
