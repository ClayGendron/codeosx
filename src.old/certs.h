/*
 * CodeOSX - Claude CLI for Mac OS X
 * certs.h - TLS certificate trust anchors
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef CODEOSX_CERTS_H
#define CODEOSX_CERTS_H

#include "config.h"
#include "bearssl/bearssl.h"

/*
 * Initialize certificate trust anchors.
 * Returns COSX_OK on success, error code on failure.
 */
int certs_init(void);

/*
 * Get the trust anchor array.
 */
const br_x509_trust_anchor *certs_get_trust_anchors(void);

/*
 * Get the number of trust anchors.
 */
size_t certs_get_trust_anchor_count(void);

#endif /* CODEOSX_CERTS_H */
