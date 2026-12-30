// La page du launcher : la meme logique que le plugin (ecran.hpp), dessinee ici a partir de page.dat (fait par paquet.py).
#include "affiche.h"
#include "web.h"
#include "../plugin/src/ecran.hpp"
#include <cstdlib>
#include <cmath>

extern "C" const unsigned char page_dat[], page_dat_fin[];
__asm__(".section .rodata\n.balign 8\n.global page_dat\n.hidden page_dat\npage_dat:\n.incbin \"" PAGE_DAT "\"\n.global page_dat_fin\n.hidden page_dat_fin\npage_dat_fin:\n.byte 0\n.previous\n");

namespace {
using namespace ml;
enum { IMAGE = 0, TEXTE = 1, TOUCHE = 2, BANDEAU = 3 };
struct Cond { uint8_t p, lo, hi, n; };
struct Elem { int16_t x, y, w, h; uint8_t sorte, nc, aligne, police; Cond c[4]; uint32_t couleur; int32_t a, b; };   // a : image, texte ou action ; b : parametre de la bande, ou -1
struct Image { int32_t w, h, lignes; };                      // lignes : table des positions des lignes, dans le paquet
struct Glyphe { uint32_t code; int16_t x, y, w, h; int32_t avance, pix; };
struct Police { int32_t n, debut; };
struct Tete { char magie[4]; int32_t ne, ni, np, elems, images, polices; };

class Page : public Ecran
{
public:
    Page()
    {
        t_ = reinterpret_cast<const Tete*>(page_dat);
        e_ = reinterpret_cast<const Elem*>(page_dat + t_->elems);
        brancher(ml_api());
        val_[P_ALL] = 1; val_[P_LANG] = 1; val_[P_SEL] = NROW; val_[P_WSEL] = NWIN;
    }
    void ouvrir() { push(P_REMAP, affiche_remap()); force_ = true; appui_ = -1; geste_ = NACT; sale_ = true; }
    bool tour1(uint32_t* px)
    {
        const long long t = nowMs();
        const int e = api_->state();
        push(P_STATUT, e == ML_ACTIF ? ACTIF : e == ML_SECURITE ? COUPE : SANS_MIDI);
        const int g = geste_; geste_ = NACT;
        tour(g, force_, t);
        force_ = false;
        if (t >= web_)                                                                       // etat de la page web, deux fois par seconde
        {
            web_ = t + 500;
            char ad[40]; const int w = web_etat(ad, sizeof ad);
            push(P_WEB, w != 0);
            texte(T_WEB, !w ? tr("éteinte", "off") : w < 0 ? tr("port occupé", "port in use") : *ad ? ad : tr("pas de réseau", "no network"), false);
        }
        if (!sale_ || t < prochain_) return false;
        sale_ = false; prochain_ = t + 40;
        dessine(px);
        return true;
    }
    bool toucher(bool bas, bool avant, int x, int y)
    {
        if (bas && !avant) { x0_ = x; y0_ = y; appui_ = sous(x, y); sale_ = true; return false; }
        if (bas || !avant) return false;
        const int e = appui_; appui_ = -1; sale_ = true;
        const int dy = y - y0_;
        if (std::abs(dy) > 70 && std::abs(dy) > 2 * std::abs(x - x0_))                       // glisser : page suivante ou precedente
        {
            if (val_[P_WIN]) geste_ = dy < 0 ? A_WNEXT : A_WPREV;
            else if (x0_ < 240) geste_ = dy < 0 ? A_DOWN : A_UP;
            else geste_ = dy < 0 ? A_NEXT : A_PREV;
            return false;
        }
        if (e < 0 || sous(x, y) != e) return false;
        if (e_[e].a == FERMER) return true;
        if (e_[e].a == WEB) { learn_web(!val_[P_WEB]); web_ = 0; }
        if (e_[e].a < NACT) geste_ = e_[e].a;
        return false;
    }
    void roue(int pas)                                                                      // la molette deplace la selection
    {
        if (val_[P_WIN]) { geste_ = pas > 0 ? A_WNEXT : A_WPREV; return; }
        int n = 0; while (n < NROW && !textes_[T_ROW + n * NCOL + 1].empty()) ++n;
        const int s = val_[P_SEL];
        if (!n) return;
        if (s >= NROW) geste_ = A_ROW + (pas > 0 ? 0 : n - 1);
        else if (s + pas >= n && pas > 0) { if (s == n - 1) geste_ = A_NEXT; else geste_ = A_ROW + n - 1; }
        else if (s + pas < 0) { if (!s) geste_ = A_PREV; else geste_ = A_ROW; }
        else geste_ = A_ROW + s + pas;
    }
    bool bandeau(uint32_t* px, bool tout)                                                   // LEARN actif, page fermee
    {
        ml_row m{}; en_ = api_->lang(-1) != 0;
        std::string t = tr("Bougez une commande", "Move a control");
        if (api_->moved(&m))
        {
            const int r = api_->rev();
            if (m.id != bid_ || r != brev_)
            {
                bid_ = m.id; brev_ = r; bnom_.clear();
                if (m.id) { brut_.resize(2048); const int n = api_->rows(brut_.data(), 2048); for (int i = 0; i < n; ++i) if (brut_[i].id == m.id) { bnom_ = brut_[i].param; break; } }
            }
            t = commande(m) + (bnom_.empty() ? std::string(tr("  :  touchez un paramètre", ":  touch a parameter")) : "  »  " + bnom_);
        }
        if (!tout && t == bandeau_) return false;
        bandeau_ = t;
        const uint32_t jaune = 0xffc928, fond = 0x101214;
        for (int y = 0; y < BANDEAU_H; ++y) for (int x = 0; x < BANDEAU_W; ++x)
            px[y * PW + x] = x < 104 || y < 2 || x >= BANDEAU_W - 2 || y >= BANDEAU_H - 2 ? jaune : fond;
        int k = 0;
        for (int i = 0; i < t_->ne; ++i) if (e_[i].sorte == BANDEAU) ecrire(px, e_[i], k++ ? t : "LEARN");
        return true;
    }

private:
    std::string bandeau_, bnom_;
    uint32_t bid_ = 0;
    int brev_ = -1;
    enum { FERMER = 100, WEB = 101 };
    void push(int i, int v) override { if (val_[i] != v) { val_[i] = v; sale_ = true; } }
    void texte(int i, const std::string& s, bool) override { if (textes_[i] != s) { textes_[i] = s; sale_ = true; } }
    bool visible(const Elem& e) const
    {
        for (int i = 0; i < e.nc; ++i) if (val_[e.c[i].p] < e.c[i].lo || val_[e.c[i].p] > e.c[i].hi) return false;
        return true;
    }
    int sous(int x, int y) const
    {
        for (int i = t_->ne - 1; i >= 0; --i)
        {
            const Elem& e = e_[i];
            if (e.sorte == TOUCHE && x >= e.x && y >= e.y && x < e.x + e.w && y < e.y + e.h && visible(e)) return i;
        }
        return -1;
    }
    static uint32_t meler(uint32_t fond, uint32_t c, unsigned a)
    {
        if (a >= 255) return c & 0xffffff;
        const uint32_t rb = ((fond & 0xff00ff) * (255 - a) + (c & 0xff00ff) * a + 0x800080), g = ((fond & 0xff00) * (255 - a) + (c & 0xff00) * a + 0x8000);
        return ((rb + ((rb >> 8) & 0xff00ff)) >> 8 & 0xff00ff) | ((g + ((g >> 8) & 0xff00)) >> 8 & 0xff00);
    }
    void image(uint32_t* px, const Elem& e) const
    {
        const Image& im = reinterpret_cast<const Image*>(page_dat + t_->images)[e.a];
        const int32_t* l = reinterpret_cast<const int32_t*>(page_dat + im.lignes);
        const int y0 = e.b >= 0 ? val_[e.b] * e.h : 0;
        for (int y = 0; y < e.h && y0 + y < im.h; ++y)
        {
            if (e.y + y < 0 || e.y + y >= PH) continue;
            const unsigned char* s = page_dat + l[y0 + y];
            uint32_t* d = px + (e.y + y) * PW + e.x;
            for (int x = 0; x < im.w; s += 6)
            {
                const int n = s[0] | s[1] << 8;
                const uint32_t c = (uint32_t)s[2] << 16 | (uint32_t)s[3] << 8 | s[4];
                if (s[5] == 255) for (int k = 0; k < n; ++k) d[x + k] = c;
                else if (s[5]) for (int k = 0; k < n; ++k) d[x + k] = meler(d[x + k], c, s[5]);
                x += n;
            }
        }
    }
    const Glyphe* glyphe(const Police& p, uint32_t c) const
    {
        const Glyphe* g = reinterpret_cast<const Glyphe*>(page_dat + p.debut);
        int a = 0, b = p.n - 1;
        while (a <= b) { const int m = (a + b) / 2; if (g[m].code == c) return g + m; if (g[m].code < c) a = m + 1; else b = m - 1; }
        return c == '?' ? g : glyphe(p, '?');
    }
    void ecrire(uint32_t* px, const Elem& e, const std::string& s) const
    {
        if (s.empty()) return;
        const Police& p = reinterpret_cast<const Police*>(page_dat + t_->polices)[e.police];
        const Glyphe* v[160]; int n = 0; long larg = 0; const Glyphe* pts = glyphe(p, 0x2026);
        for (size_t i = 0; i < s.size() && n < 150;)
        {
            const unsigned char c = (unsigned char)s[i];
            const int k = c < 0x80 ? 1 : c < 0xe0 ? 2 : c < 0xf0 ? 3 : 4;
            uint32_t u = k == 1 ? c : c & (0xff >> (k + 1));
            for (int j = 1; j < k && i + j < s.size(); ++j) u = u << 6 | ((unsigned char)s[i + j] & 63);
            i += k;
            v[n] = glyphe(p, u); larg += v[n++]->avance;
        }
        const long max = (long)e.w * 64;
        if (larg > max) { while (n && larg + pts->avance > max) larg -= v[--n]->avance; v[n++] = pts; larg += pts->avance; }
        long X = (long)e.x * 64; if (e.aligne == 1) X += max - larg; else if (e.aligne == 2) X += (max - larg) / 2;
        const int Y = e.y + e.h / 2;
        for (int i = 0; i < n; ++i)
        {
            const Glyphe& g = *v[i]; const int gx = (int)((X + 32) >> 6) + g.x, gy = Y + g.y;
            const unsigned char* a = page_dat + g.pix;
            for (int y = 0; y < g.h; ++y)
                for (int x = 0; x < g.w; ++x)
                {
                    const unsigned q = a[y * g.w + x];
                    if (q && gx + x >= 0 && gx + x < PW && gy + y >= 0 && gy + y < PH) { uint32_t& d = px[(gy + y) * PW + gx + x]; d = meler(d, e.couleur, q); }
                }
            X += g.avance;
        }
    }
    void dessine(uint32_t* px) const
    {
        for (int i = 0; i < t_->ne; ++i)
        {
            const Elem& e = e_[i];
            if (e.sorte >= TOUCHE || !visible(e)) continue;
            if (e.sorte == IMAGE) image(px, e); else ecrire(px, e, textes_[e.a]);
        }
        if (appui_ >= 0 && e_[appui_].a != NACT)
        {
            const Elem& e = e_[appui_];
            for (int y = std::max<int>(0, e.y); y < std::min<int>(PH, e.y + e.h); ++y) for (int x = std::max<int>(0, e.x); x < std::min<int>(PW, e.x + e.w); ++x) px[y * PW + x] = meler(px[y * PW + x], 0xffffff, 46);
        }
    }
    const Tete* t_; const Elem* e_;
    int val_[P_TEXT] = {}, geste_ = NACT, appui_ = -1, x0_ = 0, y0_ = 0;
    std::string textes_[NTEXT];
    bool sale_ = true, force_ = true;
    long long prochain_ = 0, web_ = 0;
};
Page* g_page = nullptr;
template <class F> int proteger(F f) { try { return f(); } catch (...) { return -1; } }
} // namespace

extern "C" {
int page_ouvrir(void) { return proteger([] { if (!g_page) g_page = new Page(); g_page->ouvrir(); return 0; }); }
int page_tour(uint32_t* px) { return proteger([&] { return g_page->tour1(px) ? 1 : 0; }) > 0; }
int page_toucher(int bas, int avant, int x, int y) { return proteger([&] { return g_page->toucher(bas, avant, x, y) ? 1 : 0; }) != 0; }
void page_roue(int pas) { proteger([&] { g_page->roue(pas); return 0; }); }
void page_fermer(void) {}
int page_bandeau(uint32_t* px, int tout) { return proteger([&] { if (!g_page) g_page = new Page(); return g_page->bandeau(px, tout != 0) ? 1 : 0; }) > 0; }
}
