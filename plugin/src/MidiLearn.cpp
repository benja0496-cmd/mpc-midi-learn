// MIDI Learn : l'ecran. Tout le travail est fait par le module (module/learn.c), charge dans la MPC ; ce plugin l'affiche
// et lui transmet les touchers. Aucun son, et rien n'est enregistre dans le projet.
#include "mpc_plugin.h"
#include "../../module/api.h"
#include "ecran.hpp"
#include "poser.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstring>
#include <dlfcn.h>
#include <mutex>
#include <strings.h>
#include <string>
#include <thread>

using namespace ml;

class MidiLearn : public mpc::Plugin, private ml::Ecran
{
public:
    MidiLearn() : mpc::Plugin(makeInfo())
    {
        auto choix = [](const char* p, int n) { std::vector<std::string> v; for (int i = 0; i < n; ++i) v.push_back(p + std::to_string(i + 1)); return v; };
        add(mpc::choiceParam("statut", "Statut", {"Module absent", "Actif", "Redémarrer", "Addin Restore absent", "Coupé", "Sans MIDI", "Autre machine"}, 0));
        std::vector<std::string> a = choix("Action ", NACT); a.push_back("-");
        add(mpc::choiceParam("action", "Action", a, NACT));
        add(mpc::boolParam("tous", "Tous", true));
        add(mpc::choiceParam("onglet", "Onglet", choix("Onglet ", NTAB), 0));
        add(mpc::boolParam("learn", "Learn", false));
        std::vector<std::string> l = choix("Ligne ", NROW); l.push_back("-");
        add(mpc::choiceParam("ligne", "Ligne", l, NROW));
        add(mpc::choiceParam("genre", "Genre", {"Rien", "Plugin", "MPC"}, 0));
        for (int i = 0; i < NDEV; ++i) { ids_[i] = "image" + std::to_string(i + 1); add(mpc::choiceParam(ids_[i].c_str(), ids_[i].c_str(), choix("Image ", NIMG), NIMG - 1)); }
        add(mpc::boolParam("fenetre", "Fenêtre", false));
        std::vector<std::string> f = choix("Doublon ", NWIN); f.push_back("-");
        add(mpc::choiceParam("doublon", "Doublon", f, NWIN));
        for (int i = 0; i < NWIN; ++i) { idw_[i] = "bouton" + std::to_string(i + 1); add(mpc::choiceParam(idw_[i].c_str(), idw_[i].c_str(), {"Rien", "Supprimer", "Confirmer", "MPC"}, 0)); }
        add(mpc::boolParam("langue", "Langue", true));
        add(mpc::boolParam("remap", "Remap", false));
        add(mpc::boolParam("web", "Web", false));              // seulement pour la page du launcher
        for (int i = 0; i < NTEXT; ++i) { idt_[i] = "texte" + std::to_string(i + 1); add(mpc::intParam(idt_[i].c_str(), idt_[i].c_str(), 0, 1000, 0)); }
        geste_.store(NACT);
        muet_.store(nowMs() + 1000);
        pret_.store(true);
        fil_ = std::thread([this] { run(); });
    }
    ~MidiLearn() override
    {
        stop_.store(true);
        if (fil_.joinable()) fil_.join();
        // Le learn reste actif si on quitte l'ecran, mais pas si on retire le plugin.
        if (api_) api_->learn(0);
    }
    void prepare(double, int) override { taire(); }
    void reset() override { taire(); }
    void process(mpc::ProcessContext&) override {}                        // silence
    void parameterChanged(int i, float) override
    {
        if (i != P_ACTION || !pret_.load(std::memory_order_relaxed) || pousse()) return;
        const int v = getInt(P_ACTION);
        if (v < NACT && nowMs() >= muet_.load()) geste_.store(v);
    }
    bool formatValue(int i, float, std::string& out) override
    {
        if (i < P_TEXT || i >= kNum) return false;
        std::lock_guard<std::mutex> g(mt_);
        out = texte_[i - P_TEXT].empty() ? " " : texte_[i - P_TEXT];
        return true;
    }
    void saveExtraState(std::vector<uint8_t>& out) override { out.push_back(1); }
    void loadExtraState(const uint8_t*, size_t) override { taire(); }

private:
    static mpc::PluginInfo makeInfo()
    {
        mpc::PluginInfo info;
        info.name = "MIDI Learn";
        info.vendor = "ABRACADABJA";
        info.uniqueId = MPC_FOURCC('M', 'L', 'a', 'b');
        info.version = 1000;
        info.isInstrument = true;
        info.numInputs = 0;
        info.numOutputs = 2;
        return info;
    }
    static bool& pousse() { static thread_local bool p = false; return p; }
    void add(mpc::Param p) { p.automatable = false; addParam(p); }
    void taire() { muet_.store(nowMs() + 400); geste_.store(NACT); }
    void push(int i, int v) override
    {
        if (getInt(i) == v) return;
        pousse() = true;
        set(i, (float)v);
        notifyHostParameterChanged(i);
        pousse() = false;
        redessiner_ = true;
    }
    void texte(int i, const std::string& s, bool force) override
    {
        {
            std::lock_guard<std::mutex> g(mt_);
            if (texte_[i] == s && !force) return;
            texte_[i] = s;
        }
        push(P_TEXT + i, getInt(P_TEXT + i) >= 1000 ? 1 : getInt(P_TEXT + i) + 1);
    }

