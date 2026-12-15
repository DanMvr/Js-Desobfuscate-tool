#include "internal.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

void append_utf8(Buf *out, uint32_t cp) {
    unsigned char b[4];
    if (cp > 0x10FFFF || (cp >= 0xD800 && cp <= 0xDFFF)) {
        buf_puts(out, "\\uFFFD");
        return;
    }
    if (cp < 0x80) {
        buf_putc(out, (int)cp);
        return;
    }
    if (cp < 0x800) {
        b[0] = (unsigned char)(0xC0 | (cp >> 6));
        b[1] = (unsigned char)(0x80 | (cp & 0x3F));
        buf_append(out, (char *)b, 2);
        return;
    }
    if (cp < 0x10000) {
        b[0] = (unsigned char)(0xE0 | (cp >> 12));
        b[1] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
        b[2] = (unsigned char)(0x80 | (cp & 0x3F));
        buf_append(out, (char *)b, 3);
        return;
    }
    b[0] = (unsigned char)(0xF0 | (cp >> 18));
    b[1] = (unsigned char)(0x80 | ((cp >> 12) & 0x3F));
    b[2] = (unsigned char)(0x80 | ((cp >> 6) & 0x3F));
    b[3] = (unsigned char)(0x80 | (cp & 0x3F));
    buf_append(out, (char *)b, 4);
}

static int hex_nibble(int c) {
    if (c >= '0' && c <= '9') {
        return c - '0';
    }
    if (c >= 'a' && c <= 'f') {
        return c - 'a' + 10;
    }
    if (c >= 'A' && c <= 'F') {
        return c - 'A' + 10;
    }
    return -1;
}

