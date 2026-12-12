/*
 * certs.c - TLS trust anchors (embedded roots + optional PEM bundle)
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "certs.h"
#include "util.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "certs_data.h"

static br_x509_trust_anchor *g_anchors = NULL;
static size_t g_count = 0;
static size_t g_cap = 0;
static size_t g_embedded = 0;   /* first g_embedded entries point at static data */

static int push_anchor(const br_x509_trust_anchor *ta)
{
    br_x509_trust_anchor *p;
    size_t cap;

    if (g_count == g_cap) {
        cap = g_cap ? g_cap * 2 : 16;
        p = (br_x509_trust_anchor *)realloc(g_anchors, cap * sizeof(*p));
        if (p == NULL) {
            return -1;
        }
        g_anchors = p;
        g_cap = cap;
    }
    g_anchors[g_count++] = *ta;
    return 0;
}

static unsigned char *dup_bytes(const unsigned char *src, size_t len)
{
    unsigned char *p;

    p = (unsigned char *)malloc(len ? len : 1);
    if (p != NULL && len > 0) {
        memcpy(p, src, len);
    }
    return p;
}

/* ------------------------------------------------------------------ */
/* PEM bundle loading                                                  */
/* ------------------------------------------------------------------ */

static void sb_sink(void *ctx, const void *data, size_t len)
{
    strbuf_append((strbuf_t *)ctx, (const char *)data, len);
}

/* Decode one DER certificate into a trust anchor; returns 0 if added. */
static int add_der_cert(const unsigned char *der, size_t len)
{
    br_x509_decoder_context dc;
    strbuf_t dn;
    const br_x509_pkey *pk;
    br_x509_trust_anchor ta;

    strbuf_init(&dn);
    br_x509_decoder_init(&dc, sb_sink, &dn);
    br_x509_decoder_push(&dc, der, len);
    pk = br_x509_decoder_get_pkey(&dc);
    if (pk == NULL || dn.oom || dn.len == 0) {
        strbuf_free(&dn);
        return -1;
    }

    memset(&ta, 0, sizeof(ta));
    ta.dn.len = dn.len;                     /* DN is binary DER: keep length */
    ta.dn.data = (unsigned char *)strbuf_detach(&dn);
    ta.flags = br_x509_decoder_isCA(&dc) ? BR_X509_TA_CA : 0;
    ta.pkey.key_type = pk->key_type;

    if (pk->key_type == BR_KEYTYPE_RSA) {
        ta.pkey.key.rsa.n = dup_bytes(pk->key.rsa.n, pk->key.rsa.nlen);
        ta.pkey.key.rsa.nlen = pk->key.rsa.nlen;
        ta.pkey.key.rsa.e = dup_bytes(pk->key.rsa.e, pk->key.rsa.elen);
        ta.pkey.key.rsa.elen = pk->key.rsa.elen;
        if (ta.pkey.key.rsa.n == NULL || ta.pkey.key.rsa.e == NULL) {
            free(ta.pkey.key.rsa.n);
            free(ta.pkey.key.rsa.e);
            free(ta.dn.data);
            return -1;
        }
    } else if (pk->key_type == BR_KEYTYPE_EC) {
        ta.pkey.key.ec.curve = pk->key.ec.curve;
        ta.pkey.key.ec.q = dup_bytes(pk->key.ec.q, pk->key.ec.qlen);
        ta.pkey.key.ec.qlen = pk->key.ec.qlen;
        if (ta.pkey.key.ec.q == NULL) {
            free(ta.dn.data);
            return -1;
        }
    } else {
        free(ta.dn.data);
        return -1;
    }
    if (push_anchor(&ta) != 0) {
        if (ta.pkey.key_type == BR_KEYTYPE_RSA) {
            free(ta.pkey.key.rsa.n);
            free(ta.pkey.key.rsa.e);
        } else {
            free(ta.pkey.key.ec.q);
        }
        free(ta.dn.data);
        return -1;
    }
    return 0;
}

