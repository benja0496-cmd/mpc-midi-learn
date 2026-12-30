# paquet.py <skins> <sortie> : range l'habillage du plugin (TUI.json, images, lettres) dans page.dat, pour la page du launcher (1280 x 800).
import io,json,os,re,struct,sys
from PIL import Image,ImageDraw,ImageFont
sk,out=sys.argv[1:3]; SDK=os.environ["MPC_SDK"]; HERE=os.path.dirname(os.path.abspath(__file__)); I={}
for m in re.findall(r"enum \{(.*?)\}",open(HERE+"/plugin/src/ids.h").read()):
    for k,v in re.findall(r"(\w+) = ([^,]+)",m): I[k]=eval(v,{},I)
HAUT=72; BG,PAN,CARD,TXT,MUT,YEL,DARK="#101214","#1a1d20","#2c3135","#f2f3f4","#a9b0b6","#ffc928","#101214"
FT=lambda w,h:ImageFont.truetype(SDK+"/tools/fonts/TitilliumWeb-%s.ttf"%w,h); num=lambda h:int(h.split()[-1])
T=json.load(open(sk+"/TUI.json",encoding="utf-8"))["pageData"]; defs={d["key"]:d["value"] for d in T["componentDefinitions"]["localComponentDefinitions"]}
E=[]; IM={}; PO={}
def im(n,a=None):
    if n not in IM: IM[n]=(len(IM),(a or Image.open(sk+"/"+n)).convert("RGBA"))
    return IM[n][0]
def go(d,ox,oy,cs):
    for v in d.values():
        if not(isinstance(v,list) and v and isinstance(v[0],dict) and "componentData" in v[0]): continue
        for e in v:
            b=e["bounds"]; c=e["componentData"]; x,y,w,h=map(int,b["bounds"].split()); x+=ox; y+=oy; k=list(cs)
            for i in b.get("additionalInvalidatingHandles") or []:
                p=i.split("/"); q=num(p[-1]); k.append((q,int(p[1]),int(p[1] if p[0]=="IndexedEnabling" else p[2]),int(p[-2])))
            m={a["key"]:a["value"] for a in e["handle remapping"]["map"]}; t=c["type"]
            if t=="Image": E.append((0,x,y,w,h,k,0,0,0,im(c["data"]["image"]),num(m["Data"]) if c["data"]["imageType"]=="FilmStrip" else -1))
            elif t=="Label":
                s=c["data"]["textStyle"]; f=(s["font"]["style"],round(s["font"]["height"]/1.52)); j=s["justification"]
                E.append((1,x,y,w,h,k,0 if j.startswith("left") else 1 if j.startswith("right") else 2,PO.setdefault(f,len(PO)),int(s["colour"][2:],16),num(m["Data"])-I["P_TEXT"],-1))
            elif t=="Button": E.append((2,x,y,w,h,k,0,0,0,c["data"]["buttonId"],-1))
            else: go(defs[t],x,y,k)
        break
# le haut et le bas, propres au launcher
EN={'Double appui sur Locate': 'Double press Locate', 'Retour à la MPC': 'Back to the MPC', 'LEARN, puis bougez': 'LEARN, then move', 'une commande du contrôleur': 'a control on your controller', 'Retour à la MPC, puis touchez': 'Back to the MPC, then touch', 'le réglage dans votre plugin': 'the setting in your plugin', 'Commande suivante :': 'Next control:', 'inutile de revenir ici': 'no need to come back here'}
for LG in (0,1):
    X=lambda t: EN[t] if LG else t
    a=Image.new("RGB",(1280,HAUT),PAN); d=ImageDraw.Draw(a); d.text((24,36),"MIDI LEARN",font=FT("Bold",32),fill=YEL,anchor="lm"); d.text((220,38),"ABRACADABJA",font=FT("Regular",22),fill=MUT,anchor="lm")
    q=Image.new("RGB",(620,HAUT),PAN); ImageDraw.Draw(q).text((620,38),X("Double appui sur Locate"),font=FT("Regular",22),fill=MUT,anchor="rm")
    S=4; b=Image.new("RGBA",(236*S,56*S)); ImageDraw.Draw(b).rounded_rectangle((0,0,236*S-1,56*S-1),10*S,fill=TXT); b=b.resize((236,56),Image.LANCZOS); ImageDraw.Draw(b).text((118,28),X("Retour à la MPC"),font=FT("SemiBold",27),fill=DARK,anchor="mm"); a.paste(b,(1024,8),b)
    E.append((0,0,0,1280,HAUT,[(I["P_LANG"],LG,LG,2)],0,0,0,im("haut%d"%LG,a),-1)); E.append((0,380,0,620,HAUT,[(I["P_LANG"],LG,LG,2),(I["P_REMAP"],1,1,2)],0,0,0,im("locate%d"%LG,q),-1))
    p=Image.new("RGB",(1280,100),PAN); d=ImageDraw.Draw(p)
    for x,n,t,u in ((24,"1","LEARN, puis bougez","une commande du contrôleur"),(440,"2","Retour à la MPC, puis touchez","le réglage dans votre plugin"),(880,"3","Commande suivante :","inutile de revenir ici")):
        d.ellipse((x,29,x+42,71),outline=YEL,width=3); d.text((x+21,49),n,font=FT("Bold",26),fill=YEL,anchor="mm")
        for y,s in ((34,t),(64,u)): d.text((x+58,y),X(s),font=FT("SemiBold",23),fill=TXT,anchor="lm")
    E.append((0,0,HAUT+628,1280,100,[(I["P_LANG"],LG,LG,2)],0,0,0,im("bas%d"%LG,p),-1))
