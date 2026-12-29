#include "app.hpp"
#if !defined(FW_REFLECT)
#include "app.fw.hand.hpp"
#endif
int main(){
  using namespace shop;
#ifdef BREAK
  fw::context<OrderRepository, OrderController> ctx;
#else
  fw::context<Clock, OrderRepository, OrderController> ctx;
#endif
  auto& c = ctx.get<OrderController>();
  std::apply([&](auto... r){ (std::printf("GET %-20.*s -> %.*s() = %s\n",(int)r.path.size(),r.path.data(),(int)r.name.size(),r.name.data(),(c.*r.fn)(7).c_str()), ...); }, fw::meta<OrderController>::routes());
}
