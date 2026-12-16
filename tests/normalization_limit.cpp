#include <cstdlib>
#include <new>

// Reject the full stereo buffer, allowing for vector alignment padding
// (MSVC overallocates large arrays), without exhausting machine memory.
void* operator new(std::size_t bytes){
    constexpr auto full=12347*2*sizeof(float);
    if(bytes>=full && bytes<=full+64)throw std::bad_alloc();
    if(auto p=std::malloc(bytes?bytes:1))return p;
    throw std::bad_alloc();
}
void operator delete(void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}