go(T["tabs"][0]["componentDefinition"],0,HAUT,[])
for k,(co,fo) in enumerate(((MUT,CARD),(DARK,YEL))):      # WEB : allume ou eteint la page pour le PC, avec son adresse
    w=Image.new("RGBA",(290*4,44*4)); ImageDraw.Draw(w).rounded_rectangle((0,0,290*4-1,44*4-1),40,fill=CARD); ImageDraw.Draw(w).rounded_rectangle((0,0,74*4,44*4-1),40,fill=fo); w=w.resize((290,44),Image.LANCZOS)
    ImageDraw.Draw(w).text((37,22),"WEB",font=FT("Bold",22),fill=co if k else TXT,anchor="mm"); E.append((0,378,14,290,44,[(I["P_WEB"],k,k,2)],0,0,0,im("web%d"%k,w),-1))
E.append((1,464,14,198,44,[],0,PO.setdefault(("SemiBold",21),len(PO)),0xf2f3f4,I["T_WEB"],-1))
E.append((2,374,0,300,HAUT,[],0,0,0,101,-1))
E.append((2,1010,0,270,HAUT,[],0,0,0,100,-1))
E.append((3,0,0,104,40,[],2,PO.setdefault(("Bold",26),len(PO)),0x101214,0,-1)); E.append((3,118,0,350,40,[],0,PO.setdefault(("SemiBold",23),len(PO)),0xf2f3f4,0,-1))
B=bytearray(28)
def pose(b,al=4):
    while len(B)%al: B.append(0)
    r=len(B); B.extend(b); return r
imgs=b""
for n,(k,a) in IM.items():
    w,h=a.size; r=a.tobytes(); L=[]
    for y in range(h):
        l=r[y*w*4:(y+1)*w*4]; o=bytearray(); x=0
        while x<w:
            c=l[x*4:x*4+4]; e=x+1
            while e<w and l[e*4:e*4+4]==c: e+=1
            o+=struct.pack("<H",e-x)+c; x=e
        L.append(bytes(o))
    vus={}; pos=[]
    for l in L:
        if l not in vus: vus[l]=pose(l,1)
        pos.append(vus[l])
    imgs+=struct.pack("<3i",w,h,pose(struct.pack("<%di"%h,*pos)))
CH=sorted(set(list(range(32,127))+list(range(160,256))+[0x152,0x153,0x2013,0x2014,0x2018,0x2019,0x201c,0x201d,0x2022,0x2026,0x2192])); pol=b""
for (w,h),k in PO.items():
    f=FT(w,h); g=b""
    for c in CH:
        s=chr(c); x0,y0,x1,y1=f.getbbox(s,anchor="lm"); W,H=max(0,x1-x0),max(0,y1-y0); m=Image.new("L",(max(1,W),max(1,H)))
        if W and H: ImageDraw.Draw(m).text((-x0,-y0),s,font=f,fill=255,anchor="lm")
        g+=struct.pack("<I4hii",c,x0,y0,W,H,round(f.getlength(s)*64),pose(m.tobytes(),1) if W and H else 0)
    pol+=struct.pack("<2i",len(CH),pose(g))
el=b""
for s,x,y,w,h,k,al,po,co,a,b in E:
    assert len(k)<=4,k
    el+=struct.pack("<4h4B",x,y,w,h,s,len(k),al,po)+b"".join(struct.pack("4B",q,lo,hi,n) for q,lo,hi,n in k).ljust(16,b"\0")+struct.pack("<Iii",co,a,b)
o=(pose(el),pose(imgs),pose(pol)); B[:28]=struct.pack("<4s6i",b"MLP1",len(E),len(IM),len(PO),*o)
open(out,"wb").write(B); print(len(E),"elements,",len(IM),"images,",len(B)//1024,"Ko")
