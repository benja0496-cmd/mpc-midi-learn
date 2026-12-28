# Dessine l'ecran du plugin MIDI Learn (1280 x 628), d'apres la maquette validee.
import os,re,shutil,sys
SDK=os.environ["MPC_SDK"]; HERE=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[SDK+"/tools"]
import gen_ui as G
from PIL import Image,ImageDraw,ImageFont
OUT=SDK+"/plugins/MidiLearn/skins"; shutil.rmtree(OUT,ignore_errors=True); os.makedirs(OUT)
I={}
for m in re.findall(r"enum \{(.*?)\}",open(HERE+"/plugin/src/ids.h").read()):
    for k,v in re.findall(r"(\w+) = ([^,]+)",m): I[k]=eval(v,{},I)
globals().update(I)
BG,PAN,CARD,LINE,TXT,MUT,YEL,DARK=("#101214","#1a1d20","#2c3135","#3a4147","#f2f3f4","#a9b0b6","#ffc928","#101214")
F=lambda w,h:ImageFont.truetype(SDK+"/tools/fonts/TitilliumWeb-%s.ttf"%w,h)
S=4
LG=0; N=lambda n: n
def save(im,n): im.save(os.path.join(OUT,N(n))); return n
def carte(w,h,fill,trait=None,ep=3,r=10):
    im=Image.new("RGBA",(w*S,h*S),(0,0,0,0)); ImageDraw.Draw(im).rounded_rectangle((0,0,w*S-1,h*S-1),r*S,fill=fill,outline=trait,width=ep*S if trait else 0); return im
