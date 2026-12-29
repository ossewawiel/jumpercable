import sys
N=int(sys.argv[1]);mode=sys.argv[2]
o=[]
if mode in('meta','refl','base'): o.append('#include "fw.hpp"')
if mode=='infer': o.append(open('../infer/a.cpp').read().split('struct Clock')[0])
if mode=='base': print(o[0]);print('int main(){}');sys.exit()
A='FW_COMPONENT ' if mode!='infer' else ''
G='FW_GET("/p%d") ' if mode!='infer' else ''
o.append(f'namespace a {{ struct {A}C0{{ int v=1; }};')
for i in range(1,N):
    j=max(0,i-1);k=max(0,i//2)
    if j==k: j=0;k=None
    ps=[j] if k is None else [j,k]
    o.append(f"struct {A}C{i}{{ C{j}& d; explicit C{i}({', '.join(f'C{p}& p{n}' for n,p in enumerate(ps))}):d(p0){{{'(void)p1;' if len(ps)>1 else ''}}} "+((G%i) if G else '')+"int f(int x){ return x; } };")
    if mode=='meta': pass
o.append('}')
if mode=='meta':
    o.append('template<> struct fw::meta<::a::C0>{ using deps=std::tuple<>; static constexpr auto routes(){return std::tuple{};} };')
    for i in range(1,N):
        j=max(0,i-1);k=i//2
        ps=[0] if j==k else [j,k]
        o.append(f'template<> struct fw::meta<::a::C{i}>{{ using deps=std::tuple<{", ".join(f"::a::C{p}&" for p in ps)}>; static constexpr auto routes(){{return std::tuple{{fw::make_route("/p{i}","f",&::a::C{i}::f)}};}} }};')
ns='fw::' if mode!='infer' else ''
o.append(f"int main(){{ {ns}context<{','.join(f'a::C{i}' for i in range(N))}> c; int s=0;")
if mode!='infer':
    for i in range(1,N): o.append(f"s+=(int)std::get<0>(fw::meta<a::C{i}>::routes()).path.size();")
o.append(f"return s==0?1:0;}}")
print('\n'.join(o))
