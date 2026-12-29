#include "task.hpp"
#include <cstdio>
#include <cstdlib>
#include <new>
static int n; static std::size_t bytes;
void* operator new(std::size_t s){ ++n; bytes+=s; return std::malloc(s);} void operator delete(void* p) noexcept{ std::free(p);} void operator delete(void* p,std::size_t) noexcept{ std::free(p);}
task<int> leaf(int i){ co_return i; } task<int> mid(int i){ co_return co_await leaf(i)+1; } task<int> top(int i){ co_return co_await mid(i)+1; }
int main(int c,char**){ int r=top(c).sync(); std::printf("r=%d frames allocated=%d bytes=%zu\n",r,n,bytes); }
