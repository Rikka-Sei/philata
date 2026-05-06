#ifndef PHILATELIST_APP_H
#define PHILATELIST_APP_H

#include <glib.h>

#include "philatelist/config.h"
#include "philatelist/gemini_server.h"
#include "philatelist/http_server.h"

G_BEGIN_DECLS

typedef struct {
  PhilatelistConfig *config;
  PhilatelistHttpServer *http_server;
  PhilatelistGeminiServer *gemini_server;
} PhilatelistApp;

PhilatelistApp *philatelist_app_new(PhilatelistConfig *config, GError **error);
void philatelist_app_free(PhilatelistApp *app);

G_END_DECLS

#endif