petit=lambda im:im.resize((im.width//S,im.height//S),Image.LANCZOS)
def bouton(n,w,h,t,fill,c,trait=None,px=28,poids="SemiBold"):
    im=petit(carte(w,h,fill,trait)); f=F(poids,px)
    if t:
        assert f.getlength(t)<=w-12,(t,w); ImageDraw.Draw(im).text((w//2,h//2),t,font=f,fill=c,anchor="mm")
    return save(im,n) if n else im
save(Image.new("RGBA",(8,8),(0,0,0,0)),"vide.png")
# --- dessins des controleurs (originaux, au trait)
DW,DH=212,100
def dessin(k,sel):
    im=carte(DW,DH,DARK if sel else "#22262a",YEL if sel else CARD); d=ImageDraw.Draw(im); c=YEL if sel else "#b9c0c5"; ox,oy,z=39,8,.9
    P=lambda x,y:((ox+x*z)*S,(oy+y*z)*S); e=int(2.4*S)
    def L(*p,w=e): d.line([P(*q) for q in p],fill=c,width=w,joint="curve")
    def R(x,y,w,h,r=2,plein=False): d.rounded_rectangle((*P(x,y),*P(x+w,y+h)),r*S,outline=c,width=e,fill=c if plein else None)
    def C(x,y,r): d.ellipse((*P(x-r,y-r),*P(x+r,y+r)),outline=c,width=e)
    R(2,2,146,54,6)
    if k==0:
        for i,y in enumerate((36,28,42,32,25,40,31,44)): x=17+i*17; L((x,20),(x,49)); L((x-5,y),(x+5,y),w=5*S//2+4); R(x-3,9,6,4,0,True)
    elif k==1:
        for i in range(16): R(10+i*8.2,34,5,13,0,True)
        C(20,18,7); C(130,18,7)
        for i in range(7): R(42+i*10,15,5,6,0,True)
    elif k==2:
        R(10,9,64,40,3)
        for i,y in enumerate((26,18,30,22,33)): L((19+i*11,42),(19+i*11,y))
        for i in range(8): C(90+(i%4)*15,19+(i//4)*20,5)
    elif k==3:
        for i in range(4): C(20+i*20,17,6)
        R(98,10,17,14); R(122,10,17,14); L((12,55),(12,32),(138,32),(138,55))
        for i in range(8): L((26+i*14,32),(26+i*14,55))
    elif k==4:
        for i in range(16): R(35+(i%8)*10.5,10+(i//8)*20,8,16,1) if False else None
        for i in range(12): R(14+(i%6)*21,9+(i//6)*21,16,16,2)
    elif k==5:
        for i in range(8): x,y=22+(i%4)*35,16+(i//4)*25; C(x,y,8); L((x,y),(x,y-8))
    else: d.text(P(75,29),"?",font=F("Bold",40*S),fill=c,anchor="mm")
    return petit(im)
bande=Image.new("RGBA",(DW,DH*NIMG),(0,0,0,0))
for i in range(2*NART): bande.paste(dessin(i%NART,i>=NART),(0,DH*i))
save(bande,"controleurs.png")
# --- tout ce qui suit est dessine deux fois : en francais (nom.png), puis en anglais (nom_en.png)
EN={'Contrôleur': 'Controller', 'Commande': 'Control', 'Canal': 'Ch.', 'Plugin / piste': 'Plugin / track', 'Paramètre': 'Parameter', 'Mode': 'Mode', 'Doublon': 'Duplicate', 'Tous': 'All', 'Doublons': 'Duplicates', 'Entre contrôleurs': 'Across devices', 'Vides': 'Empty', "J'ÉCOUTE…": 'LISTENING…', 'Changer le mode': 'Change the mode', 'Supprimer': 'Delete', 'Reprendre dans le plugin': 'Take over from the MPC', 'Relire le projet': 'Reload project', 'Actif': 'Active', 'Réessayer': 'Try again', 'Fermer': 'Close', 'Confirmer ?': 'Confirm?', 'dans la MPC': 'in the MPC', 'Module absent': 'Module missing', "Le dossier du plugin est incomplet, ou le module n'est pas encore chargé.": 'The plugin folder is incomplete, or the module is not loaded yet.', 'Recopiez le dossier du plugin, puis éteignez et rallumez la MPC.': 'Copy the plugin folder again, then turn the MPC off and on.', 'Redémarrez la MPC': 'Restart the MPC', 'Le module est installé. Il sera chargé au prochain démarrage.': 'The module is installed. It will load at the next start.', 'Enregistrez votre projet, éteignez la MPC, puis rallumez-la.': 'Save your project, turn the MPC off, then on again.', 'Addin Restore manque': 'Addin Restore is missing', 'Le module est installé, mais rien ne le charge au démarrage.': 'The module is installed, but nothing loads it at start.', 'Installez Addin Restore (Open MPC), puis redémarrez la MPC.': 'Install Addin Restore (Open MPC), then restart the MPC.', 'Module mis de côté': 'Module set aside', "La MPC s'est arrêtée trois fois de suite juste après son démarrage.": 'The MPC stopped three times in a row just after starting.', 'Touchez « Réessayer », puis éteignez et rallumez la MPC.': 'Press "Try again", then turn the MPC off and on.', 'MIDI indisponible': 'MIDI unavailable', 'Le module est chargé, mais il ne peut pas ouvrir le MIDI de la MPC.': "The module is loaded, but it cannot open the MPC's MIDI.", 'Éteignez et rallumez la MPC. Le détail est dans journal.txt.': 'Turn the MPC off and on. Details are in journal.txt.', 'Autre machine': 'Other machine', 'Cette version est faite pour la MPC Live III seulement.': 'This version is for the MPC Live III only.', 'LEARN': 'LEARN', '': ''}
LG=0; X=lambda t: EN[t] if LG else t; N=lambda n: n[:-4]+"_en.png" if LG else n
for LG in (0,1):
    # --- fonds
    RX=256; COLS={1:((268,156),(430,92),(530,40),(582,210),(798,188),(992,96),(1092,168)),0:(None,(268,100),(378,46),(438,290),(734,250),(992,96),(1092,168))}
    TIT=("Contrôleur","Commande","Canal","Plugin / piste","Paramètre","Mode","Doublon"); RY,RH=106,50
    for a in (0,1):
        bg=Image.new("RGB",(1280,628),BG); d=ImageDraw.Draw(bg); d.rectangle((0,0,236,628),fill=PAN)
        for c,t in zip(COLS[a],TIT):
            if c: d.text((c[0],90),X(t),font=F("Regular",20),fill=MUT,anchor="lm")
        for i in range(1,NROW+1): d.line((RX,RY+i*RH,1260,RY+i*RH),fill=CARD,width=1)
        save(bg,"fond%d.png"%a)
    AL=(12,12,114,56); UP=(132,12,44,56); DO=(180,12,44,56)
    for s in (0,1): bouton("all_%d.png"%s,AL[2],AL[3],"",DARK if s else "#22262a",TXT,YEL if s else CARD); im=Image.open(OUT+"/"+N("all_%d.png"%s)); ImageDraw.Draw(im).text((12,28),"ALL",font=F("Bold",27),fill=TXT,anchor="lm"); save(im,"all_%d.png"%s)
    def fleche(n,w,h,pts): im=carte(w,h,CARD); ImageDraw.Draw(im).line([(x*S,y*S) for x,y in pts],fill=TXT,width=4*S,joint="curve"); save(petit(im),n)
    fleche("haut.png",44,56,((13,33),(22,23),(31,33))); fleche("bas.png",44,56,((13,23),(22,33),(31,23)))
    fleche("prec.png",62,56,((36,17),(25,28),(36,39))); fleche("suiv.png",62,56,((26,17),(37,28),(26,39)))
    TB=[]; x=RX
    for t,w in (("Tous",122),("Doublons",184),("Entre contrôleurs",250),("Vides",130)): TB.append((t,(x,14,w,54))); x+=w+6
    for k,(t,b) in enumerate(TB):
        for s in (0,1):
            im=bouton(None,b[2],b[3],"","#f2f3f4" if s else CARD,TXT); ImageDraw.Draw(im).text((14,27),X(t),font=F("SemiBold",25),fill=DARK if s else TXT,anchor="lm"); save(im,"onglet%d_%d.png"%(k,s))
    LE=(1070,12,190,58); bouton("learn_0.png",LE[2],LE[3],"LEARN",DARK,YEL,YEL,30,"Bold"); bouton("learn_1.png",LE[2],LE[3],X("J'ÉCOUTE…"),YEL,DARK,YEL,28,"Bold")
    bouton("ligne.png",1004,RH,"","#3b3210",TXT,YEL)
    BY=562
    MO=(RX,BY,236,56); SU=(RX+246,BY,170,56); RE=(RX,BY,300,56); PJ=(RX+424,BY,220,56); LA=(RX+654,BY,130,56); PV=(1068,BY,62,56); NX=(1198,BY,62,56)
    bouton("mode.png",MO[2],MO[3],X("Changer le mode"),CARD,TXT,px=26); bouton("suppr.png",SU[2],SU[3],X("Supprimer"),CARD,"#ff9d8a",px=26); bouton("reprendre.png",RE[2],RE[3],X("Reprendre dans le plugin"),YEL,DARK,px=25); bouton("projet.png",PJ[2],PJ[3],X("Relire le projet"),CARD,TXT,px=26)
    im=Image.new("RGBA",(100,56),(0,0,0,0)); d=ImageDraw.Draw(im); d.ellipse((2,21,16,35),fill="#5ad18b"); d.text((24,28),X("Actif"),font=F("SemiBold",23),fill=TXT,anchor="lm"); save(im,"actif.png")
    ETATS={0:("Module absent","Le dossier du plugin est incomplet, ou le module n'est pas encore chargé.","Recopiez le dossier du plugin, puis éteignez et rallumez la MPC."),
     2:("Redémarrez la MPC","Le module est installé. Il sera chargé au prochain démarrage.","Enregistrez votre projet, éteignez la MPC, puis rallumez-la."),
     3:("Addin Restore manque","Le module est installé, mais rien ne le charge au démarrage.","Installez Addin Restore (Open MPC), puis redémarrez la MPC."),
     4:("Module mis de côté","La MPC s'est arrêtée trois fois de suite juste après son démarrage.","Touchez « Réessayer », puis éteignez et rallumez la MPC."),
     5:("MIDI indisponible","Le module est chargé, mais il ne peut pas ouvrir le MIDI de la MPC.","Éteignez et rallumez la MPC. Le détail est dans journal.txt."),
     6:("Autre machine","Cette version est faite pour la MPC Live III seulement.","")}
    for k,(a,b,c) in ETATS.items():
        im=Image.new("RGB",(1280,628),BG); d=ImageDraw.Draw(im); d.text((640,220),X(a),font=F("Bold",52),fill=YEL,anchor="mm")
        for y,t in ((305,b),(350,c)): d.text((640,y),X(t),font=F("Regular",30),fill=TXT,anchor="mm")
        save(im,"etat%d.png"%k)
    bouton("reessayer.png",260,70,X("Réessayer"),YEL,DARK,px=30,poids="Bold")
    # --- fenetre des doublons
    WX,WY,WW,WH=60,46,1160,536; WRY,WRH=WY+116,56; WC=((84,170),(262,96),(366,44),(418,214),(640,214),(862,96))
    im=Image.new("RGBA",(1280*S//2,628*S//2),(8,9,10,215)); d=ImageDraw.Draw(im); z=S//2
    d.rounded_rectangle((WX*z,WY*z,(WX+WW)*z,(WY+WH)*z),14*z,fill=PAN,outline=YEL,width=3*z); im=im.resize((1280,628),Image.LANCZOS); d=ImageDraw.Draw(im)
    for c,t in zip(WC,("Contrôleur","Commande","Canal","Plugin / piste","Paramètre","Mode")): d.text((c[0],WY+98),X(t),font=F("Regular",20),fill=MUT,anchor="lm")
    for i in range(1,NWIN+1): d.line((WX+14,WRY+i*WRH,WX+WW-14,WRY+i*WRH),fill=CARD,width=1)
    save(im,"fenetre.png"); bouton("fermer.png",150,56,X("Fermer"),CARD,TXT,px=26); bouton("ligne2.png",WW-28,WRH,"","#3b3210",TXT,YEL)
    WBW,WBH=218,46; bd=Image.new("RGBA",(WBW,WBH*4),(0,0,0,0))
    for k,(t,f,c) in enumerate((("",None,None),(X("Supprimer"),CARD,"#ff9d8a"),(X("Confirmer ?"),"#d9472f","#ffffff"))):
        if f: bd.paste(bouton(None,WBW,WBH,t,f,c,px=24),(0,k*WBH))
    ImageDraw.Draw(bd).text((WBW//2,3*WBH+WBH//2),X("dans la MPC"),font=F("Regular",22),fill=MUT,anchor="mm"); save(bd,"supprimer4.png")
    for l in (0,1): bouton("langue_%d.png"%l,LA[2],LA[3],"",CARD,TXT); im=Image.open(OUT+"/"+N("langue_%d.png"%l)); d=ImageDraw.Draw(im); [d.text((x,28),t,font=F("Bold",24),fill=YEL if k==l else MUT,anchor="mm") for k,(x,t) in enumerate(((34,"FR"),(96,"EN")))]; d.line((65,16,65,40),fill=MUT,width=2); save(im,"langue_%d.png"%l)
# --- habillage
D=G.obj(("version",1),("handleName","Data")); H=lambda p:"Parameter %d"%p
IMGS={}
def img(n,b,inv=(),film=0,p=None):
    q=[("version",2),("imageType","FilmStrip" if film else "Regular"),("colour","0"),("image",n)]+([("numFrames",film),("handleName","Data")] if film else [])
    e=G.entry(n[:-4],"Image",G.obj(*q),"%d %d %d %d"%tuple(b),"No","Show","Always",[("Data",H(p))] if film else (),list(inv) or None); IMGS[id(e)]=(n,b,inv,film,p); return e
def lab(t,b,px,c="fff2f3f4",poids="SemiBold",j="left verticallyCentred",inv=()): return G.entry("texte %d"%t,"Label",G.label_data("Value",c,round(px*1.52),j,None,poids),"%d %d %d %d"%tuple(b),"No","Show","Always",[("Data",H(P_TEXT+t))],list(inv) or None)
def hit(n,a,b,inv=()): return G.entry(n,"Button",G.obj(("version",2),("onImage","vide.png"),("offImage","vide.png"),("buttonId",a),("numButtonsInGroup",NACT+1),("handleName","Data"),("gestureBehaviour","Instant")),"%d %d %d %d"%tuple(b),"No","Show","Always",[("Data",H(P_ACTION))],list(inv) or None)
si=lambda i,n,p:["IndexedEnabling/%d/%d/%s"%(i,n,H(p))]
L=[]
for a in (0,1): L.append(img("fond%d.png"%a,(0,0,1280,628),si(a,2,P_ALL)))
for s in (0,1): L.append(img("all_%d.png"%s,AL,si(s,2,P_ALL)))
L+=[lab(T_ALLN,(64,12,54,56),24,"ffffc928",j="right verticallyCentred"),img("haut.png",UP),img("bas.png",DO)]
for i in range(NDEV):
    y=76+i*108; L+=[img("controleurs.png",(12,y,DW,DH),(),NIMG,P_IMG+i),lab(T_NAME+i,(20,y+60,152,36),21),lab(T_COUNT+i,(160,y+59,52,38),23,"ffffc928",j="right verticallyCentred")]
for k,(t,b) in enumerate(TB):
    for s in (0,1):
        v=["RangedEnabling/%d/%d/%d/%s"%(lo,hi,NTAB,H(P_TAB)) for lo,hi in ([(k,k)] if s else [])]
        L.append(img("onglet%d_%d.png"%(k,s),b,v))
    for LG in (0,1):
        w=F("SemiBold",25).getlength(X(t)); assert b[2]-22-w>=F("SemiBold",25).getlength("00" if k==3 else "000"),(X(t),b[2]-22-w)
        for s,c in ((0,"fff2f3f4"),(1,"ff101214")):
            for o in range(NTAB):
                if (o==k)==bool(s): L.append(lab(T_TABN+k,(b[0]+20+int(w),b[1],b[2]-22-int(w),b[3]),25,c,inv=si(o,NTAB,P_TAB)+si(LG,2,P_LANG)))
for s in (0,1): L.append(img("learn_%d.png"%s,LE,si(s,2,P_LEARN)))
L.append(img("actif.png",(968,13,100,56),si(1,NETAT,P_STATUT)))
for i in range(NROW):
    y=RY+i*RH; L.append(img("ligne.png",(RX,y,1004,RH),si(i,NROW+1,P_SEL)))
    for a in (0,1):
        for j,c in enumerate(COLS[a]):
            if c: L.append(lab(T_ROW+i*NCOL+j,(c[0],y,c[1],RH),23,("fff2f3f4","fff2f3f4","fff2f3f4","fff2f3f4","fff2f3f4","ffa9b0b6","ffffc928")[j],"Bold" if j==1 else "SemiBold" if j in (0,4,6) else "Regular",inv=si(a,2,P_ALL)))
    L.append(lab(T_MPC+i,(COLS[0][5][0],y,COLS[0][5][1],RH),23,"ffff5a47","Bold"))
L+=[lab(T_INFO1,(RX+4,512,1000,46),25),lab(T_INFO2,(RX+4,BY,410,56),25,"ffffc928",inv=si(1,2,P_LEARN))]
L+=[img("langue_%d.png"%l,LA,si(l,2,P_LANG)) for l in (0,1)]
L+=[img("mode.png",MO,si(1,3,P_KIND)),img("suppr.png",SU,si(1,3,P_KIND)),img("reprendre.png",RE,si(2,3,P_KIND)),img("projet.png",PJ),img("prec.png",PV),img("suiv.png",NX),lab(T_PAGE,(1130,BY,68,56),21,j="centred")]
# les touchers au-dessus de tout
L+=[hit("all",A_ALL,AL),hit("haut",A_UP,UP),hit("bas",A_DOWN,DO),hit("learn",A_LEARN,LE)]
L+=[hit("controleur %d"%i,A_DEV+i,(12,76+i*108,DW,DH)) for i in range(NDEV)]+[hit("onglet %d"%k,A_TAB+k,b) for k,(t,b) in enumerate(TB)]+[hit("ligne %d"%i,A_ROW+i,(RX,RY+i*RH,1004,RH)) for i in range(NROW)]
L+=[hit("doublon %d"%i,A_DUP+i,(1084,RY+i*RH,176,RH)) for i in range(NROW)]
L+=[hit("mode",A_MODE,MO,si(1,3,P_KIND)),hit("supprimer",A_DEL,SU,si(1,3,P_KIND)),hit("reprendre",A_TAKE,RE,si(2,3,P_KIND)),hit("projet",A_RELOAD,PJ),hit("langue",A_LANG,LA),hit("precedent",A_PREV,PV),hit("suivant",A_NEXT,NX)]
def deux(l):                              # une image qui change avec la langue : deux elements, chacun pour sa langue
    o=[]
    for e in l:
        q=IMGS.get(id(e)); n=q[0] if q else None; a=OUT+"/"+(n or ""); b=a[:-4]+"_en.png"
        if not n or not os.path.exists(b) or n.startswith("langue_") or open(a,"rb").read()==open(b,"rb").read(): o.append(e); continue
        o+=[img(n,q[1],list(q[2])+si(0,2,P_LANG),*q[3:]),img(n[:-4]+"_en.png",q[1],list(q[2])+si(1,2,P_LANG),*q[3:])]
    return o
defs=[]
for k in ETATS:
    kids=[img("etat%d.png"%k,(0,0,1280,628))]
    if k==4: kids+=[img("reessayer.png",(510,420,260,70)),hit("reessayer",A_REARM,(510,420,260,70))]
    kids.append(G.entry("bloque","Button",G.obj(("version",2),("onImage","vide.png"),("offImage","vide.png"),("buttonId",NACT),("numButtonsInGroup",NACT+1),("handleName","Data"),("gestureBehaviour","Instant")),"0 0 1280 410","No","Show","Always",[("Data",H(P_ACTION))]))
    defs.append(("etat %d"%k,G.component_definition([],deux(kids),"ff101214"))); L.append(G.entry("etat","etat %d"%k,D,"0 0 1280 628","No","Show","Always",[("Data",H(P_ACTION))],si(k,NETAT,P_STATUT)))
W=[img("fenetre.png",(0,0,1280,628)),G.entry("bloque","Button",G.obj(("version",2),("onImage","vide.png"),("offImage","vide.png"),("buttonId",NACT),("numButtonsInGroup",NACT+1),("handleName","Data"),("gestureBehaviour","Instant")),"0 0 1280 628","No","Show","Always",[("Data",H(P_ACTION))])]
W+=[lab(T_WTITLE,(84,WY+16,940,56),30,"ffffc928","Bold")]
FE=(WX+WW-170,WY+16,150,56); BP=WY+WH-68; W1=(WX+WW-222,BP,62,56); W2=(WX+WW-82,BP,62,56)
for i in range(NWIN):
    y=WRY+i*WRH; W.append(img("ligne2.png",(WX+14,y,WW-28,WRH),si(i,NWIN+1,P_WSEL)))
    for j,c in enumerate(WC): W.append(lab(T_WROW+i*NWCOL+j,(c[0],y,c[1],WRH),23,"ffa9b0b6" if j==5 else "fff2f3f4","Bold" if j==1 else "SemiBold" if j in (0,4) else "Regular"))
    W.append(lab(T_WMPC+i,(WC[5][0],y,WC[5][1],WRH),23,"ffff5a47","Bold"))
    W.append(img("supprimer4.png",(WX+WW-238,y+5,WBW,WBH),(),4,P_WB+i))
W+=[img("fermer.png",FE),img("prec.png",W1),img("suiv.png",W2),lab(T_WINFO,(84,BP,840,56),24),lab(T_WPAGE,(W1[0]+62,BP,78,56),21,j="centred"),hit("fermer",A_CLOSE,FE),hit("w prec",A_WPREV,W1),hit("w suiv",A_WNEXT,W2)]
W+=[hit("w suppr %d"%i,A_WDEL+i,(WX+WW-238,WRY+i*WRH,WBW,WRH)) for i in range(NWIN)]
defs.append(("fenetre",G.component_definition([],deux(W),"00000000"))); L.append(G.entry("fenetre","fenetre",D,"0 0 1280 628","No","Show","Always",[("Data",H(P_ACTION))],si(1,2,P_WIN)))
tab=G.obj(("version",1),("tabName","MIDI LEARN"),("fnKeyIndex",0),("fnKeySubIndex",0),("componentDefinition",G.component_definition([],deux(L),"ff101214")),("qlinkBoundsData",[]))
tui=G.obj(("pageData",G.obj(("version",1),("componentDefinitions",G.obj(("version",2),("importFiles",[]),("localComponentDefinitions",[G.obj(("key",k),("value",v)) for k,v in defs]))),("replacementStrings",[]),("info",G.obj(("version",1),("type","CompleteDescription"))),("tabs",[tab]))))
none=G.obj(*[("Q-Link %d"%i,-1) for i in range(1,17)])
q=G.obj(("version",4),("info",G.obj(("version",1),("type","CompleteDescription"))),("Screen Mode Q-Links",G.obj(("version",4),("map",[G.obj(("Tab",1),("SubTab",1),("Bank Direction","Column"),("Q-Links",none))]))),("Program Mode Q-Links",none))
for f in os.listdir(OUT):                 # les _en identiques ne servent pas
    if f.endswith("_en.png") and (f.startswith("langue_") or open(OUT+"/"+f,"rb").read()==open(OUT+"/"+f.replace("_en.png",".png"),"rb").read()): os.remove(OUT+"/"+f)
open(OUT+"/TUI.json","w",encoding="utf-8",newline="\n").write(G.dump_json(tui)+"\n"); open(OUT+"/Q-Links.json","w",newline="\n").write(G.dump_json(q)+"\n")
print(len(L),"elements")
