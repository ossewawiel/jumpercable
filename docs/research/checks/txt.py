import re,html,sys
f,pats,w=sys.argv[1],sys.argv[2],int(sys.argv[3])
t=open(f,encoding='utf8',errors='replace').read()
t=re.sub(r'(?s)<(script|style).*?</\1>','',t)
t=re.sub(r'\s+',' ',html.unescape(re.sub(r'<[^>]+>',' ',t)))
last=-10**9;n=0
for m in re.finditer(pats,t):
    if m.start()<last+w: continue
    print('>>',t[max(0,m.start()-w//3):m.start()+w]);last=m.start();n+=1
    if n>int(sys.argv[4]): break
