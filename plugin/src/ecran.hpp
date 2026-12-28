// La logique de l'ecran, la meme pour le plugin (parametres de la MPC) et pour la page du launcher (dessinee par page.cpp).
#pragma once
#include "api.h"
#include "ids.h"
#include <algorithm>
#include <chrono>
#include <cctype>
#include <cstring>
#include <initializer_list>
#include <string>
#include <strings.h>
#include <vector>

namespace ml {
enum { ABSENT = 0, ACTIF, REDEMARRER, SANS_RESTORE, COUPE, SANS_MIDI, AUTRE };
enum { TOUS, DOUBLONS, ENTRE, VIDES };
constexpr int kNum = P_TEXT + NTEXT;
constexpr uint32_t kNeuf = 0xFFFFFFFFu;        // la ligne d'une commande qu'on vient de bouger et qui n'a pas encore de learn
inline long long nowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
}
inline int dessinDe(const std::string& n)            // 0 mixer, 1 pas, 2 ecran, 3 clavier, 4 pads, 5 potentiometres, 6 inconnu
{
    auto a = [&](std::initializer_list<const char*> l) { for (const char* m : l) if (strcasestr(n.c_str(), m)) return true; return false; };
    if (a({"pad", "apc", "mpd", "push", "maschine", "fire"})) return 4;
    if (a({"mixer", "nanokontrol", "fader", "midimix", "x-touch", "faderfox"})) return 0;
    if (a({"abra", "step", "sequencer", "16"})) return 1;
    if (a({"nanopi", "touch", "ecran", "screen", "android"})) return 2;
    if (a({"launch control", "launchcontrol", "twister", "qlink", "q-link", "encod", "knob", "esp32", "xone"})) return 5;
    return 3;
}
inline std::string mince(const std::string& s) { std::string o; for (unsigned char c : s) if (c > 32) o += (char)std::tolower(c); return o; }

class Ecran
{
public:
    virtual ~Ecran() = default;

protected:
    bool en_ = true;                                                         // langue : anglais, sinon francais
    const char* tr(const char* fr, const char* en) const { return en_ ? en : fr; }

protected:
    virtual void push(int i, int v) = 0;                                     // un parametre (ids.h)
    virtual void texte(int i, const std::string& s, bool force) = 0;         // un texte

