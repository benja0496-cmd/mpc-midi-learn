# La page web de bout en bout : vrai module, faux MPC (web_t.c), vrai navigateur. Apres page.sh. python3 test/web.py
import subprocess,os,tempfile,time,urllib.request,urllib.error,http.client,json,sys,socket
from playwright.sync_api import sync_playwright
T="/tmp/mlt"; H=os.path.dirname(os.path.abspath(__file__)); bad=0
def ck(c,t):
    global bad; print("ok   " if c else "ECHEC",t); bad+=not c
AS=os.environ.get("WEB_AS")
if not AS: subprocess.check_call(["gcc","-std=gnu11","-w","-O1","-o",T+"/web_t",H+"/web_t.c",T+"/mlp.so",T+"/boutons_pistes.so",T+"/libecran.so",T+"/libasound.so.2","-ldl","-lpthread","-Wl,-rpath,"+T])
d=[tempfile.mkdtemp() for _ in "abc"]; open(d[0]+"/learns.txt","w").write("midi-learn\t1\nG\tfr\n")
e=dict(os.environ,ML_TEST="1",ML_RACINE=T+"/r",ML_DIR=d[0],ML_PAGE=d[1],ML_INPUT=d[2],ML_PORT="8399",LD_LIBRARY_PATH=T,LD_PRELOAD=T+"/mlp.so")
if AS: del e["LD_PRELOAD"]; e["ASAN_OPTIONS"]="detect_leaks=0:log_path=/tmp/asweb"
def lance():
    p=subprocess.Popen([AS or T+"/web_t"],cwd=T,env=e,stdin=subprocess.PIPE,stdout=subprocess.PIPE,stderr=subprocess.DEVNULL,text=True)
    while p.stdout.readline().strip()!="PRET": pass
    return p
p=lance()
def f(c): p.stdin.write(c+"\n"); p.stdin.flush(); return p.stdout.readline().strip()
def ouvert():
    s=socket.socket(); r=s.connect_ex(("127.0.0.1",8399)); s.close(); return r==0
def dem(m,u,h={}):
    c=http.client.HTTPConnection("127.0.0.1",8399,timeout=5); c.request(m,u,headers=h); r=c.getresponse(); return r.status,r.read()
ck(not ouvert(),"eteinte au depart"); f("demander"); f("photo w0.raw"); f("tap 500 36"); time.sleep(1.2); f("photo w1.raw"); ck(ouvert(),"WEB l'allume"); f("tap 1140 36")
ck(dem("GET","/")[0]==200,"page"); ck(dem("GET","/",{"Host":"mechant.example"})[0]==403,"nom inconnu refuse")
n0=json.loads(dem("GET","/etat?r=-1&g=-1")[1]); ck(len(n0["lignes"])>100,"%d lignes"%len(n0["lignes"])); ck(dem("POST","/faire?a=learn&id=1")[0]==404,"commande sans l'en-tete refusee")
ck(dem("GET","/etat?r=%d&g=%d"%(n0["rev"],n0["geste"]))[1].__len__()<80,"rien de neuf : reponse courte"); ck(dem("GET","/../../etc/passwd")[0]==404,"autre chemin")
s=[socket.create_connection(("127.0.0.1",8399)) for _ in range(20)]; t=time.time(); ck(dem("GET","/etat?r=-1&g=-1")[0]==200 and time.time()-t<1,"20 connexions muettes ne bloquent pas"); [x.close() for x in s]
x=socket.create_connection(("127.0.0.1",8399)); x.sendall(b"A"*5000); time.sleep(.2); x.close(); ck(dem("GET","/")[0]==200,"demande trop longue")
with sync_playwright() as pw:
    b=pw.chromium.launch(executable_path="/usr/bin/google-chrome",args=["--no-sandbox"]); pg=b.new_page(viewport={"width":1440,"height":860},locale="fr-BE"); er=[]
    pg.on("pageerror",lambda x:er.append(str(x))); pg.on("console",lambda m:er.append(m.text) if m.type=="error" else None)
    pg.goto("http://127.0.0.1:8399/"); pg.wait_for_selector("tbody tr"); tx=lambda q:pg.inner_text(q); w=lambda:pg.wait_for_timeout(700)
    ck("Contrôleur" in tx("#h"),"francais"); pg.screenshot(path=T+"/web1.png")
    pg.click("#learn"); w(); ck("ÉCOUTE" in tx("#learn"),"LEARN"); f("cc 2 120 5"); time.sleep(.06); f("cc 2 120 60"); w(); ck("CC 120" in tx("tr.neuf") and "touchez" in tx("#msg"),"la commande apparait"); pg.screenshot(path=T+"/web2.png")
    f("p 0 1 .4"); w(); ck("»" in tx("#msg") and "CC 120" in tx("tr.sel"),"reliee : "+tx("#msg").split("\n")[0])
    for n,v in ((121,.2),(122,.7)): f("cc 2 %d 5"%n); time.sleep(.06); f("cc 2 %d 60"%n); time.sleep(.4); f("p 1 3 %s"%v); w()
    ck("2 commandes" in tx("tr.sel"),"doublon"); pg.keyboard.press("l"); w(); ck(tx("#learn")=="LEARN","touche L"); f("cc 2 120 127"); w(); ck(float(f("lire 0 1"))>.99,"le learn pilote le plugin"); ck("CC 120" in tx("tr.sel"),"bouger choisit la ligne")
    f("cc 2 122 30"); w(); ck(pg.locator("#d li").count()==2,"groupe de doublons"); pg.screenshot(path=T+"/web3.png")
    pg.locator("#d li .sup").first.click(); ck("Confirmer" in tx("#d"),"demande confirmation"); w(); pg.locator("#d li .sur").first.click(); w(); ck(pg.locator("#d li").count()==0 and "commandes" not in tx("tr.sel") if pg.locator("tr.sel").count() else True,"supprime")
    m0=pg.inner_text("tr:has-text('CC 120') td:nth-child(6)"); pg.click("tr:has-text('CC 120')"); w(); pg.click("text=Changer le mode"); w(); pg.click("text=Changer le mode"); w(); ck(pg.inner_text("tr:has-text('CC 120') td:nth-child(6)")!=m0,"mode")
    pg.fill("#q","gaia"); w(); ck(0<pg.locator("tbody tr").count()<20,"recherche"); pg.fill("#q",""); pg.click("text=EN"); w(); ck("Controller" in tx("#h"),"anglais"); pg.click("#o button:nth-child(2)"); w(); pg.screenshot(path=T+"/web4.png")
    pg.set_viewport_size({"width":420,"height":850}); w(); pg.screenshot(path=T+"/web5.png"); pg.set_viewport_size({"width":1440,"height":860})
    f("fin"); p.wait(); pg.wait_for_timeout(4000); ck(pg.locator("body.coupe").count()==1,"MPC arretee : la page le dit"); p=lance(); pg.wait_for_timeout(3500); ck(pg.locator("body.coupe").count()==0 and pg.locator("tbody tr").count()>5,"et revient seule, allumee apres redemarrage")
    er=[x for x in er if "Failed to load" not in x and "ERR_" not in x]; ck(not er,"pas d'erreur dans la page "+str(er[:2])); b.close()
f("demander"); f("tap 500 36"); time.sleep(1.2); ck(not ouvert(),"WEB l'eteint"); f("fin"); print("ECHECS" if bad else "WEB OK")
print(open(d[0]+"/learns.txt").read().split("\n")[:3])
