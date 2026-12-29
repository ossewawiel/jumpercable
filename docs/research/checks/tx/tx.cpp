// declarative transaction as a policy value + one wrapper that is sync- and coroutine-aware
#include "../coro/task.hpp"
#include <concepts>
#include <cstdio>
#include <expected>
#include <stdexcept>
#include <string>
#include <type_traits>
enum class propagation { required, requires_new }; 
struct tx_attr { propagation p=propagation::required; bool read_only=false; };
struct tx_manager { int depth=0; void begin(tx_attr a){ ++depth; std::printf(" begin%s", a.read_only?"(ro)":""); } void commit(){ --depth; std::printf(" commit\n"); } void rollback(){ --depth; std::printf(" rollback\n"); } };
struct tx_scope { tx_manager& m; bool done=false; tx_scope(tx_manager& m,tx_attr a):m(m){ m.begin(a);} void commit(){ done=true; m.commit(); } ~tx_scope(){ if(!done) m.rollback(); } };
template<class T> struct is_task:std::false_type{}; template<class T> struct is_task<task<T>>:std::true_type{};
template<class T> bool ok(const T&){ return true; } template<class T,class E> bool ok(const std::expected<T,E>& e){ return e.has_value(); }
template<tx_attr A, class F> auto transactional(tx_manager& m, F f) -> std::invoke_result_t<F&> {
  if constexpr (is_task<std::invoke_result_t<F&>>::value) { tx_scope s{m,A}; auto r = co_await f(); if(ok(r)) s.commit(); co_return r; }
  else static_assert(is_task<std::invoke_result_t<F&>>::value, "use transactional_sync"); }
template<tx_attr A, class F> auto transactional_sync(tx_manager& m, F&& f){ tx_scope s{m,A}; auto r=f(); if(ok(r)) s.commit(); return r; }
// deducing-this mixin: per-method policy without a virtual proxy
struct transactional_mixin { template<tx_attr A=tx_attr{}, class Self, class F> auto in_tx(this Self&& self, F&& f){ return transactional_sync<A>(self.tx(), std::forward<F>(f)); } };
struct orders : transactional_mixin { tx_manager& m; explicit orders(tx_manager& m):m(m){} tx_manager& tx(){return m;}
  std::expected<int,std::string> place(int q){ return in_tx([&]()->std::expected<int,std::string>{ std::printf(" insert"); if(q<=0) return std::unexpected("bad qty"); return q; }); }
  task<int> place_async(int q){ return transactional<tx_attr{}>(m,[this,q]()->task<int>{ (void)this; std::printf(" insert"); if(q<=0) throw std::runtime_error("bad"); co_return q; }); } };
int main(){ tx_manager m; orders o{m}; (void)o.place(1); (void)o.place(0); (void)o.place_async(2).sync(); try{ (void)o.place_async(0).sync(); }catch(const std::exception&e){ std::printf("caught %s depth=%d\n",e.what(),m.depth);} }