    struct Ligne { ml_row r; std::string cle; int cibles, commandes; bool aussi, entre; };
    static bool vide(const ml_row& r) { return !r.param[0]; }
    static bool neuf(const ml_row& r) { return r.id == kNeuf; }
    static bool meme(const ml_row& a, const ml_row& b) { return a.type == b.type && a.ch == b.ch && a.num == b.num; }
    static std::string commande(const ml_row& r)
    {
        return r.type == ML_BEND ? "Pitch" : (r.type == ML_NOTE ? "Note " : "CC ") + std::to_string(r.num);
    }
    void lire()
    {
        std::vector<ml_row>& v = brut_;
        v.resize(2048);
        ml_dev d[32];
        const int nd = api_->devs(d, 32), n = api_->rows(v.data(), (int)v.size());
        lignes_.clear();
        for (int i = 0; i < n; ++i) lignes_.push_back({v[i], {}, 0, 0, false, false});
        // Une fonction = un plugin et un parametre. Les fiches de deux plugins differents ne sont pas des doublons entre elles.
        std::vector<std::string> f(n), p(n);
        for (int i = 0; i < n; ++i) { p[i] = mince(v[i].plugin); f[i] = p[i] + "\t" + mince(v[i].param); }
        for (int i = 0; i < n; ++i)
        {
            Ligne& a = lignes_[i];
            if (vide(a.r)) continue;
            for (int k = 0; k < n; ++k)
            {
                const ml_row& b = v[k];
                if (vide(b)) continue;
                const bool memeDev = !std::strcmp(a.r.dev, b.dev), memeCmd = meme(a.r, b) && memeDev;
                if (k != i && memeCmd && a.r.mpc != b.mpc && mince(a.r.param) == mince(b.param)) { a.aussi = true; continue; }   // le meme learn des deux cotes
                if (a.r.mpc != b.mpc) continue;
                if (memeCmd && (a.r.mpc || p[i] == p[k])) ++a.cibles;
                if (f[i] == f[k]) { ++a.commandes; if (!memeDev) a.entre = true; }
            }
            a.cle = a.commandes > 1 ? "0" + f[i] : "1" + std::string(a.r.dev) + commande(a.r) + std::to_string(a.r.ch) + p[i];
        }
        // La commande qu'on vient de bouger apparait tout de suite, meme sans learn.
        ml_row m;
        ecoute_ = api_->learning() == 1;
        geste_la_ = api_->moved(&m);
        bouge_ = m;
        if (geste_la_)
        {
            bool la = false;
            for (int i = 0; i < n; ++i) la = la || (meme(v[i], m) && !std::strcmp(v[i].dev, m.dev));
            if (ecoute_ ? !m.id : !la) { m.id = kNeuf; lignes_.push_back({m, {}, 0, 0, false, false}); }
        }
        // Colonne de gauche : les controleurs branches, ceux qui ont des learns, puis les commandes encore sans controleur.
        std::vector<std::string> noms;
        auto voir = [&](const char* s) { if (*s && std::find(noms.begin(), noms.end(), s) == noms.end()) noms.push_back(s); };
        for (int i = 0; i < nd; ++i) if (d[i].online) voir(d[i].name);
        for (int i = 0; i < n; ++i) voir(v[i].dev);
        bool inconnu = false;
        for (int i = 0; i < n; ++i) if (!v[i].dev[0]) inconnu = true;
        if (inconnu) noms.push_back("");
        devs_ = noms;
        if (!tous_ && std::find(devs_.begin(), devs_.end(), dev_) == devs_.end()) tous_ = true;
    }
    bool garde(const Ligne& l, int onglet) const
    {
        if (!tous_ && dev_ != l.r.dev) return false;
        if (onglet == DOUBLONS) return l.cibles > 1 || l.commandes > 1 || l.aussi;
        if (onglet == ENTRE) return l.entre;
        if (onglet == VIDES) return vide(l.r) && !neuf(l.r);
        return true;
    }
    std::vector<int> liste(int onglet) const
    {
        std::vector<int> o;
        for (int i = 0; i < (int)lignes_.size(); ++i) if (garde(lignes_[i], onglet)) o.push_back(i);
        std::stable_sort(o.begin(), o.end(), [&](int x, int y) {
            const Ligne &a = lignes_[x], &b = lignes_[y];
            if ((onglet == DOUBLONS || onglet == ENTRE) && a.cle != b.cle) return a.cle < b.cle;
            if (const int c = std::strcmp(a.r.dev, b.r.dev)) return a.r.dev[0] && b.r.dev[0] ? c < 0 : a.r.dev[0] != 0;
            if (a.r.ch != b.r.ch) return a.r.ch < b.r.ch;
            if (a.r.type != b.r.type) return a.r.type < b.r.type;
            return a.r.num < b.r.num;
        });
        return o;
    }
    const Ligne* choisie() const
    {
        for (const Ligne& l : lignes_) if (sel_ && l.r.id == sel_) return &l;
        return nullptr;
    }
    const char* modeDe(const ml_row& r) const
    {
        static const char* const m[2][4] = {{"Direct", "Inversé", "Bascule", "Relatif"}, {"Direct", "Inverted", "Toggle", "Relative"}};
        return neuf(r) ? "" : r.mpc ? "MPC" : m[en_][r.mode & 3];
    }
    const char* genreDe(const ml_row& r) const
    {
        static const char* const g[2][6] = {{"", "bouton", "potentiomètre", "encodeur", "encodeur", "encodeur"}, {"", "button", "pot", "encoder", "encoder", "encoder"}};
        return g[en_][r.genre < MK_N ? r.genre : 0];
    }
    void aller(uint32_t id)                          // choisit et montre une ligne ; garde l'onglet si elle y est
    {
        for (const Ligne& l : lignes_) if (l.r.id == id)
        {
            if (!tous_) dev_ = l.r.dev;
            if (!garde(l, onglet_)) onglet_ = TOUS;
            sel_ = id;
            const std::vector<int> o = liste(onglet_);
            for (int k = 0; k < (int)o.size(); ++k) if (lignes_[o[k]].r.id == id) page_ = k / NROW;
            for (int k = 0; k < (int)devs_.size(); ++k) if (devs_[k] == l.r.dev) pageDev_ = k / NDEV;
            return;
        }
    }
    void suivre()                                    // un bouton bouge : sa ligne est choisie
    {
        uint32_t id = 0;
        int note = -1;
        for (const Ligne& l : lignes_)
        {
            if (!meme(l.r, bouge_) || std::strcmp(l.r.dev, bouge_.dev)) continue;
            const int n = neuf(l.r) ? 4 : !l.r.mpc && l.r.live ? 3 : l.r.mpc && !vide(l.r) ? 2 : 1;
            if (n > note) { note = n; id = l.r.id; }
        }
        if (id) aller(id);
    }
    int combien(int onglet) const { int n = 0; for (const Ligne& l : lignes_) n += garde(l, onglet) && !neuf(l.r); return n; }
    void dessiner(bool force)
    {
        const int np = std::max(1, ((int)devs_.size() + NDEV - 1) / NDEV);
        pageDev_ = std::min(pageDev_, np - 1);
        for (int i = 0; i < NDEV; ++i)
        {
            const int k = pageDev_ * NDEV + i;
            const bool la = k < (int)devs_.size();
            const std::string n = la ? devs_[k] : "";
            int c = 0;
            if (la) for (const Ligne& l : lignes_) c += n == l.r.dev && !neuf(l.r);
            push(P_IMG + i, la ? (n.empty() ? 6 : dessinDe(n)) + (!tous_ && n == dev_ ? NART : 0) : NIMG - 1);
            texte(T_NAME + i, la ? (n.empty() ? tr("Non attribués", "Unassigned") : n) : "", force);
            texte(T_COUNT + i, la ? std::to_string(c) : "", force);
        }
        { int c = 0; for (const Ligne& l : lignes_) c += !neuf(l.r); texte(T_ALLN, std::to_string(c), force); }
        for (int i = 0; i < NTAB; ++i) texte(T_TABN + i, std::to_string(combien(i)), force);
        const std::vector<int> o = liste(onglet_);
        const int pages = std::max(1, ((int)o.size() + NROW - 1) / NROW);
        page_ = std::min(page_, pages - 1);
        int s = NROW;
        for (int i = 0; i < NROW; ++i)
        {
            const int k = page_ * NROW + i;
            std::string c[NCOL];
            if (k < (int)o.size())
            {
                const Ligne& l = lignes_[o[k]];
                c[0] = l.r.dev[0] ? l.r.dev : tr("Non attribué", "Unassigned"); c[1] = commande(l.r); c[2] = std::to_string(l.r.ch);
                c[3] = neuf(l.r) ? (ecoute_ ? tr("à relier…", "to link…") : tr("libre", "free")) : l.r.plugin; c[4] = neuf(l.r) ? "" : vide(l.r) ? tr("Vide", "Empty") : l.r.param; c[5] = modeDe(l.r);
                c[6] = l.aussi ? tr("aussi MPC", "also MPC") : l.commandes > 1 ? std::to_string(l.commandes) + tr(" commandes", " controls") : l.cibles > 1 ? std::to_string(l.cibles) + tr(" cibles", " targets") : "";
                if (l.aussi && l.r.mpc) c[6] = tr("repris", "taken");
                if (l.r.id == sel_) s = i;
            }
            const bool rouge = c[5] == "MPC";                         // learn d'origine de la MPC : le mot est dans l'etiquette rouge
            texte(T_MPC + i, rouge ? c[5] : "", force);
            if (rouge) c[5].clear();
            for (int j = 0; j < NCOL; ++j) texte(T_ROW + i * NCOL + j, c[j], force);
        }
        push(P_SEL, s);
        const Ligne* l = choisie();
        push(P_KIND, !l || s == NROW || neuf(l->r) ? 0 : l->r.mpc ? 2 : 1);
        texte(T_PAGE, std::to_string(page_ + 1) + " / " + std::to_string(pages), force);
        push(P_ALL, tous_);
        push(P_LANG, en_);
        push(P_TAB, onglet_);
        infos(l && s < NROW ? l : nullptr, o.empty(), force);
        fenetre(force);
    }
    // ---- la fenetre d'un doublon : toutes les lignes qui se marchent dessus ----
    enum { FONCTION, COMMANDE, DEUX_COTES };
    static bool memeFonction(const ml_row& a, const ml_row& b) { return mince(a.plugin) == mince(b.plugin) && mince(a.param) == mince(b.param); }
    std::vector<int> groupe() const
    {
        std::vector<int> o;
        const ml_row& r = ref_;
        auto jumeau = [&](const ml_row& x) { return meme(x, r) && !std::strcmp(x.dev, r.dev) && mince(x.param) == mince(r.param); };
        for (int i = 0; i < (int)lignes_.size(); ++i)
        {
            const ml_row& x = lignes_[i].r;
            if (vide(x)) continue;
            const bool la = genreFen_ == FONCTION ? x.mpc == r.mpc && memeFonction(x, r)
                          : genreFen_ == COMMANDE ? x.mpc == r.mpc && meme(x, r) && !std::strcmp(x.dev, r.dev) && (r.mpc || !std::strcmp(x.plugin, r.plugin)) : false;
            if (la || jumeau(x)) o.push_back(i);
        }
        std::stable_sort(o.begin(), o.end(), [&](int a, int b) { const ml_row &x = lignes_[a].r, &y = lignes_[b].r; const int c = std::strcmp(x.dev, y.dev); return c ? c < 0 : x.ch != y.ch ? x.ch < y.ch : x.num < y.num; });
        return o;
    }
    void ouvrir(const Ligne& l)
    {
        ref_ = l.r;
        genreFen_ = l.commandes > 1 ? FONCTION : l.cibles > 1 ? COMMANDE : DEUX_COTES;
        fenetre_ = true; pageFen_ = 0; surFen_ = 0; selFen_ = l.r.id;
    }
    void fenetre(bool force)
    {
        const std::vector<int> o = fenetre_ ? groupe() : std::vector<int>();
        const int pages = std::max(1, ((int)o.size() + NWIN - 1) / NWIN);
        pageFen_ = std::min(pageFen_, pages - 1);
        if (surFen_ && nowMs() > finSur_) surFen_ = 0;
        const std::string qui = commande(ref_) + tr(" canal ", " channel ") + std::to_string(ref_.ch);
        std::string t, i2;
        if (fenetre_)
        {
            t = genreFen_ == FONCTION ? std::string(ref_.plugin) + ", " + ref_.param + tr(" : ", ": ") + std::to_string(o.size()) + (o.size() > 1 ? tr(" commandes", " controls") : tr(" commande", " control"))
              : genreFen_ == COMMANDE ? std::string(ref_.dev[0] ? ref_.dev : "?") + " " + qui + tr(" : ", ": ") + std::to_string(o.size()) + (o.size() > 1 ? tr(" cibles", " targets") : tr(" cible", " target"))
                                      : std::string(ref_.param) + tr(" : relié ici et dans la MPC", ": linked here and in the MPC");
            bool mpc = false;
            for (int k : o) mpc = mpc || lignes_[k].r.mpc;
            i2 = o.size() < 2 ? tr("Il n'y a plus de doublon.", "No duplicate left.") : mpc ? tr("Les lignes MPC se suppriment dans la page MIDI Learn de la MPC.", "MPC rows are deleted in the MPC's own MIDI Learn page.") : tr("Bougez un bouton : sa ligne s'allume.", "Move a control: its row lights up.");
        }
        texte(T_WTITLE, t, force);
        int s = NWIN;
        for (int i = 0; i < NWIN; ++i)
        {
            const int k = pageFen_ * NWIN + i;
            std::string c[NWCOL];
            int b = 0;
            if (k < (int)o.size())
            {
                const ml_row& r = lignes_[o[k]].r;
                c[0] = r.dev[0] ? r.dev : tr("Non attribué", "Unassigned"); c[1] = commande(r); c[2] = std::to_string(r.ch); c[3] = r.plugin; c[4] = r.param; c[5] = modeDe(r);
                b = r.mpc ? 3 : r.id == surFen_ ? 2 : 1;
                if (r.id == selFen_) s = i;
            }
            const bool rouge = c[5] == "MPC";
            texte(T_WMPC + i, rouge ? c[5] : "", force);
            if (rouge) c[5].clear();
            for (int j = 0; j < NWCOL; ++j) texte(T_WROW + i * NWCOL + j, c[j], force);
            push(P_WB + i, b);
        }
        push(P_WSEL, s);
        texte(T_WPAGE, fenetre_ && pages > 1 ? std::to_string(pageFen_ + 1) + " / " + std::to_string(pages) : "", force);
        texte(T_WINFO, i2, force);
        push(P_WIN, fenetre_);
    }
    void suivreFenetre()                             // un bouton bouge pendant que la fenetre est ouverte
    {
        const std::vector<int> o = groupe();
        for (int k = 0; k < (int)o.size(); ++k)
        {
            const ml_row& x = lignes_[o[k]].r;
            if (meme(x, bouge_) && !std::strcmp(x.dev, bouge_.dev)) { selFen_ = x.id; pageFen_ = k / NWIN; return; }
        }
    }
    void infos(const Ligne* l, bool rien, bool force)
    {
        std::string a, b;
        const std::string bouton = std::string(bouge_.dev) + " " + commande(bouge_) + tr(" canal ", " channel ") + std::to_string(bouge_.ch) + (*genreDe(bouge_) ? std::string(" (") + genreDe(bouge_) + ")" : "");
        if (ecoute_ && !geste_la_) { a = tr("Bougez un bouton de votre contrôleur.", "Move a control on your controller."); }
        else if (ecoute_ && !bouge_.id) { a = bouton + tr(" : touchez maintenant un paramètre dans un plugin.", ": now touch a parameter in a plugin."); b = tr("Le dernier touché sera relié.", "The last one touched is linked."); }
        else if (ecoute_)
        {
            a = bouton + tr(" est relié.", " is linked.");
            for (const Ligne& x : lignes_) if (x.r.id == bouge_.id) a = bouton + " > " + x.r.plugin + ", " + x.r.param;
            b = tr("Bougez le bouton suivant.", "Move the next control.");
        }
        else if (!note_.empty() && nowMs() < noteFin_) a = note_;
        else if (l)
        {
            const ml_row& r = l->r;
            const std::string qui = commande(r) + tr(" canal ", " channel ") + std::to_string(r.ch);
            if (neuf(r)) a = std::string(r.dev) + " " + qui + tr(" : libre. Touchez LEARN pour le relier.", ": free. Press LEARN to link it.");
            else if (vide(r)) a = qui + tr(" : ce learn de la MPC n'a plus de cible.", ": this MPC learn has no target left.");
            else if (l->aussi) a = r.mpc ? tr("Déjà repris ici : supprimez-le dans la MPC pour ne pas agir deux fois.", "Already taken here: delete it in the MPC so it does not act twice.") : tr("Ce learn existe aussi dans la MPC : supprimez-le là-bas.", "This learn also exists in the MPC: delete it there.");
            else if (l->commandes > 1)
            {
                a = std::string(r.param) + tr(" répond à : ", " answers to: ");
                bool un = false;
                for (const Ligne& x : lignes_)
                    if (x.r.mpc == r.mpc && mince(x.r.plugin) == mince(r.plugin) && mince(x.r.param) == mince(r.param))
                    { a += (un ? ", " : "") + std::string(x.r.dev[0] ? x.r.dev : "?") + " " + commande(x.r) + " c" + std::to_string(x.r.ch); un = true; }
            }
            else if (l->cibles > 1)
            {
                a = qui + tr(" pilote : ", " drives: ");
                bool un = false;
                for (const Ligne& x : lignes_)
                    if (x.r.mpc == r.mpc && !vide(x.r) && meme(x.r, r) && !std::strcmp(x.r.dev, r.dev) && (r.mpc || !std::strcmp(x.r.plugin, r.plugin)))
                    { a += (un ? ", " : "") + std::string(x.r.param); un = true; }
            }
            else a = qui + tr(" pilote ", " drives ") + r.param + (r.live ? "" : tr(". Plugin pas chargé : réglage gardé.", ". Plugin not loaded: setting kept."));
            const int p = r.mpc ? -1 : api_->value(r.id);
            if (p >= 0 && r.live) a += "  [" + std::to_string(p) + " %]";
            if (!r.mpc && !neuf(r) && *genreDe(r)) a = std::string(1, (char)std::toupper(genreDe(r)[0])) + (genreDe(r) + 1) + " " + a;
            if (!r.mpc && !neuf(r)) a += r.autom ? tr("  Mode auto.", "  Auto mode.") : tr("  Mode choisi à la main.", "  Mode set by hand.");
        }
        else if (rien) a = onglet_ == TOUS ? tr("Aucun learn. Touchez LEARN pour commencer.", "No learn yet. Press LEARN to start.") : tr("Rien à signaler ici.", "Nothing to report here.");
        else { char p[128]; api_->project(p, sizeof p); a = p[0] ? tr("Projet lu : ", "Project read: ") + std::string(p) : tr("Aucun projet enregistré n'a été lu.", "No saved project has been read."); }
        texte(T_INFO1, a, force);
        texte(T_INFO2, b, force);
        push(P_LEARN, ecoute_);
    }
    void dire(const char* s) { note_ = s; noteFin_ = nowMs() + 4000; }
    void agir(int v)
    {
        if (v >= A_DUP && v < A_DUP + NROW)
        {
            const std::vector<int> o = liste(onglet_);
            const int k = page_ * NROW + v - A_DUP;
            if (k < (int)o.size()) { const Ligne& l = lignes_[o[k]]; if (l.commandes > 1 || l.cibles > 1 || l.aussi) { sel_ = l.r.id; ouvrir(l); return; } }
            v = A_ROW + v - A_DUP;                   // pas de doublon ici : comme le reste de la ligne
        }
        if (v == A_CLOSE) { fenetre_ = false; return; }
        if (v == A_WPREV) { pageFen_ = std::max(0, pageFen_ - 1); return; }
        if (v == A_WNEXT) { ++pageFen_; return; }
        if (v >= A_WDEL && v < A_WDEL + NWIN)
        {
            const std::vector<int> o = groupe();
            const int k = pageFen_ * NWIN + v - A_WDEL;
            if (k >= (int)o.size() || lignes_[o[k]].r.mpc) return;
            const uint32_t id = lignes_[o[k]].r.id;
            selFen_ = id;
            if (surFen_ != id) { surFen_ = id; finSur_ = nowMs() + 4000; return; }      // deux touchers pour supprimer
            surFen_ = 0; api_->del(id);
            if (sel_ == id) sel_ = 0;
            return;
        }
        if (v < A_DEV)
        {
            const std::vector<int> o = liste(onglet_);
            const int k = page_ * NROW + v;
            const uint32_t id = k < (int)o.size() ? lignes_[o[k]].r.id : 0;
            sel_ = id == sel_ ? 0 : id;
        }
        else if (v < A_ALL) { const int k = pageDev_ * NDEV + v - A_DEV; if (k < (int)devs_.size()) { tous_ = false; dev_ = devs_[k]; page_ = 0; sel_ = 0; } }
        else if (v == A_ALL) { tous_ = true; page_ = 0; sel_ = 0; }
        else if (v == A_UP) pageDev_ = std::max(0, pageDev_ - 1);
        else if (v == A_DOWN) ++pageDev_;
        else if (v >= A_TAB && v < A_TAB + NTAB) { onglet_ = v - A_TAB; page_ = 0; sel_ = 0; }
        else if (v == A_LEARN) { const bool on = !ecoute_; api_->learn(on); if (on) { lire(); suivre(); } }
        else if (v == A_MODE && sel_) api_->mode(sel_);
        else if (v == A_DEL && sel_) { api_->del(sel_); sel_ = 0; }
        else if (v == A_TAKE && sel_)
        {
            const Ligne* l = choisie();
            if (l && vide(l->r)) dire(tr("Learn vide : rien à reprendre.", "Empty learn: nothing to take."));
            else if (l && !l->r.dev[0]) dire(tr("Bougez d'abord cette commande, pour savoir quel contrôleur l'envoie.", "Move this control first, to find out which controller sends it."));
            else if (l && l->aussi) dire(tr("Ce learn est déjà repris.", "This learn is already taken."));
            else if (api_->take(sel_)) dire(tr("Impossible : plugin d'Akai, volume ou mute, ou plugin pas chargé.", "Not possible: Akai plugin, volume or mute, or plugin not loaded."));
        }
        else if (v == A_PREV) { page_ = std::max(0, page_ - 1); sel_ = 0; }
        else if (v == A_NEXT) { ++page_; sel_ = 0; }
        else if (v == A_RELOAD) { api_->reload(); dire(tr("Lecture du dernier projet enregistré…", "Reading the last saved project…")); }
        else if (v == A_REARM) { api_->rearm(); }
        else if (v == A_LANG) { en_ = api_->lang(!en_) != 0; note_.clear(); }
    }
    void brancher(const struct ml_api* a) { api_ = a; vu_ = a->last(); ml_row m; suivi_ = a->moved(&m); }
    void tour(int g, bool force, long long t)                                // un passage : g, le toucher (NACT : aucun)
    {
        const int r = api_->rev();
        if (r != rev_ || force)
        {
            rev_ = r;
            en_ = api_->lang(-1) != 0;
            lire();
            const int s = geste_la_ ? geste_la_ : suivi_;
            if (s != suivi_) { suivi_ = s; suivre(); if (fenetre_) suivreFenetre(); }
            else if (sel_ == kNeuf && !choisie()) sel_ = 0;
            const uint32_t l = api_->last();
            if (l != vu_) { vu_ = l; aller(l); }
        }
        if (g < NACT) { agir(g); lire(); dessine_ = -2; }
        if (g < NACT || force || rev_ != dessine_) { dessiner(force); dessine_ = rev_; bas_ = t + 100; }
        else if (t >= bas_)                                                  // le bas de l'ecran suit le learn en cours
        {
            bas_ = t + 100;
            const std::vector<int> o = liste(onglet_);
            infos(choisie(), o.empty(), false);
            if (surFen_ && t > finSur_) fenetre(false);
        }
    }

    const struct ml_api* api_ = nullptr;
    std::vector<Ligne> lignes_;
    std::vector<std::string> devs_;
    std::string dev_, note_;
    long long noteFin_ = 0;
    bool tous_ = true, ecoute_ = false;
    ml_row bouge_{};
    int geste_la_ = 0;
    ml_row ref_{};
    bool fenetre_ = false;
    int genreFen_ = 0, pageFen_ = 0;
    uint32_t selFen_ = 0, surFen_ = 0;
    long long finSur_ = 0;
    int onglet_ = TOUS, page_ = 0, pageDev_ = 0;
    uint32_t sel_ = 0;
    std::vector<ml_row> brut_;
    int rev_ = -1, dessine_ = -2, suivi_ = 0;
    uint32_t vu_ = 0;
    long long bas_ = 0;
};
} // namespace ml
