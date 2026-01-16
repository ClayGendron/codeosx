/*
 * CodeOSX - Claude CLI for Mac OS X
 * pricing.h - Model pricing and cost calculation
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef COSX_PRICING_H
#define COSX_PRICING_H

#include "agent.h"

/* Model tier indices */
#define PRICING_TIER_UNKNOWN -1
#define PRICING_TIER_HAIKU    0
#define PRICING_TIER_SONNET   1
#define PRICING_TIER_OPUS     2

/*
 * Get the pricing tier for a model name.
 * Matches by substring: "haiku", "sonnet", "opus"
 * Returns PRICING_TIER_UNKNOWN (-1) if no match.
 */
int pricing_get_model_tier(const char *model);

/*
 * Calculate cost in USD from usage stats and model tier.
 * Returns -1.0 if tier is PRICING_TIER_UNKNOWN.
 */
double pricing_calculate_cost(const usage_stats_t *usage, int tier);

/*
 * Get tier name string for display.
 */
const char *pricing_tier_name(int tier);

#endif /* COSX_PRICING_H */
