#pragma once
#include <array>
#include <atomic>
#include <cstdint>
#include <thread>
#if defined(__SSE2__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace grand::detail {

// One persistent team per instrument. The caller publishes one generation
// at a time. A delayed worker must never touch a past generation's closure.
class Team {
    using Ticket=std::uint64_t;
    static constexpr Ticket work=0, park=1, quit=2;
    static constexpr Ticket running=1, finished=2;
    struct alignas(128) Worker {
        std::atomic<Ticket> ticket{finished};
        std::thread thread;
    };
    std::array<Worker,7> workers{};
    alignas(128) std::atomic<Ticket> command{park};
    const void* context{};
    void (*invoke)(const void*,int) noexcept {};
    alignas(128) Ticket generation=0;
    int spawned=0;
    bool sleeping=true;

    static void pause() noexcept {
#if defined(__SSE2__) || defined(_M_X64)
        _mm_pause();
#elif defined(__aarch64__)
        // CPU hint only. Yielding the OS thread in this loop can cause
        // a scheduler handoff for every sample of an audio block.
        __asm__ volatile("yield");
#else
        std::atomic_signal_fence(std::memory_order_seq_cst);
#endif
    }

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

    void tryRun(int i,Ticket id) noexcept {
        auto& ticket=workers[i].ticket;
        Ticket expected=id-4+finished;
        if (ticket.compare_exchange_strong(expected,id+running,std::memory_order_relaxed,
                                          std::memory_order_relaxed)) {
            invoke(context,i+1);
            ticket.store(id+finished,std::memory_order_release);
        }
    }

    void run(int index) noexcept {
#if defined(__SSE2__) || defined(_M_X64)
        _mm_setcsr(_mm_getcsr() | 0x8040u);
#endif
        Ticket seen=park;
        for (;;) {
            if ((seen&3)==park) command.wait(seen,std::memory_order_acquire);
            const Ticket next=command.load(std::memory_order_acquire);
            if (next==seen) { pause(); continue; }
            seen=next;
            if ((seen&3)==quit) return;
            if ((seen&3)==work) tryRun(index,seen);
        }
    }

    void publish(Ticket op) noexcept {
        command.store(generation+op,std::memory_order_release);
        if (sleeping) command.notify_all();
        sleeping=(op==park);
    }

public:
    int size() const noexcept { return spawned+1; }

    void start(int count) {
        for (;spawned<count-1;++spawned)
            workers[spawned].thread=std::thread([this,index=spawned]{ run(index); });
    }
    template<class Task>
    void compute(const Task& task) noexcept {
        if (!spawned) { execute<Task>(&task,0); return; }
        context=&task;
        invoke=&execute<Task>;
        generation+=4;
        publish(work);
        execute<Task>(&task,0);
        // If a helper has not woken up, do its work here. All claimants
        // use the same kernel and partition index, including FFT scratch.
        for (int i=0;i<spawned;++i)
            if (workers[i].ticket.load(std::memory_order_relaxed)==generation-4+finished)
                tryRun(i,generation);
        for (int i=0;i<spawned;++i)
            while (workers[i].ticket.load(std::memory_order_acquire)!=generation+finished) pause();
    }
    void rest() noexcept {
        if (!sleeping) publish(park);
    }
    ~Team() {
        if (spawned) publish(quit);
        for (int i=0;i<spawned;++i) workers[i].thread.join();
    }
};
} // namespace grand::detail
