// Tiny parallel-for: splits [0, n) into chunks and runs fn(begin, end) on threads.
#pragma once
#include <algorithm>
#ifndef __EMSCRIPTEN__
#include <thread>
#include <vector>
#endif

template <class F>
void parallelFor(int n, F&& fn) {
#ifdef __EMSCRIPTEN__
    fn(0, n);  // the web build runs one instance per worker instead of threads
#else
    unsigned hw = std::thread::hardware_concurrency();
    int threads = (int)std::min<unsigned>(hw ? hw : 4, 8);
    if (n < 512 || threads <= 1) {
        fn(0, n);
        return;
    }
    std::vector<std::thread> pool;
    pool.reserve(threads - 1);
    int chunk = (n + threads - 1) / threads;
    for (int t = 1; t < threads; ++t) {
        int b = t * chunk, e = std::min(n, b + chunk);
        if (b >= e) break;
        pool.emplace_back([&fn, b, e] { fn(b, e); });
    }
    fn(0, std::min(n, chunk));
    for (auto& th : pool) th.join();
#endif
}
