// Tiny threading helpers.
//   parallelRun(work)     runs work() on several threads at once and waits for all of them.
//   parallelFor(n, fn)    splits [0, n) into chunks and runs fn(begin, end) on threads.
// Native builds start threads as needed. Web builds with threads keep a pool, because a browser
// cannot start threads while the page is busy. Web builds without threads run everything in turn.
#pragma once
#include <algorithm>
#include <atomic>
#if !defined(__EMSCRIPTEN__) || defined(__EMSCRIPTEN_PTHREADS__)
#define HAS_THREADS 1
#include <thread>
#include <vector>
#endif

#ifdef __EMSCRIPTEN_PTHREADS__
#include <condition_variable>
#include <functional>
#include <mutex>

class ThreadPool {
public:
    static ThreadPool& get() { static ThreadPool* p = new ThreadPool; return *p; }
    int size() const { return helpers + 1; }
    void run(const std::function<void()>& work) {
        {
            std::lock_guard<std::mutex> l(m);
            job = &work;
            left = helpers;
            ++generation;
        }
        wake.notify_all();
        work();
        while (left.load(std::memory_order_acquire) > 0) {}   // the page's main thread may not sleep
    }

private:
    int helpers;
    std::mutex m;
    std::condition_variable wake;
    const std::function<void()>* job = nullptr;
    unsigned generation = 0;
    std::atomic<int> left{0};
    ThreadPool() : helpers(std::clamp((int)std::thread::hardware_concurrency(), 2, 8) - 1) {
        for (int i = 0; i < helpers; ++i)
            std::thread([this] {
                for (unsigned seen = 0;;) {
                    const std::function<void()>* j;
                    {
                        std::unique_lock<std::mutex> l(m);
                        wake.wait(l, [&] { return generation != seen; });
                        seen = generation;
                        j = job;
                    }
                    (*j)();
                    left.fetch_sub(1, std::memory_order_release);
                }
            }).detach();
    }
};
#endif

template <class F>
void parallelRun(F&& work) {
#if defined(__EMSCRIPTEN_PTHREADS__)
    ThreadPool::get().run([&] { work(); });
#elif defined(HAS_THREADS)
    std::vector<std::thread> pool;
    for (int t = 0; t < 7; ++t) pool.emplace_back([&] { work(); });
    work();
    for (auto& t : pool) t.join();
#else
    work();
#endif
}

template <class F>
void parallelFor(int n, F&& fn) {
#if defined(__EMSCRIPTEN_PTHREADS__)
    if (n < 512) {
        fn(0, n);
        return;
    }
    const int chunk = std::max(64, n / (ThreadPool::get().size() * 4));
    std::atomic<int> next{0};
    parallelRun([&] { for (int b; (b = next.fetch_add(chunk)) < n;) fn(b, std::min(n, b + chunk)); });
#elif !defined(HAS_THREADS)
    fn(0, n);   // the hair page runs one instance per worker instead of threads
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
