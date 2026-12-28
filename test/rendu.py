# rendu.py <skins> <etat.txt> <sortie.png> : dessine la page comme la MPC, avec les valeurs et textes du vrai plugin.
import json,os,sys
from PIL import Image,ImageDraw,ImageFont
sk,et,out=sys.argv[1:4]; P=[l.rstrip("\n").split("\t",1) for l in open(et,encoding="utf-8")]; V=[float(a) for a,_ in P]
T=json.load(open(sk+"/TUI.json"))["pageData"]; defs={d["key"]:d["value"] for d in T["componentDefinitions"]["localComponentDefinitions"]}
im=Image.new("RGB",(1280,628)); FD=os.environ["MPC_SDK"]+"/tools/fonts/TitilliumWeb-%s.ttf"; trop=[]
num=lambda h:int(h.split()[-1])
def ok(inv):
    for i in inv or []:
        p=i.split("/"); n=int(p[-2]); q=round(V[num(p[-1])]*(n-1))
        if p[0]=="IndexedEnabling" and q!=int(p[1]): return False
        if p[0]=="RangedEnabling" and not int(p[1])<=q<=int(p[2]): return False
    return True
def go(d,ox,oy):
    kids=[v for v in d.values() if isinstance(v,list) and v and isinstance(v[0],dict) and "componentData" in v[0]]
    for e in (kids[0] if kids else []):
        b=e["bounds"]; c=e["componentData"]
        if not ok(b.get("additionalInvalidatingHandles")): continue
        x,y,w,h=map(int,b["bounds"].split()); x+=ox; y+=oy; m={a["key"]:a["value"] for a in e["handle remapping"]["map"]}
        if c["type"]=="Image":
            a=Image.open(sk+"/"+c["data"]["image"]).convert("RGBA")
            if c["data"]["imageType"]=="FilmStrip": n=c["data"]["numFrames"]; k=round(V[num(m["Data"])]*(n-1)); f=a.height//n; a=a.crop((0,k*f,a.width,(k+1)*f))
            assert a.size==(w,h),(c["name"],a.size,w,h); im.paste(a,(x,y),a)
        elif c["type"]=="Label":
            s=c["data"]["textStyle"]; t=P[num(m["Data"])][1]; f=ImageFont.truetype(FD%s["font"]["style"],round(s["font"]["height"]/1.52)); j=s["justification"]; col="#"+s["colour"][2:]
            if f.getlength(t)>w: trop.append((t,round(f.getlength(t)),w))
            while f.getlength(t)>w and len(t)>1: t=t[:-2]+"…"
            X,A=(x,"lm") if j.startswith("left") else (x+w,"rm") if j.startswith("right") else (x+w//2,"mm"); ImageDraw.Draw(im).text((X,y+h//2),t,font=f,fill=col,anchor=A)
        elif c["type"] in defs: go(defs[c["type"]],x,y)
go(T["tabs"][0]["componentDefinition"],0,0); im.save(out); print(out,trop)