static size_t utf8_one(const unsigned char *s, size_t n, uint32_t *cp) {
    unsigned char c;
    if (n == 0) {
        return 0;
    }
    c = s[0];
    if (c < 0x80) {
        *cp = c;
        return 1;
    }
    if ((c & 0xE0) == 0xC0 && n >= 2 && (s[1] & 0xC0) == 0x80) {
        uint32_t v = ((uint32_t)(c & 0x1F) << 6) | (s[1] & 0x3F);
        if (v < 0x80) {
            return 0;
        }
        *cp = v;
        return 2;
    }
    if ((c & 0xF0) == 0xE0 && n >= 3 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
        uint32_t v = ((uint32_t)(c & 0x0F) << 12) | ((uint32_t)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
        if (v < 0x800 || (v >= 0xD800 && v <= 0xDFFF)) {
            return 0;
        }
        *cp = v;
        return 3;
    }
    if ((c & 0xF8) == 0xF0 && n >= 4 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
        uint32_t v = ((uint32_t)(c & 0x07) << 18) | ((uint32_t)(s[1] & 0x3F) << 12) |
                     ((uint32_t)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
        if (v < 0x10000 || v > 0x10FFFF) {
            return 0;
        }
        *cp = v;
        return 4;
    }
    return 0;
}

int utf8_decode(const unsigned char *in, size_t n, uint32_t **cps, size_t *cn) {
    size_t i = 0, count = 0, cap = 0;
    uint32_t *out = NULL;
    while (i < n) {
        uint32_t cp;
        size_t k = utf8_one(in + i, n - i, &cp);
        if (k == 0) {
            free(out);
            return 0;
        }
        if (count + 1 > cap) {
            size_t nc = cap ? cap * 2 : 16;
            uint32_t *p = realloc(out, nc * sizeof(uint32_t));
            if (!p) {
                free(out);
                perror("realloc");
                exit(1);
            }
            out = p;
            cap = nc;
        }
        out[count++] = cp;
        i += k;
    }
    *cps = out;
    *cn = count;
    return 1;
}

void utf8_encode(const uint32_t *cps, size_t cn, Buf *out) {
    size_t i;
    for (i = 0; i < cn; i++) {
        append_utf8(out, cps[i]);
    }
}

void emit_js_string(Buf *out, const char *bytes, size_t len) {
    size_t i = 0;
    buf_putc(out, '"');
    while (i < len) {
        unsigned char c = (unsigned char)bytes[i];
        uint32_t cp;
        size_t k;
        if (c < 0x80) {
            if (c == '"' || c == '\\') {
                buf_putc(out, '\\');
                buf_putc(out, (int)c);
            } else if (c == '\n') {
                buf_puts(out, "\\n");
            } else if (c == '\r') {
                buf_puts(out, "\\r");
            } else if (c == '\t') {
                buf_puts(out, "\\t");
            } else if (c == '\b') {
                buf_puts(out, "\\b");
            } else if (c == '\f') {
                buf_puts(out, "\\f");
            } else if (c == '\v') {
                buf_puts(out, "\\v");
            } else if (c < 0x20 || c == 0x7F) {
                char tmp[8];
                snprintf(tmp, sizeof tmp, "\\u%04x", c);
                buf_puts(out, tmp);
            } else {
                buf_putc(out, (int)c);
            }
            i++;
            continue;
        }
        k = utf8_one((const unsigned char *)bytes + i, len - i, &cp);
        if (k == 0 || cp == 0x2028 || cp == 0x2029) {
            char tmp[8];
            snprintf(tmp, sizeof tmp, "\\u%04x", c);
            buf_puts(out, tmp);
            i++;
            continue;
        }
        buf_append(out, bytes + i, k);
        i += k;
    }
    buf_putc(out, '"');
}

static int32_t to_int32_i64(int64_t x) {
    uint32_t u = (uint32_t)x;
    return (int32_t)u;
}

static int custom_b64_val(int c) {
    if (c >= 'a' && c <= 'z') {
        return c - 'a';
    }
    if (c >= 'A' && c <= 'Z') {
        return c - 'A' + 26;
    }
    if (c >= '0' && c <= '9') {
        return c - '0' + 52;
    }
    if (c == '+') {
        return 62;
    }
    if (c == '/') {
        return 63;
    }
    if (c == '=') {
        return 64;
    }
    return -1;
}

int custom_b64_decode(const char *in, size_t n, Buf *out) {
    size_t idx = 0;
    int bc = 0;
    int64_t bs = 0;
    Buf raw;
    char *pct;
    size_t i, pct_len;
    int ok;
    uint32_t *cps = NULL;
    size_t cn = 0;

    buf_init(&raw);
    while (idx < n) {
        int buffer = custom_b64_val((unsigned char)in[idx++]);
        int bc_mod;
        int32_t shift, bs32, byte;
        if (buffer < 0) {
            continue;
        }
        if (buffer == 64) {
            continue;
        }
        bc_mod = bc % 4;
        bs = bc_mod ? (bs * 64 + buffer) : buffer;
        bc++;
        if (!bc_mod) {
            continue;
        }
        shift = to_int32_i64((int64_t)(-2 * bc)) & 6;
        bs32 = to_int32_i64(bs);
        byte = 255 & (bs32 >> (shift & 31));
        buf_putc(&raw, byte & 0xFF);
    }

    pct_len = raw.len * 3;
    pct = malloc(pct_len + 1);
    if (!pct) {
        buf_free(&raw);
        perror("malloc");
        exit(1);
    }
    pct_len = 0;
    for (i = 0; i < raw.len; i++) {
        unsigned char c = (unsigned char)raw.data[i];
        pct[pct_len++] = '%';
        pct[pct_len++] = "0123456789abcdef"[c >> 4];
        pct[pct_len++] = "0123456789abcdef"[c & 0xF];
    }
    pct[pct_len] = '\0';
    ok = percent_decode(pct, pct_len, out, 0);
    free(pct);
    buf_free(&raw);
    if (!ok) {
        return 0;
    }
    if (!utf8_decode((const unsigned char *)out->data, out->len, &cps, &cn)) {
        buf_clear(out);
        return 0;
    }
    free(cps);
    return 1;
}

static int std_b64_val(int c) {
    if (c >= 'A' && c <= 'Z') {
        return c - 'A';
    }
    if (c >= 'a' && c <= 'z') {
        return c - 'a' + 26;
    }
    if (c >= '0' && c <= '9') {
        return c - '0' + 52;
    }
    if (c == '+') {
        return 62;
    }
    if (c == '/') {
        return 63;
    }
    return -1;
}

int std_b64_decode(const char *in, size_t n, Buf *out) {
    int val[4];
    int nv = 0;
    int pad = 0;
    size_t i;
    int saw = 0;
    buf_clear(out);
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)in[i];
        int v;
        if (is_ws(c)) {
            continue;
        }
        if (c == '=') {
            pad++;
            val[nv++] = 0;
        } else {
            if (pad) {
                buf_clear(out);
                return 0;
            }
            v = std_b64_val(c);
            if (v < 0) {
                buf_clear(out);
                return 0;
            }
            val[nv++] = v;
            saw++;
        }
        if (nv == 4) {
            buf_putc(out, (char)((val[0] << 2) | (val[1] >> 4)));
            if (pad < 2) {
                buf_putc(out, (char)(((val[1] & 0xF) << 4) | (val[2] >> 2)));
            }
            if (pad < 1) {
                buf_putc(out, (char)(((val[2] & 0x3) << 6) | val[3]));
            }
            nv = 0;
            pad = 0;
        }
    }
    if (nv != 0 || saw == 0) {
        buf_clear(out);
        return 0;
    }
    return 1;
}

