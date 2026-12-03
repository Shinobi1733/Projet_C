#ifndef PROJET_C_WEB_H
#define PROJET_C_WEB_H

#include <gio/gio.h>
#include "park.h"

#define WEB_DEFAULT_PORT 8880

/* Customer-facing web app (Web_server.md): a tiny HTTP server living in the host application.
 * It runs on the GLib main loop (same thread as the GUI, so no locking) and only listens on
 * 127.0.0.1. `get_pm` returns the CURRENT parking (the GUI can rebuild it). */
typedef ParkingManager *(*WebGetPm)(void *user_data);

/* lan = false: 127.0.0.1 only; lan = true: all interfaces (phones on the same Wi-Fi). */
gboolean web_start(guint16 port, gboolean lan, WebGetPm get_pm, void *user_data, GError **error);
/* Address of this computer on the local network (g_free), or NULL when offline. */
char *web_lan_address(void);
void web_stop(void);

#endif