static int load_pem_file(const char *path, char *err, size_t err_size)
{
    FILE *fp;
    br_pem_decoder_context pc;
    strbuf_t der;
    unsigned char buf[4096];
    size_t n;
    size_t off;
    size_t used;
    int in_cert;
    int added;
    int ev;

    fp = fopen(path, "rb");
    if (fp == NULL) {
        snprintf(err, err_size, "cannot open CA file %s", path);
        return -1;
    }

    br_pem_decoder_init(&pc);
    strbuf_init(&der);
    in_cert = 0;
    added = 0;

    while ((n = fread(buf, 1, sizeof(buf), fp)) > 0) {
        off = 0;
        while (off < n) {
            used = br_pem_decoder_push(&pc, buf + off, n - off);
            off += used;
            ev = br_pem_decoder_event(&pc);
            if (ev == BR_PEM_BEGIN_OBJ) {
                in_cert = strcmp(br_pem_decoder_name(&pc), "CERTIFICATE") == 0
                       || strcmp(br_pem_decoder_name(&pc), "X509 CERTIFICATE") == 0;
                strbuf_free(&der);
                br_pem_decoder_setdest(&pc, in_cert ? sb_sink : NULL,
                                       in_cert ? &der : NULL);
            } else if (ev == BR_PEM_END_OBJ) {
                if (in_cert && !der.oom && der.len > 0) {
                    if (add_der_cert((const unsigned char *)der.data, der.len) == 0) {
                        added++;
                    }
                }
                in_cert = 0;
                strbuf_free(&der);
            } else if (ev == BR_PEM_ERROR) {
                break;
            }
            if (used == 0 && ev == 0) {
                break;
            }
        }
    }
    fclose(fp);
    strbuf_free(&der);

    if (added == 0) {
        snprintf(err, err_size, "no usable certificates in CA file %s", path);
        return -1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Public API                                                          */
/* ------------------------------------------------------------------ */

int certs_init(const char *ca_file, char *err, size_t err_size)
{
    size_t i;
    br_x509_trust_anchor ta;
    const certs_embedded_t *e;

    certs_cleanup();

    for (i = 0; i < CERTS_EMBEDDED_COUNT; i++) {
        e = &CERTS_EMBEDDED[i];
        memset(&ta, 0, sizeof(ta));
        ta.dn.data = (unsigned char *)e->dn;
        ta.dn.len = e->dn_len;
        ta.flags = BR_X509_TA_CA;
        if (e->is_ec) {
            ta.pkey.key_type = BR_KEYTYPE_EC;
            ta.pkey.key.ec.curve = e->curve;
            ta.pkey.key.ec.q = (unsigned char *)e->q;
            ta.pkey.key.ec.qlen = e->q_len;
        } else {
            ta.pkey.key_type = BR_KEYTYPE_RSA;
            ta.pkey.key.rsa.n = (unsigned char *)e->n;
            ta.pkey.key.rsa.nlen = e->n_len;
            ta.pkey.key.rsa.e = (unsigned char *)e->e;
            ta.pkey.key.rsa.elen = e->e_len;
        }
        if (push_anchor(&ta) != 0) {
            snprintf(err, err_size, "out of memory");
            return -1;
        }
    }
    g_embedded = g_count;

    if (ca_file != NULL && ca_file[0] != '\0') {
        return load_pem_file(ca_file, err, err_size);
    }
    return 0;
}

const br_x509_trust_anchor *certs_get_trust_anchors(void)
{
    return g_anchors;
}

size_t certs_get_trust_anchor_count(void)
{
    return g_count;
}

void certs_cleanup(void)
{
    size_t i;
    br_x509_trust_anchor *ta;

    for (i = g_embedded; i < g_count; i++) {
        ta = &g_anchors[i];
        free(ta->dn.data);
        if (ta->pkey.key_type == BR_KEYTYPE_RSA) {
            free(ta->pkey.key.rsa.n);
            free(ta->pkey.key.rsa.e);
        } else {
            free(ta->pkey.key.ec.q);
        }
    }
    free(g_anchors);
    g_anchors = NULL;
    g_count = 0;
    g_cap = 0;
    g_embedded = 0;
}
