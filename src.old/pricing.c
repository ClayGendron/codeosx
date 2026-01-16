/*
 * CodeOSX - Claude CLI for Mac OS X
 * pricing.c - Model pricing and cost calculation
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#include "pricing.h"
#include <string.h>

/* Pricing per million tokens (as of Nov 2024) */
typedef struct {
    double input;
    double output;
    double cache_write;
    double cache_read;
} model_pricing_t;

static const model_pricing_t pricing_tiers[] = {
    /* HAIKU */  { 1.00,  5.00, 1.25, 0.10 },
    /* SONNET */ { 3.00, 15.00, 3.75, 0.30 },
    /* OPUS */   { 5.00, 25.00, 6.25, 0.50 }
};

static const char *tier_names[] = {
    "haiku",
    "sonnet",
    "opus"
};

int pricing_get_model_tier(const char *model)
{
    if (model == NULL) {
        return PRICING_TIER_UNKNOWN;
    }

    if (strstr(model, "haiku") != NULL) {
        return PRICING_TIER_HAIKU;
    }
    if (strstr(model, "sonnet") != NULL) {
        return PRICING_TIER_SONNET;
    }
    if (strstr(model, "opus") != NULL) {
        return PRICING_TIER_OPUS;
    }

    return PRICING_TIER_UNKNOWN;
}

double pricing_calculate_cost(const usage_stats_t *usage, int tier)
{
    const model_pricing_t *p;
    double cost;

    if (tier < 0 || tier > PRICING_TIER_OPUS || usage == NULL) {
        return -1.0;
    }

    p = &pricing_tiers[tier];

    cost = (usage->input_tokens * p->input / 1000000.0)
         + (usage->output_tokens * p->output / 1000000.0)
         + (usage->cache_creation_input_tokens * p->cache_write / 1000000.0)
         + (usage->cache_read_input_tokens * p->cache_read / 1000000.0);

    return cost;
}

const char *pricing_tier_name(int tier)
{
    if (tier >= 0 && tier <= PRICING_TIER_OPUS) {
        return tier_names[tier];
    }
    return "unknown";
}
