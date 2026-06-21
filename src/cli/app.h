#ifndef PHILATA_APP_H
#define PHILATA_APP_H

#include <glib.h>

#include "philata/config.h"
#include "philata/gemini_server.h"
#include "philata/http_server.h"

G_BEGIN_DECLS

typedef struct {
  PhilataConfig *config;
  PhilataHttpServer *http_server;
  PhilataGeminiServer *gemini_server;
} PhilataApp;

PhilataApp *philata_app_new(PhilataConfig *config, GError **error);
void philata_app_free(PhilataApp *app);

G_END_DECLS

#endif
