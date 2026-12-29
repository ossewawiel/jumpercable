# toy generator: clang JSON AST (filtered to one namespace) -> fw::meta<> specialisations
import json,subprocess,sys
src,ns=sys.argv[1],sys.argv[2]
out=subprocess.run(['clang++','-std=c++23','-DFW_SCAN','-fsyntax-only','-Xclang','-ast-dump=json','-Xclang','-ast-dump-filter='+ns,src],capture_output=True,text=True,encoding='utf8').stdout
dec=json.JSONDecoder();i=0;docs=[]
while (i:=out.find('{',i))>=0:
    d,i=dec.raw_decode(out,i);docs.append(d)
def lits(n):
    if n.get('kind')=='StringLiteral': yield json.loads(n['value'])
    for c in n.get('inner',[]) or []: yield from lits(c)
def ann(n): return [a for a in n.get('inner',[]) or [] if a.get('kind')=='AnnotateAttr']
print('#pragma once\n// GENERATED - do not edit')
seen=set()
for d in docs:
  if d['kind']!='NamespaceDecl': continue
  for r in d.get('inner',[]):
    if r.get('kind')!='CXXRecordDecl' or not ann(r) or r['name'] in seen: continue
    seen.add(r['name']); q=f"::{d['name']}::{r['name']}"; deps=[]; routes=[]
    for m in r['inner']:
        if m['kind']=='CXXConstructorDecl' and not m.get('isImplicit'): deps=[p['type'].get('desugaredQualType',p['type']['qualType']) for p in m.get('inner',[]) if p['kind']=='ParmVarDecl']
        if m['kind']=='CXXMethodDecl':
            for a in ann(m):
                l=list(lits(a)); routes.append((l[-1],m['name']))
    print(f"namespace {d['name']}::fw_gen_ {{ using {r['name']}_deps = std::tuple<{', '.join(deps)}>; }}")
    print(f"template<> struct fw::meta<{q}> {{\n  using deps = ::{d['name']}::fw_gen_::{r['name']}_deps;")
    print("  static constexpr auto routes(){ return std::tuple{"+', '.join(f'\n    fw::make_route({json.dumps(p)}, "{n}", &{q}::{n})' for p,n in routes)+"}; }\n};")
