// web.c : la page web pour le PC. Eteinte au depart ; on l'allume dans la page du launcher.
#ifndef WEB_H
#define WEB_H
#ifdef __cplusplus
extern "C" {
#endif
#define WEB_PORT 8377
void web_regler(int on);              // allume ou eteint
int web_etat(char *adresse, int n);   // 0 : eteinte, 1 : allumee (adresse a taper), -1 : impossible (port pris)
#ifdef __cplusplus
}
#endif
#endif
