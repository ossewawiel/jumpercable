#include "taskc.hpp"
#include <string>
#include <cstdio>
task<int> len(const std::string& s){ co_return (int)s.size(); }
[[clang::coro_wrapper]] task<int> make(){ return len(std::string(100,'x')); }           // reference parameter dies before first resume
[[clang::coro_wrapper]] task<int> lam(){ std::string s(100,'y'); auto l=[s]()->task<int>{ co_return (int)s.size(); }; return l(); }  // closure dies
int main(int c,char**){ if(c>1) std::printf("%d\n", lam().sync()); else std::printf("%d\n", make().sync()); }
