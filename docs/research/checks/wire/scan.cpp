#define FW_REFLECT
#include "app.hpp"
#include <cstdio>
#ifdef MORE
namespace shop { struct FW_COMPONENT Extra{}; }
#endif
consteval int count(std::meta::info ns){ int n=0; for(auto m: members_of(ns, std::meta::access_context::unchecked())) if(is_type(m) && is_class_type(m) && !annotations_of_with_type(m, ^^fw::component_t).empty()) ++n; return n; }
struct prefix { char v[32]{}; consteval prefix(const char*s){ int i=0; for(;s[i];++i) v[i]=s[i]; } };
struct [[=prefix("server")]] server_props { int port=8080; bool tls=false; };
template<class T> void dump(const T& p){
  static constexpr auto ms = std::define_static_array(nonstatic_data_members_of(^^T, std::meta::access_context::unchecked()));
  static constexpr auto pre = extract<prefix>(annotations_of_with_type(^^T, ^^prefix)[0]);
  [&]<std::size_t... I>(std::index_sequence<I...>){ (std::printf("%s.%s=%d\n", pre.v, std::define_static_string(identifier_of(ms[I])), (int)p.[: ms[I] :]), ...); }(std::make_index_sequence<ms.size()>{}); }
int main(){ std::printf("components visible in this TU: %d\n", count(^^shop)); dump(server_props{}); }
