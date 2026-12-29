import sys
N=int(sys.argv[1]);o=['#include "reg.hpp"','#include <array>','namespace a { struct C0{ int v=1; };']
W=['struct route_row{ std::string_view path; void*(*pick)(rg::registry&); int(*call)(void*,int); };','void wire(rg::registry& r){ r.add<a::C0>();'];rows=[]
for i in range(1,N):
    j=i-1;k=i//2; ps=[0] if j==k else [j,k]
    o.append(f"struct C{i}{{ C{ps[0]}& d; explicit C{i}({', '.join(f'C{p}& p{n}' for n,p in enumerate(ps))}):d(p0){{{'(void)p1;' if len(ps)>1 else ''}}} int f(int x){{ return x; }} }};")
    W.append(f"  r.add<a::C{i}>(rg::deps<{', '.join(f'a::C{p}' for p in ps)}>{{}});")
    rows.append(f'  route_row{{"/p{i}", [](rg::registry& r)->void*{{ return &r.get<a::C{i}>(); }}, [](void* s,int x){{ return static_cast<a::C{i}*>(s)->f(x); }}}},')
o.append('}');W.append('}')
print('\n'.join(o+W)); print(f"constexpr std::array<route_row,{N-1}> routes{{{{"); print('\n'.join(rows))
print("}};\nint main(){ rg::registry r; wire(r); auto e=r.check(); if(!e.empty()) return 2; r.build(); long s=0; for(auto&q:routes) s+=q.call(q.pick(r),(int)q.path.size()); std::printf(\"%ld\\n\",s); return s==0; }")
