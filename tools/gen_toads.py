# gen_toads.py <room>...: setup() branches of toads.c for Toads whose onClipEvent(load) is plain settings (Snowman's Land, Lethal Lava Land)
# (reads /tmp/xflidx.pkl, made by sym.py; the output is pasted into toads.c, then checked by hand)
import pickle, re, sys
from lxml import etree
s,l=pickle.load(open('/tmp/xflidx.pkl','rb'))
NS='{http://ns.adobe.com/xfl/2008/}'
def norm(n): return '/'.join(p.strip() for p in n.split('/'))
idx={norm(k):v for k,v in s.items()}
MOOD={'Smile':'SMILE','Talk':'TALK','Sad':'SAD','Mad':'MAD','Shocked':'SHOCKED','Happy':'HAPPY','Confused':'CONFUSED','Crazy':'CRAZY','Sleep':'SLEEP','Wakeup':'WAKEUP','Talking':'NO_LABEL','undefined':'NO_LABEL'}
def strip(code):
    code=re.sub(r'/\*.*?\*/','',code,flags=re.S)
    return '\n'.join(re.sub(r'//.*','',x) for x in code.split('\n'))
def strval(v):
    parts=re.findall(r'"((?:[^"\\]|\\.)*)"|(newline)|(_root\.CurrentPlayer)',v)
    out=''
    for a,b,c in parts:
        out+= a if a or not (b or c) else ('\\n' if b else 'Mario')
    return out
def cut_oef(code):
    out=code
    for name in ('OEF2','OEF'):
        m=re.search(r'\b%s\s*=\s*function\s*\(\)\s*\{'%name,out)
        if not m: continue
        i=m.end(); depth=1
        while depth: depth+= {'{':1,'}':-1}.get(out[i],0); i+=1
        out=out[:m.start()]+out[i:]
    return out
def toad(code):
    """the settings of one branch"""
    d={'msgs':{}}
    full=code; code=cut_oef(code)
    for m in re.finditer(r'(\w+)\s*=\s*((?:"(?:[^"\\]|\\.)*"|[^;\n"])+)',code):
        k,v=m.group(1),m.group(2).strip()
        mm=re.match(r'M(\d+)(Moo|Txt|Fra)$',k)
        if mm: d['msgs'].setdefault(int(mm.group(1)),{})[mm.group(2)]=strval(v) if '"' in v or 'newline' in v else v
        elif k in ('staramount','_xscale','speed'): d[k]=float(v.strip(';'))
        elif k in ('frame','Mood'): d[k]=strval(v)
    sta={int(x) for x in re.findall(r'M(\d+)Sta\s*=\s*function',code)}
    hooks={}
    for m in re.finditer(r'M(\d+)F\s*=\s*function\s*\(\)\s*\{([^}]*)\}',code):
        b=m.group(2)
        hooks[int(m.group(1))]='HOOK_FACE_RIGHT' if '_xscale = 100' in b else 'HOOK_FACE_LEFT' if '_xscale = -100' in b else 'HOOK_??'
    d['sta']=sta; d['hooks']=hooks
    d['oef2']= 'OEF2' in full and 'count2>60' in full
    d['bob']= re.search(r'\bOEF\s*=\s*function',full) and 'Math.sin(sin)*5' in full
    return d
def emit(d, ind):
    L=[]
    if d.get('staramount'): L.append('stars = %d;'%d['staramount'])
    if d.get('_xscale',100)<0: L.append('t->xscale = -1;')
    if d.get('frame')=='walk': L.append('t->walk = true;')
    if d['oef2']:
        L.append('t->speed = %g;'%d.get('speed',2)); L.append('t->oef2 = 1;')
    if d['bob']: L.append('t->oef = OEF_BOB;')
    L.append('t->mood = %s;'%MOOD[d.get('Mood','Smile')])
    n=1
    while n in d['msgs'] and n in d['sta']:
        m=d['msgs'][n]; mood=MOOD[m.get('Moo','Smile')]; txt=m.get('Txt','').replace('"','\\"') if '\\"' not in m.get('Txt','') else m['Txt']
        fra=m.get('Fra'); hook=d['hooks'].get(n)
        if fra or hook:
            w={'idle':0,'walk':1}.get(fra,-1)
            L.append('sayF(t, %s, "%s", %d, %s);'%(mood,txt,w,hook or 'HOOK_NONE'))
        else:
            L.append('say(t, %s, "%s");'%(mood,txt))
        n+=1
    return [ind+x for x in L]
out=[]
for room in sys.argv[1:]:
    out.append('\t} else if (strcmp(room, "%s") == 0) {'%room)
    first=True
    insts=[]
    for k in ('BackGFX','FrontGFX'):
        if room+k not in l: continue
        root=etree.parse(idx[norm(l[room+k])]).getroot()
        for layer in root.iter(NS+'DOMLayer'):
          for fr in layer.iter(NS+'DOMFrame'):
            for el in fr.iter(NS+'DOMSymbolInstance'):
                if 'Toad Main Clip' not in el.get('libraryItemName'): continue
                m=el.find(NS+'matrix/'+NS+'Matrix')
                xy=(float(m.get('tx',0)),float(m.get('ty',0))) if m is not None else (0,0)
                code=el.find(NS+'Actionscript/'+NS+'script')
                insts.append((int(fr.get('index')),xy,strip(code.text if code is not None else '')))
    for f,(x,y),code in insts:
        cond='at(x, y, %gf, %gf)'%(x,y)
        if room=='5-1': cond+=' && frame51 == %d'%f
        out.append('\t\t%s (%s) {'%('if' if first else '} else', cond) if first else '\t\t} else if (%s) {'%cond)
        first=False
        body=code[code.index('{')+1:code.rindex('}')]
        if 'Starnum !== 5' in body:
            out.append('\t\t\t// if (_root.Starnum !== 5) this._y = 2000')
            out.append('\t\t\tif (game.starnum != 5)\n\t\t\t\treturn false;')
            out+=emit(toad(body[body.index('}')+1:]),'\t\t\t')
        elif 'Starnum' in body:
            parts=re.split(r'\n\s*(?:if \(_root\.Starnum == (\d)\)|\} else if \(_root\.Starnum == (\d)\)|\} else) \{',body)
            # parts: '', n, None, body, None, n, body, ... , None, None, body
            i=1; first2=True
            while i < len(parts):
                n=parts[i] or parts[i+1]; b=parts[i+2]; i+=3
                if n:
                    out.append('\t\t\t%s (game.starnum == %s) {'%('if' if first2 else '} else if',n))
                else:
                    out.append('\t\t\t} else {')
                first2=False
                out+=emit(toad(b.rsplit('}',1)[0] if not n else b),'\t\t\t\t')
            out.append('\t\t\t}')
        else:
            out+=emit(toad(body),'\t\t\t')
    out.append('\t\t} else {\n\t\t\treturn false;\n\t\t}')
print('\n'.join(out))
