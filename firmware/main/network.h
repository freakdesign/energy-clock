// SPDX-License-Identifier: Apache-2.0
// Copyright 2026 Jason (Freakdesign)

#pragma once
#include <stdbool.h>
#include "cJSON.h"
void panel_network_start(void);
bool panel_network_provision(cJSON *config);
bool panel_network_connected(void);
void panel_network_send(const char *json);
void panel_ingest(const char *line, bool network);