int rc4_apply(const uint32_t *data, size_t dn, const uint32_t *key, size_t kn, Buf *out) {
    unsigned char sbox[256];
    int i, j, y;
    unsigned char tmp;
    if (kn == 0) {
        return 0;
    }
    for (i = 0; i < 256; i++) {
        sbox[i] = (unsigned char)i;
    }
    j = 0;
    for (i = 0; i < 256; i++) {
        j = (j + sbox[i] + (int)(key[i % (int)kn] & 0xFF)) & 255;
        tmp = sbox[i];
        sbox[i] = sbox[j];
        sbox[j] = tmp;
    }
    i = 0;
    j = 0;
    buf_clear(out);
    for (y = 0; y < (int)dn; y++) {
        unsigned char ks;
        uint32_t ch = data[y];
        uint32_t mixed;
        i = (i + 1) & 255;
        j = (j + sbox[i]) & 255;
        tmp = sbox[i];
        sbox[i] = sbox[j];
        sbox[j] = tmp;
        ks = sbox[(sbox[i] + sbox[j]) & 255];
        mixed = (ch ^ ks) & 0xFFFF;
        append_utf8(out, mixed);
    }
    return 1;
}

int percent_decode(const char *in, size_t n, Buf *out, int decode_uri_set) {
    static const char *keep = ";/?:@&=+$,#";
    Buf raw;
    size_t i;
    uint32_t *cps = NULL;
    size_t cn = 0;
    buf_init(&raw);
    (void)decode_uri_set;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '%' && i + 2 < n) {
            int h = hex_nibble((unsigned char)in[i + 1]);
            int l = hex_nibble((unsigned char)in[i + 2]);
            unsigned char byte;
            if (h < 0 || l < 0) {
                buf_free(&raw);
                return 0;
            }
            byte = (unsigned char)((h << 4) | l);
            if (decode_uri_set && byte < 128 && strchr(keep, (char)byte)) {
                buf_append(&raw, in + i, 3);
                i += 2;
                continue;
            }
            buf_putc(&raw, (char)byte);
            i += 2;
            continue;
        }
        buf_putc(&raw, (char)c);
    }
    if (!utf8_decode((const unsigned char *)raw.data, raw.len, &cps, &cn)) {
        buf_free(&raw);
        return 0;
    }
    free(cps);
    buf_clear(out);
    buf_append(out, raw.data, raw.len);
    buf_free(&raw);
    return 1;
}

int unescape_js(const char *in, size_t n, Buf *out) {
    size_t i;
    buf_clear(out);
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)in[i];
        if (c == '%' && i + 5 < n && (in[i + 1] == 'u' || in[i + 1] == 'U')) {
            int h1 = hex_nibble((unsigned char)in[i + 2]);
            int h2 = hex_nibble((unsigned char)in[i + 3]);
            int h3 = hex_nibble((unsigned char)in[i + 4]);
            int h4 = hex_nibble((unsigned char)in[i + 5]);
            if (h1 < 0 || h2 < 0 || h3 < 0 || h4 < 0) {
                return 0;
            }
            append_utf8(out, (uint32_t)((h1 << 12) | (h2 << 8) | (h3 << 4) | h4));
            i += 5;
            continue;
        }
        if (c == '%' && i + 2 < n) {
            int h = hex_nibble((unsigned char)in[i + 1]);
            int l = hex_nibble((unsigned char)in[i + 2]);
            if (h < 0 || l < 0) {
                return 0;
            }
            append_utf8(out, (uint32_t)((h << 4) | l));
            i += 2;
            continue;
        }
        buf_putc(out, (char)c);
    }
    return 1;
}

long text_score(const char *s, size_t n) {
    size_t i, bad = 0, letters = 0, special = 0;
    if (!s) {
        return -1000000;
    }
    if (n == 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c < 32 && c != '\n' && c != '\t' && c != '\r') || c == 127) {
            bad++;
        } else {
            if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
                letters++;
            }
            if (strchr(" (){}[].,;:=/<>'\"\n+-_*?!", c)) {
                special++;
            }
        }
    }
    if (bad * 8 > n) {
        return -1000 - (long)bad;
    }
    return (long)n + (long)letters + (long)special * 8;
}
