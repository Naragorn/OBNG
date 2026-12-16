import csv,sys
r=[(float(a),float(b),int(c)) for a,b,c in (x for x in list(csv.reader(open(sys.argv[1])))[1:] if len(x)==3 and x[2])]
t0=next(t for t,f,w in r if w)
for n,a,b in (('market',43,82),('wild',123,168)):
    f=sorted(x for t,x,w in r if a*1000<=t-t0<b*1000)
    print(n,round(1000*len(f)/sum(f),1),'fps, median',round(f[len(f)//2],2),'p99',round(f[int(len(f)*.99)],2),'max',round(f[-1],1),'ms, >=33.3:',sum(x>=33.3 for x in f),'PAUSED' if any(w==2 for t,x,w in r if a*1000<=t-t0<b*1000) else 'running')
