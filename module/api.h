/* Ce que le module offre au plugin (meme programme : la MPC). */
#ifndef ML_API_H
#define ML_API_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define ML_VERSION 4
#define ML_TEXTE "0.10.1"
enum { ML_NOTE = 1, ML_CC = 2, ML_BEND = 3 };
enum { ML_DIRECT, ML_INVERSE, ML_BASCULE, ML_RELATIF, ML_NMODES };
enum { MK_INCONNU, MK_BOUTON, MK_POT, MK_ENC2, MK_ENCS, MK_ENC64, MK_N };   /* encodeurs : 1/127, 1/65, 65/63 */
enum { ML_ACTIF = 1, ML_SECURITE = 2, ML_SANS_MIDI = 3 };
struct ml_row {
    uint32_t id;
    uint8_t mpc;                    /* 1 : learn de la MPC (lu dans le projet), 0 : le notre */
    uint8_t type, ch, num, mode;    /* ch : 1 a 16 */
    uint8_t autom, genre;           /* mode choisi tout seul ; type de commande reconnu */
    uint8_t live;                   /* le plugin est charge */
    char dev[48];                   /* "" : controleur inconnu */
    char plugin[48], param[48];     /* param "" : learn vide */
};
struct ml_dev { char name[48]; uint8_t online; };
struct ml_api {
    int version;
    int (*state)(void);
    int (*rev)(void);                                   /* change a chaque modification */
    int (*rows)(struct ml_row *out, int max);
    int (*devs)(struct ml_dev *out, int max);
    void (*learn)(int on);
    int (*learning)(void);
    int (*moved)(struct ml_row *out);                   /* la derniere commande bougee ; id : le learn fait avec elle, ou 0. Rend un numero qui change a chaque geste, 0 : aucune */
    int (*value)(uint32_t id);                          /* derniere valeur envoyee par ce learn, en % ; -1 : aucune */
    uint32_t (*last)(void);                             /* le dernier learn cree */
    void (*del)(uint32_t id);
    void (*mode)(uint32_t id);
    int (*take)(uint32_t id);                           /* reprend un learn de la MPC : 0 fait, -1 impossible */
    void (*reload)(void);
    void (*project)(char *text, int n);
    void (*rearm)(void);
    int (*lang)(int l);                                 /* langue de l'ecran : 0 francais, 1 anglais ; -1 : lire seulement */
};
const struct ml_api *ml_api(void);
#ifdef __cplusplus
}
#endif
#endif