    void run()
    {
        long long cherche = 0, dessin = 0, quand = 0;
        int dernier = NACT;
        bool force = true;
        poser::faire();
        while (!stop_.load())
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(25));
            const long long t = nowMs();
            if (!api_ && t >= cherche)
            {
                cherche = t + 1000;
                using F = const struct ml_api* (*)();
                if (F f = reinterpret_cast<F>(dlsym(RTLD_DEFAULT, "ml_api"))) { const struct ml_api* a = f(); if (a && a->version == ML_VERSION) brancher(a); }
            }
            if (t < muet_.load()) { push(P_ACTION, NACT); force = true; continue; }
            if (!api_) { push(P_LANG, poser::anglais()); push(P_STATUT, poser::etat()); push(P_ACTION, NACT); vider(force); force = false; rafraichir(t, dessin); continue; }
            const int e = api_->state();
            push(P_STATUT, e == ML_ACTIF ? ACTIF : e == ML_SECURITE ? COUPE : SANS_MIDI);
            int g = geste_.exchange(NACT);
            if (g < NACT)
            {
                push(P_ACTION, NACT);
                if (g == dernier && t - quand < 250) g = NACT;         // un toucher peut arriver deux fois
                else { dernier = g; quand = t; }
            }
            else if (getInt(P_ACTION) != NACT) push(P_ACTION, NACT);
            tour(g, force, t);
            force = false;
            rafraichir(t, dessin);
        }
    }
    void vider(bool force) { for (int i = 0; i < NTEXT; ++i) texte(i, "", force); }
    void rafraichir(long long t, long long& dessin)
    {
        if (redessiner_ && t - dessin >= 120) { redessiner_ = false; dessin = t; requestDisplayUpdate(); }
    }

    std::string ids_[NDEV], idw_[NWIN], idt_[NTEXT], texte_[NTEXT];
    std::mutex mt_;
    std::atomic<int> geste_{NACT};
    std::atomic<long long> muet_{0};
    std::atomic<bool> pret_{false}, stop_{false};
    std::thread fil_;
    bool redessiner_ = false;
};

// Le SDK coupe les textes a 31 lettres ; la MPC en lit 99.
namespace {
VstIntPtr (*g_sdk)(AEffect*, VstInt32, VstInt32, VstIntPtr, void*, float) = nullptr;
VstIntPtr repondre(AEffect* e, VstInt32 op, VstInt32 i, VstIntPtr v, void* p, float o)
{
    if (op == effGetParamDisplay && p && i >= P_TEXT && i < kNum && e && e->object)
    {
        std::string t;
        if (static_cast<MidiLearn*>(reinterpret_cast<mpc::Plugin*>(e->object))->formatValue(i, 0.f, t))
        {
            size_t k = std::min<size_t>(t.size(), 96);
            while (k && k < t.size() && (t[k] & 0xC0) == 0x80) --k;
            std::memcpy(p, t.data(), k);
            static_cast<char*>(p)[k] = 0;
            return 0;
        }
    }
    return g_sdk(e, op, i, v, p, o);
}
} // namespace
extern "C" MPC_EXPORT AEffect* VSTPluginMain(audioMasterCallback host)
{
    if (host != nullptr && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr;
    AEffect* e = mpc::detail::createEffect(new MidiLearn(), host);
    if (e) { g_sdk = e->dispatcher; e->dispatcher = repondre; }
    return e;
}
