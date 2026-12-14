#pragma once
#include <array>
#include <atomic>
#include <thread>
#if defined(__SSE2__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace grand::detail {

// One persistent team per offline instrument. Only the caller publishes
// commands. It waits for all results before publishing the next sample.
// Sleep across buffers, spin only during a live block of dependent steps.
class Team {
    static constexpr unsigned work=0, park=1, quit=2;
    struct alignas(64) Worker {
        std::atomic<unsigned> done{0};
        std::thread thread;
    };
    std::array<Worker,7> workers{};
    alignas(64) std::atomic<unsigned> command{0};
    alignas(64) unsigned generation=0;
    int spawned=0;
    bool sleeping=true;

    static void pause() noexcept {
#if defined(__SSE2__) || defined(_M_X64)
        _mm_pause();
#else
        std::this_thread::yield();
#endif
    }

    const void* context{};
    void (*invoke)(const void*,int) noexcept {};

    // Enter exactly the same compiled kernel on the caller and workers.
    // Inlining it into two different loops can change vectorisation and
    // FMA contraction, then the mechanical feedback carries the rounding
    // difference into the next sample.
    template<class Task>
#if defined(_MSC_VER)
    __declspec(noinline)
#elif defined(__GNUC__) || defined(__clang__)
    __attribute__((noinline))
#endif
    static void execute(const void* ptr,int index) noexcept {
        (*static_cast<const Task*>(ptr))(index);
    }

    void run(int index) noexcept {
#if defined(__SSE2__) || defined(_M_X64)
        _mm_setcsr(_mm_getcsr() | 0x8040u);
#endif
        unsigned seen=0;
        for (;;) {
            command.wait(seen,std::memory_order_acquire);
            for (;;) {
                const unsigned next=command.load(std::memory_order_acquire);
                if (next==seen) { pause(); continue; }
                seen=next;
                if ((seen&3)==quit) return;
                if ((seen&3)==work) invoke(context,index+1);
                workers[index].done.store(seen,std::memory_order_release);
                if ((seen&3)==park) break;
            }
        }
    }

    void publish(unsigned op) noexcept {
        generation=(generation&~3u)+4+op;
        command.store(generation,std::memory_order_release);
        if (sleeping) command.notify_all();
        sleeping=(op==park);
    }
    void joinStep() noexcept {
        for (int i=0;i<spawned;++i)
            while (workers[i].done.load(std::memory_order_acquire)!=generation) pause();
    }

public:
    int size() const noexcept { return spawned+1; }

    void start(int count) {
        for (;spawned<count-1;++spawned)
            workers[spawned].thread=std::thread([this,index=spawned]{ run(index); });
    }
    template<class Task>
    void compute(const Task& task) noexcept {
        if (spawned) {
            // The caller holds the closure until all workers acknowledge.
            context=&task;
            invoke=&execute<Task>;
            publish(work);
        }
        execute<Task>(&task,0);
        if (spawned) joinStep();
    }
    void rest() noexcept {
        if (!sleeping) {
            publish(park);
            joinStep();
        }
    }
    ~Team() {
        if (spawned) publish(quit);
        for (int i=0;i<spawned;++i) workers[i].thread.join();
    }
};
} // namespace grand::detail
