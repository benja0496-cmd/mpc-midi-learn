// affiche.c (ecran, toucher, molette) <-> page.cpp (ce qui est dessine)
#ifndef AFFICHE_H
#define AFFICHE_H
#include <stdint.h>
#define PW 1280
#define PH 800
#define BANDEAU_W 480
#define BANDEAU_H 40
#ifdef __cplusplus
extern "C" {
#endif
void affiche_debut(void);                                   // depuis learn.c, au demarrage
void learn_journal(const char *texte);                      // learn.c
int learn_sans_raccourci(void);
int affiche_remap(void);                                    // 1 : MPC Remap Control est charge, son raccourci ouvre la page
int page_ouvrir(void);                                      // 0 : prete
int page_tour(uint32_t *px);                                // 1 : px a change
int page_toucher(int bas, int avant, int x, int y);         // 1 : fermer
void page_roue(int pas);
void page_fermer(void);
void learn_web(int on);                                     // learn.c : allume ou eteint la page web, et le retient
int learn_ecoute(void);                                     // learn.c : 1 si LEARN est actif
int page_bandeau(uint32_t *px, int tout);                   // dessine le bandeau LEARN dans le coin de px ; 1 : il a change
#ifdef __cplusplus
}
#endif
#endif
