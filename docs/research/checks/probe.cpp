#include <version>
#include <iostream>
#define P(m) std::cout << #m << "=" << STR(m) << "\n"
#define STR2(x) #x
#define STR(x) STR2(x)
int main(){ std::cout<<"cplusplus="<<__cplusplus<<"\n";
P(__cpp_explicit_this_parameter);P(__cpp_if_consteval);P(__cpp_static_call_operator);P(__cpp_constexpr);P(__cpp_modules);P(__cpp_impl_reflection);P(__cpp_contracts);P(__cpp_expansion_statements);P(__cpp_pack_indexing);
P(__cpp_lib_expected);P(__cpp_lib_generator);P(__cpp_lib_print);P(__cpp_lib_flat_map);P(__cpp_lib_mdspan);P(__cpp_lib_stacktrace);P(__cpp_lib_move_only_function);P(__cpp_lib_modules);P(__cpp_lib_ranges_to_container);P(__cpp_lib_start_lifetime_as);P(__cpp_lib_senders);P(__cpp_lib_reflection);P(__cpp_lib_hardened_vector);}
