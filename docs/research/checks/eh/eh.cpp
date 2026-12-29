#include <chrono>
#include <cstdio>
#include <expected>
#include <stdexcept>
#include <thread>
#include <vector>
#if defined(_MSC_VER)
#define NI __declspec(noinline)
#else
#define NI __attribute__((noinline))
#endif
struct err{int c;};
NI int t0(int x,int m){ if(x%1000<m) throw std::runtime_error("x"); return x; } NI int t1(int x,int m){ return t0(x,m)+1; } NI int t2(int x,int m){ return t1(x,m)+1; } NI int t3(int x,int m){ return t2(x,m)+1; } NI int t4(int x,int m){ return t3(x,m)+1; }
NI std::expected<int,err> e0(int x,int m){ if(x%1000<m) return std::unexpected(err{1}); return x; }
#define E(n,p) NI std::expected<int,err> n(int x,int m){ auto r=p(x,m); if(!r) return std::unexpected(r.error()); return *r+1; }
E(e1,e0) E(e2,e1) E(e3,e2) E(e4,e3)
template<class F> double run(int th,F f){ auto a=std::chrono::steady_clock::now(); { std::vector<std::jthread> v; for(int i=0;i<th;++i) v.emplace_back([&]{ volatile int s=0; for(int k=0;k<2000000;++k) s=f(k); }); } return std::chrono::duration<double,std::nano>(std::chrono::steady_clock::now()-a).count()/2e6; }
int main(){ for(int m:{0,1,10,100}) for(int th:{1,8}) std::printf("fail %4.1f%% threads %d : throw %7.1f ns/op  expected %5.1f ns/op\n", m/10.0,th, run(th,[m](int k){ try{ return t4(k,m);}catch(const std::exception&){ return -1;} }), run(th,[m](int k){ auto r=e4(k,m); return r?*r:-1; })); }
