#ifndef PROJET_C_STORAGE_H
#define PROJET_C_STORAGE_H

#include "park.h"

/* Text file "key=value" (parking.cfg): blocks, prices, counts ... (Chapitre 7: fprintf/fgets) */
bool storage_save_config(const char *path, const ParkConfig *cfg);
bool storage_load_config(const char *path, ParkConfig *cfg);   /* starts from defaults; false if no file */

/* Binary file (history.dat): one fixed-size SessionRec per finished stay (fwrite/fread) */
bool storage_append_history(const char *path, const SessionRec *rec);
int storage_load_history(const char *path, ParkingManager *pm);   /* returns number of records */
bool storage_save_subscriptions(const char *path, const ParkingManager *pm);
int storage_load_subscriptions(const char *path, ParkingManager *pm); /* count, 0 if absent, -1 on error */

#endif
