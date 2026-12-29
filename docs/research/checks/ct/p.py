import sys
N=int(sys.argv[1]);o=['#include "fw.hpp"','#include <memory>','#include <array>','namespace a { struct C0{ int v=1; };']
R=['struct route_row{ std::string_view path; int(*call)(void*,int); };','struct app { a::C0 c0;']
rows=[]
for i in range(1,N):
    j=i-1;k=i//2; ps=[0] if j==k else [j,k]
    o.append(f"struct C{i}{{ C{ps[0]}& d; explicit C{i}({', '.join(f'C{p}& p{n}' for n,p in enumerate(ps))}):d(p0){{{'(void)p1;' if len(ps)>1 else ''}}} int f(int x){{ return x; }} }};")
    R.append(f"  a::C{i} c{i}{{{', '.join(f'c{p}' for p in ps)}}};")
    rows.append(f'  route_row{{"/p{i}", [](void* s,int x){{ return static_cast<app*>(s)->c{i}.f(x); }}}},')
o.append('}');R.append('};')
print('\n'.join(o+R)); print(f"constexpr std::array<route_row,{N-1}> routes{{{{"); print('\n'.join(rows)); print("}};\nint main(){ auto x=std::make_unique<app>(); int s=0; for(auto&r:routes) s+=r.call(x.get(),(int)r.path.size()); return s==0; }")
