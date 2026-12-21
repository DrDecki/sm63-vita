# Python copy of the original's CompactNumbers / GetCode, for test codes
import random,sys
def enc(n): return chr(n//75+49)+chr(n%75+49)
def compact(cols):
    a=[v for c in cols for v in c]; st=''; inarow=0; last=str(a[0])
    for i in range(len(a)):
        nxt=str(a[i+1]) if i+1<len(a) else None
        if a[i]!=100:
            if str(a[i])!=nxt:
                st+=enc(a[i]); st+=('*%d*'%(inarow+1)) if inarow>0 else ''; inarow=0
            else: inarow+=1
        else:
            if str(a[i])!=nxt:
                st+='0'; st+=('*%d*'%(inarow+1)) if inarow>0 else ''; inarow=0
            else: inarow+=1
        last=str(a[i])
    if inarow>1: st+=(enc(int(last)) if last!='100' else '0')+'*%d*'%inarow
    return st
random.seed(int(sys.argv[1]))
w=random.randint(24,80); h=random.randint(16,40)
cols=[[100]*h for _ in range(w)]
for x in range(w):
    g=random.randint(h-8,h-1)
    for y in range(g,h): cols[x][y]=random.choice([102,103,103,151,229,740])
    if random.random()<.2: cols[x][random.randint(0,h-1)]=random.randint(101,756)
items=['1,64,832,0,0,Right']+['%d,%d,%d'%(random.choice([2,3,51,52,56,59]),random.randint(0,w*32),random.randint(0,h*32)) for _ in range(random.randint(0,30))]+['73,100,100,Hello%20world%21']
print('%dx%d~%s~%s~%d~%d~%s'%(w,h,compact(cols),'|'.join(items),random.randint(0,18),random.randint(0,15),'Mon%20niveau'))
print(' '.join(str(v) for c in cols for v in c))
