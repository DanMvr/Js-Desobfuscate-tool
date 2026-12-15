#include "internal.h"

#include <ctype.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const char *bytes_of(const Buf *b) {
    return b->data ? b->data : "";
}

static int hex_nib(int c) {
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

static int contains_at(const char *s, size_t n, const char *lit) {
    size_t m = strlen(lit);
    size_t i;
    if (m == 0 || m > n) {
        return 0;
    }
    for (i = 0; i + m <= n; i++) {
        if (memcmp(s + i, lit, m) == 0) {
            return 1;
        }
    }
    return 0;
}

static long richness(const char *s, size_t n) {
    size_t i;
    size_t controls = 0;
    long score = 0;
    if (!s) {
        return -1000000;
    }
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c == '\n' || c == '\t' || c == '\r') {
            score += 2;
        } else if (c < 32 || c == 127) {
            controls++;
            score -= 40;
        } else if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            score += 3;
        } else if (c >= '0' && c <= '9') {
            score += 1;
        } else if (c == ' ') {
            score += 2;
        } else if (c == '(' || c == ')' || c == ';' || c == '{' || c == '}' || c == '=') {
            score += 6;
        } else if (c < 128) {
            score += 1;
        } else {
            score -= 2;
        }
    }
    if (n && controls * 4 > n) {
        return -100000 - (long)controls;
    }
    if (contains_at(s, n, "function")) {
        score += 80;
    }
    if (contains_at(s, n, "return")) {
        score += 30;
    }
    if (contains_at(s, n, "const ") || contains_at(s, n, "var ") || contains_at(s, n, "let ")) {
        score += 20;
    }
    return score;
}

static int all_printable_ascii(const char *s, size_t n) {
    size_t i;
    if (n == 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c < 32 || c > 126) {
            if (c != '\n' && c != '\t' && c != '\r') {
                return 0;
            }
        }
    }
    return 1;
}

static int has_char(const char *s, size_t n, char c) {
    size_t i;
    for (i = 0; i < n; i++) {
        if (s[i] == c) {
            return 1;
        }
    }
    return 0;
}

static int looks_like_text(const char *s, size_t n) {
    size_t i;
    size_t letters = 0;
    if (!all_printable_ascii(s, n)) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z')) {
            letters++;
        }
    }
    if (letters == 0) {
        return 0;
    }
    return has_char(s, n, '(') || has_char(s, n, ';') || has_char(s, n, '{') || has_char(s, n, ' ') ||
           has_char(s, n, '=') || has_char(s, n, '.') || letters * 2 >= n;
}

typedef struct {
    TkKind kind;
    size_t start;
    size_t end;
    char punct[6];
} Tx;

static int punct_is(const Tx *t, const char *p) {
    return t->kind == TK_PUNCT && strcmp(t->punct, p) == 0;
}

static int ident_is(const char *s, const Tx *t, const char *name) {
    size_t n = strlen(name);
    return t->kind == TK_IDENT && t->end > t->start && t->end - t->start == n && memcmp(s + t->start, name, n) == 0;
}

static int tokenize(const char *s, size_t n, Tx **out, size_t *nout) {
    size_t i = 0;
    int prev = 0;
    Tx *a = NULL;
    size_t c = 0;
    size_t cap = 0;
    *out = NULL;
    *nout = 0;
    while (i < n) {
        Tok tok;
        int next = 0;
        Tx *slot;
        while (i < n && is_ws((unsigned char)s[i])) {
            i++;
        }
        if (i >= n) {
            break;
        }
        if (!lex_token(s, n, i, prev, &tok, &next) || tok.end <= i) {
            break;
        }
        prev = next;
        i = tok.end;
        if (tok.kind == TK_COMMENT || tok.kind == TK_EOF) {
            continue;
        }
        if (c + 1 > cap) {
            size_t nc = cap ? cap * 2 : 64;
            Tx *p = realloc(a, nc * sizeof(Tx));
            if (!p) {
                free(a);
                perror("realloc");
                exit(1);
            }
            a = p;
            cap = nc;
        }
        slot = &a[c++];
        slot->kind = tok.kind;
        slot->start = tok.start;
        slot->end = tok.end;
        memcpy(slot->punct, tok.punct, sizeof slot->punct);
    }
    *out = a;
    *nout = c;
    return 1;
}

static size_t match_fwd(const Tx *t, size_t n, size_t open_i) {
    char op;
    char cl;
    int depth = 0;
    size_t i;
    if (open_i >= n || t[open_i].kind != TK_PUNCT || t[open_i].punct[1] != '\0') {
        return n;
    }
    op = t[open_i].punct[0];
    cl = op == '(' ? ')' : op == '[' ? ']' : op == '{' ? '}' : 0;
    if (!cl) {
        return n;
    }
    for (i = open_i; i < n; i++) {
        if (t[i].kind == TK_PUNCT && t[i].punct[1] == '\0') {
            if (t[i].punct[0] == op) {
                depth++;
            } else if (t[i].punct[0] == cl) {
                depth--;
                if (depth == 0) {
                    return i;
                }
            }
        }
    }
    return n;
}

static int string_value(const char *s, size_t n, const Tx *t, Buf *decoded, int *impure) {
    size_t end = 0;
    if (t->kind != TK_STR) {
        return 0;
    }
    return parse_string_lit(s, n, t->start, decoded, impure, &end);
}

static int same_span(const char *s, size_t a, size_t b, const char *text, size_t len) {
    return b >= a && b - a == len && (len == 0 || memcmp(s + a, text, len) == 0);
}

static void push_edit(Edit **edits, size_t *n, size_t *cap, const char *s, size_t start, size_t end, const char *text,
                      size_t text_len) {
    if (start > end) {
        return;
    }
    if (same_span(s, start, end, text, text_len)) {
        return;
    }
    edit_add(edits, n, cap, start, end, text, text_len);
}

static int finish_edits(Buf *src, Edit *edits, size_t n, Recipe *r, const char *note) {
    if (n == 0) {
        free(edits);
        return 0;
    }
    if (r && note) {
        recipe_add(r, note);
    }
    edits_apply(src, edits, n);
    edits_free(edits, n);
    return 1;
}

static int32_t to_int32(double n) {
    double t;
    if (!isfinite(n) || n == 0) {
        return 0;
    }
    t = trunc(n);
    t = fmod(t, 4294967296.0);
    if (t < 0) {
        t += 4294967296.0;
    }
    if (t >= 2147483648.0) {
        return (int32_t)(t - 4294967296.0);
    }
    return (int32_t)t;
}

static uint16_t to_uint16(double n) {
    double t;
    if (!isfinite(n) || n == 0) {
        return 0;
    }
    t = trunc(n);
    if (t < 0) {
        t = -t;
        t = fmod(t, 65536.0);
        if (t != 0) {
            t = 65536.0 - t;
        }
    } else {
        t = fmod(t, 65536.0);
    }
    return (uint16_t)t;
}

typedef struct Eval {
    const char *s;
    size_t n;
    size_t i;
    int depth;
    int saw_parseint;
    int (*lookup)(void *ctx, double index, const char *key, size_t keylen, int has_key, Buf *out);
    void *ctx;
} Eval;

static void ev_skip(Eval *e) {
    while (e->i < e->n && is_ws((unsigned char)e->s[e->i])) {
        e->i++;
    }
}

static int ev_expr(Eval *e, double *out);

static int parse_lookup_call(Eval *e, Buf *out) {
    double index;
    int has_key = 0;
    Buf key;
    size_t ks;
    buf_init(&key);
    while (e->i < e->n && is_ident_cont((unsigned char)e->s[e->i])) {
        e->i++;
    }
    ev_skip(e);
    if (e->i >= e->n || e->s[e->i] != '(') {
        buf_free(&key);
        return 0;
    }
    e->i++;
    if (!ev_expr(e, &index)) {
        buf_free(&key);
        return 0;
    }
    ev_skip(e);
    if (e->i < e->n && e->s[e->i] == ',') {
        int imp = 0;
        size_t end = 0;
        e->i++;
        ev_skip(e);
        if (e->i >= e->n || (e->s[e->i] != '"' && e->s[e->i] != '\'' && e->s[e->i] != '`')) {
            buf_free(&key);
            return 0;
        }
        if (!parse_string_lit(e->s, e->n, e->i, &key, &imp, &end) || (imp & STR_TEMPLATE)) {
            buf_free(&key);
            return 0;
        }
        e->i = end;
        has_key = 1;
        ev_skip(e);
    }
    if (e->i >= e->n || e->s[e->i] != ')') {
        buf_free(&key);
        return 0;
    }
    e->i++;
    ks = key.len;
    if (!e->lookup || !e->lookup(e->ctx, index, key.data, ks, has_key, out)) {
        buf_free(&key);
        return 0;
    }
    buf_free(&key);
    return 1;
}

static int js_parse_int_buf(const char *s, size_t n, int radix, double *out) {
    size_t i = 0;
    int sign = 1;
    int digits = 0;
    long long v = 0;
    if (!s) {
        s = "";
        n = 0;
    }
    while (i < n && is_ws((unsigned char)s[i])) {
        i++;
    }
    if (i < n && (s[i] == '+' || s[i] == '-')) {
        if (s[i] == '-') {
            sign = -1;
        }
        i++;
    }
    if (radix == 0) {
        if (i + 1 < n && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
            radix = 16;
            i += 2;
        } else {
            radix = 10;
        }
    }
    if (radix < 2 || radix > 36) {
        return 0;
    }
    for (; i < n; i++) {
        int d = hex_nib((unsigned char)s[i]);
        if (d < 0 || d >= radix) {
            if (s[i] >= 'A' && s[i] <= 'Z') {
                d = s[i] - 'A' + 10;
            } else if (s[i] >= 'a' && s[i] <= 'z') {
                d = s[i] - 'a' + 10;
            } else {
                break;
            }
            if (d >= radix) {
                break;
            }
        }
        v = v * radix + d;
        digits++;
        if (digits > 15) {
            break;
        }
    }
    if (!digits) {
        return 0;
    }
    *out = (double)(sign < 0 ? -v : v);
    return 1;
}

static int ev_parseint(Eval *e, double *out) {
    Buf str;
    int radix = 0;
    int ok;
    buf_init(&str);
    e->saw_parseint = 1;
    if (e->i >= e->n || e->s[e->i] != '(') {
        buf_free(&str);
        return 0;
    }
    e->i++;
    ev_skip(e);
    if (e->i < e->n && (e->s[e->i] == '"' || e->s[e->i] == '\'' || e->s[e->i] == '`')) {
        int imp = 0;
        size_t end = 0;
        if (!parse_string_lit(e->s, e->n, e->i, &str, &imp, &end)) {
            buf_free(&str);
            return 0;
        }
        e->i = end;
    } else if (e->i < e->n && is_ident_start((unsigned char)e->s[e->i])) {
        size_t name = e->i;
        size_t ns;
        while (e->i < e->n && is_ident_cont((unsigned char)e->s[e->i])) {
            e->i++;
        }
        ns = e->i;
        ev_skip(e);
        if (ns - name == 8 && memcmp(e->s + name, "parseInt", 8) == 0) {
            buf_free(&str);
            return 0;
        }
        e->i = name;
        if (!parse_lookup_call(e, &str)) {
            buf_free(&str);
            return 0;
        }
    } else {
        buf_free(&str);
        return 0;
    }
    ev_skip(e);
    if (e->i < e->n && e->s[e->i] == ',') {
        double rv;
        e->i++;
        if (!ev_expr(e, &rv) || !isfinite(rv)) {
            buf_free(&str);
            return 0;
        }
        radix = (int)trunc(rv);
    }
    ev_skip(e);
    if (e->i >= e->n || e->s[e->i] != ')') {
        buf_free(&str);
        return 0;
    }
    e->i++;
    ok = js_parse_int_buf(str.data, str.len, radix, out);
    buf_free(&str);
    return ok;
}

static int ev_primary(Eval *e, double *out) {
    ev_skip(e);
    if (e->i >= e->n) {
        return 0;
    }
    if (e->s[e->i] == '(') {
        e->i++;
        if (++e->depth > 64 || !ev_expr(e, out)) {
            return 0;
        }
        e->depth--;
        ev_skip(e);
        if (e->i >= e->n || e->s[e->i] != ')') {
            return 0;
        }
        e->i++;
        return 1;
    }
    if (is_ident_start((unsigned char)e->s[e->i])) {
        size_t st = e->i;
        while (e->i < e->n && is_ident_cont((unsigned char)e->s[e->i])) {
            e->i++;
        }
        ev_skip(e);
        if (e->i - st == 8 && memcmp(e->s + st, "parseInt", 8) == 0 && e->i < e->n && e->s[e->i] == '(') {
            return ev_parseint(e, out);
        }
        return 0;
    }
    {
        size_t end = 0;
        double v;
        if (e->s[e->i] != '.' && !isdigit((unsigned char)e->s[e->i])) {
            return 0;
        }
        if (!parse_number(e->s + e->i, e->n - e->i, 0, &v, &end)) {
            return 0;
        }
        e->i += end;
        *out = v;
        return 1;
    }
}

static int ev_unary(Eval *e, double *out) {
    char op;
    ev_skip(e);
    if (e->i >= e->n) {
        return 0;
    }
    op = e->s[e->i];
    if (op == '+' || op == '-' || op == '~') {
        if (op != '~' && e->i + 1 < e->n && e->s[e->i + 1] == op) {
            return 0;
        }
        e->i++;
        if (++e->depth > 64 || !ev_unary(e, out)) {
            return 0;
        }
        e->depth--;
        if (op == '-') {
            *out = -*out;
        } else if (op == '+') {
            *out = *out;
        } else {
            *out = (double)(int32_t)(~to_int32(*out));
        }
        return 1;
    }
    return ev_primary(e, out);
}

static int ev_mul(Eval *e, double *out) {
    if (!ev_unary(e, out)) {
        return 0;
    }
    for (;;) {
        char op;
        double rhs;
        ev_skip(e);
        if (e->i >= e->n) {
            return 1;
        }
        op = e->s[e->i];
        if (op != '*' && op != '/' && op != '%') {
            return 1;
        }
        if (op == '*' && e->i + 1 < e->n && e->s[e->i + 1] == '*') {
            return 1;
        }
        e->i++;
        if (!ev_unary(e, &rhs)) {
            return 0;
        }
        if (op == '*') {
            *out *= rhs;
        } else if (rhs == 0) {
            return 0;
        } else if (op == '/') {
            *out /= rhs;
        } else {
            *out = fmod(*out, rhs);
        }
    }
}

static int ev_add(Eval *e, double *out) {
    if (!ev_mul(e, out)) {
        return 0;
    }
    for (;;) {
        char op;
        double rhs;
        ev_skip(e);
        if (e->i >= e->n) {
            return 1;
        }
        op = e->s[e->i];
        if (e->i + 1 < e->n && (e->s[e->i + 1] == '=' || e->s[e->i + 1] == op)) {
            return 1;
        }
        if (op != '+' && op != '-') {
            return 1;
        }
        e->i++;
        if (!ev_mul(e, &rhs)) {
            return 0;
        }
        if (op == '+') {
            *out += rhs;
        } else {
            *out -= rhs;
        }
    }
}

static int ev_shift(Eval *e, double *out) {
    if (!ev_add(e, out)) {
        return 0;
    }
    for (;;) {
        int sh;
        double rhs;
        unsigned width;
        ev_skip(e);
        if (e->i + 1 >= e->n || (e->s[e->i] != '<' && e->s[e->i] != '>')) {
            return 1;
        }
        if (e->s[e->i] == '<' && e->s[e->i + 1] == '<') {
            sh = 0;
            e->i += 2;
        } else if (e->s[e->i] == '>' && e->s[e->i + 1] == '>') {
            if (e->i + 2 < e->n && e->s[e->i + 2] == '>') {
                sh = 2;
                e->i += 3;
            } else {
                sh = 1;
                e->i += 2;
            }
        } else {
            return 1;
        }
        if (e->i < e->n && e->s[e->i] == '=') {
            return 0;
        }
        if (!ev_add(e, &rhs)) {
            return 0;
        }
        width = (unsigned)to_int32(rhs) & 31u;
        if (sh == 0) {
            *out = (double)(int32_t)((uint32_t)to_int32(*out) << width);
        } else if (sh == 1) {
            *out = (double)(to_int32(*out) >> width);
        } else {
            *out = (double)((uint32_t)to_int32(*out) >> width);
        }
    }
}

static int ev_and(Eval *e, double *out) {
    if (!ev_shift(e, out)) {
        return 0;
    }
    for (;;) {
        double rhs;
        ev_skip(e);
        if (e->i >= e->n || e->s[e->i] != '&' || (e->i + 1 < e->n && e->s[e->i + 1] == '&')) {
            return 1;
        }
        e->i++;
        if (!ev_shift(e, &rhs)) {
            return 0;
        }
        *out = (double)(int32_t)(to_int32(*out) & to_int32(rhs));
    }
}

static int ev_xor(Eval *e, double *out) {
    if (!ev_and(e, out)) {
        return 0;
    }
    for (;;) {
        double rhs;
        ev_skip(e);
        if (e->i >= e->n || e->s[e->i] != '^') {
            return 1;
        }
        e->i++;
        if (!ev_and(e, &rhs)) {
            return 0;
        }
        *out = (double)(int32_t)(to_int32(*out) ^ to_int32(rhs));
    }
}

static int ev_expr(Eval *e, double *out) {
    if (!ev_xor(e, out)) {
        return 0;
    }
    for (;;) {
        double rhs;
        ev_skip(e);
        if (e->i >= e->n || e->s[e->i] != '|' || (e->i + 1 < e->n && e->s[e->i + 1] == '|')) {
            return 1;
        }
        e->i++;
        if (!ev_xor(e, &rhs)) {
            return 0;
        }
        *out = (double)(int32_t)(to_int32(*out) | to_int32(rhs));
    }
}

static int eval_span(const char *s, size_t n, int (*lookup)(void *, double, const char *, size_t, int, Buf *), void *ctx,
                     double *out) {
    Eval e;
    memset(&e, 0, sizeof e);
    e.s = s;
    e.n = n;
    e.lookup = lookup;
    e.ctx = ctx;
    if (!ev_expr(&e, out)) {
        return 0;
    }
    ev_skip(&e);
    return e.i == n;
}

static int eval_prefix(const char *s, size_t n, size_t *i, int (*lookup)(void *, double, const char *, size_t, int, Buf *),
                       void *ctx, double *out, int *saw) {
    Eval e;
    memset(&e, 0, sizeof e);
    e.s = s;
    e.n = n;
    e.i = *i;
    e.lookup = lookup;
    e.ctx = ctx;
    if (!ev_expr(&e, out)) {
        return 0;
    }
    ev_skip(&e);
    *i = e.i;
    if (saw) {
        *saw = e.saw_parseint;
    }
    return 1;
}

static int decode_u_escape(const char *s, size_t n, size_t i, uint32_t *cp, size_t *len) {
    int d0, d1, d2, d3;
    if (i + 1 >= n || s[i] != '\\' || s[i + 1] != 'u') {
        return 0;
    }
    if (i + 2 < n && s[i + 2] == '{') {
        size_t j = i + 3;
        uint32_t v = 0;
        int digits = 0;
        while (j < n && s[j] != '}') {
            int h = hex_nib((unsigned char)s[j]);
            if (h < 0 || digits >= 6) {
                return 0;
            }
            v = (v << 4) | (uint32_t)h;
            digits++;
            j++;
        }
        if (digits == 0 || j >= n || s[j] != '}' || v > 0x10FFFF) {
            return 0;
        }
        *cp = v;
        *len = j + 1 - i;
        return 1;
    }
    if (i + 6 > n) {
        return 0;
    }
    d0 = hex_nib((unsigned char)s[i + 2]);
    d1 = hex_nib((unsigned char)s[i + 3]);
    d2 = hex_nib((unsigned char)s[i + 4]);
    d3 = hex_nib((unsigned char)s[i + 5]);
    if (d0 < 0 || d1 < 0 || d2 < 0 || d3 < 0) {
        return 0;
    }
    *cp = (uint32_t)((d0 << 12) | (d1 << 8) | (d2 << 4) | d3);
    *len = 6;
    return 1;
}

int pass_unicode_idents(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    size_t i = 0;
    int prev = 0;
    unsigned char *prot;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t cap = 0;
    if (n == 0) {
        return 0;
    }
    prot = calloc(n, 1);
    if (!prot) {
        perror("calloc");
        exit(1);
    }
    while (i < n) {
        Tok tok;
        int next = 0;
        while (i < n && is_ws((unsigned char)s[i])) {
            i++;
        }
        if (i >= n) {
            break;
        }
        if (!lex_token(s, n, i, prev, &tok, &next) || tok.end <= i) {
            break;
        }
        prev = next;
        if (tok.kind == TK_STR || tok.kind == TK_COMMENT || tok.kind == TK_REGEX) {
            size_t k;
            for (k = tok.start; k < tok.end && k < n; k++) {
                prot[k] = 1;
            }
        }
        i = tok.end;
    }
    for (i = 0; i < n; i++) {
        uint32_t cp = 0;
        size_t len = 0;
        Buf tmp;
        if (prot[i]) {
            continue;
        }
        if (!decode_u_escape(s, n, i, &cp, &len)) {
            continue;
        }
        buf_init(&tmp);
        append_utf8(&tmp, cp);
        push_edit(&edits, &ne, &cap, s, i, i + len, tmp.data, tmp.len);
        buf_free(&tmp);
        i += len - 1;
    }
    free(prot);
    return finish_edits(src, edits, ne, r, "Identifiants et opérateurs Unicode (\\uXXXX)");
}

int pass_string_escapes(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    Tx *toks = NULL;
    size_t nt = 0;
    size_t i;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t cap = 0;
    tokenize(s, src->len, &toks, &nt);
    for (i = 0; i < nt; i++) {
        Buf decoded;
        Buf emitted;
        int imp = 0;
        if (toks[i].kind != TK_STR) {
            continue;
        }
        buf_init(&decoded);
        if (!string_value(s, src->len, &toks[i], &decoded, &imp)) {
            buf_free(&decoded);
            continue;
        }
        if ((imp & STR_TEMPLATE) || !(imp & STR_ESCAPED)) {
            buf_free(&decoded);
            continue;
        }
        buf_init(&emitted);
        emit_js_string(&emitted, decoded.data, decoded.len);
        push_edit(&edits, &ne, &cap, s, toks[i].start, toks[i].end, emitted.data, emitted.len);
        buf_free(&emitted);
        buf_free(&decoded);
    }
    free(toks);
    return finish_edits(src, edits, ne, r, "Échappements de chaînes (\\x, \\u, octal)");
}

static int units_from_args(const char *s, size_t a, size_t b, int codepoint, Buf *out) {
    size_t i = a;
    size_t k = 0;
    int any = 0;
    uint32_t *units = NULL;
    size_t nu = 0;
    size_t cap = 0;
    buf_clear(out);
    while (i < b && is_ws((unsigned char)s[i])) {
        i++;
    }
    if (i >= b) {
        free(units);
        return 1;
    }
    while (i < b) {
        size_t arg_s;
        size_t arg_e;
        int depth = 0;
        double v;
        int in_str = 0;
        char q = 0;
        while (i < b && is_ws((unsigned char)s[i])) {
            i++;
        }
        if (i >= b) {
            break;
        }
        arg_s = i;
        while (i < b) {
            unsigned char c = (unsigned char)s[i];
            if (in_str) {
                if (c == '\\' && i + 1 < b) {
                    i += 2;
                    continue;
                }
                if (c == (unsigned char)q) {
                    in_str = 0;
                }
                i++;
                continue;
            }
            if (c == '"' || c == '\'' || c == '`') {
                in_str = 1;
                q = (char)c;
                i++;
                continue;
            }
            if (c == '(' || c == '[' || c == '{') {
                depth++;
            } else if (c == ')' || c == ']' || c == '}') {
                if (depth == 0) {
                    break;
                }
                depth--;
            } else if (c == ',' && depth == 0) {
                break;
            }
            i++;
        }
        arg_e = i;
        while (arg_e > arg_s && is_ws((unsigned char)s[arg_e - 1])) {
            arg_e--;
        }
        if (arg_e == arg_s || !eval_span(s + arg_s, arg_e - arg_s, NULL, NULL, &v) || !isfinite(v)) {
            free(units);
            return 0;
        }
        if (nu + 1 > cap) {
            size_t nc = cap ? cap * 2 : 8;
            uint32_t *p = realloc(units, nc * sizeof(uint32_t));
            if (!p) {
                free(units);
                perror("realloc");
                exit(1);
            }
            units = p;
            cap = nc;
        }
        if (codepoint) {
            double r = round(v);
            if (fabs(v - r) > 1e-6 || r < 0 || r > 0x10FFFF) {
                free(units);
                return 0;
            }
            units[nu++] = (uint32_t)r;
        } else {
            units[nu++] = to_uint16(v);
        }
        any = 1;
        if (i < b && s[i] == ',') {
            i++;
            continue;
        }
        break;
    }
    while (i < b && is_ws((unsigned char)s[i])) {
        i++;
    }
    if (i != b) {
        free(units);
        return 0;
    }
    (void)any;
    k = 0;
    while (k < nu) {
        if (!codepoint && units[k] >= 0xD800 && units[k] <= 0xDBFF && k + 1 < nu && units[k + 1] >= 0xDC00 &&
            units[k + 1] <= 0xDFFF) {
            uint32_t cp = 0x10000u + ((units[k] - 0xD800u) << 10) + (units[k + 1] - 0xDC00u);
            append_utf8(out, cp);
            k += 2;
            continue;
        }
        if (units[k] > 0x10FFFF || (units[k] >= 0xD800 && units[k] <= 0xDFFF)) {
            append_utf8(out, 0xFFFD);
        } else {
            append_utf8(out, units[k]);
        }
        k++;
    }
    free(units);
    return 1;
}

static size_t chain_start(const Tx *t, size_t f) {
    size_t j = f;
    if (t[j].kind == TK_STR) {
        if (j == 0 || !punct_is(&t[j - 1], "[")) {
            return f;
        }
        j = j - 1;
    }
    for (;;) {
        if (punct_is(&t[j], "[") && j > 0 && t[j - 1].kind == TK_IDENT) {
            j = j - 1;
            continue;
        }
        if (j > 0 && punct_is(&t[j - 1], ".")) {
            if (j >= 2 && t[j - 2].kind == TK_IDENT) {
                j -= 2;
                continue;
            }
            if (j >= 2 && punct_is(&t[j - 2], "]")) {
                size_t i = j - 2;
                int depth = 0;
                int found = 0;
                for (;;) {
                    if (punct_is(&t[i], "]")) {
                        depth++;
                    } else if (punct_is(&t[i], "[")) {
                        depth--;
                        if (depth == 0) {
                            j = i;
                            found = 1;
                            break;
                        }
                    }
                    if (i == 0) {
                        break;
                    }
                    i--;
                }
                if (!found) {
                    return f;
                }
                continue;
            }
            return f;
        }
        break;
    }
    return j;
}

static int is_name_from(const char *s, size_t n, const Tx *t, const char *name) {
    Buf decoded;
    int imp = 0;
    int ok = 0;
    if (t->kind == TK_IDENT) {
        return ident_is(s, t, name);
    }
    if (t->kind != TK_STR) {
        return 0;
    }
    buf_init(&decoded);
    if (string_value(s, n, t, &decoded, &imp) && !(imp & STR_TEMPLATE) && decoded.len == strlen(name) &&
        memcmp(decoded.data, name, decoded.len) == 0) {
        ok = 1;
    }
    buf_free(&decoded);
    return ok;
}

static size_t property_after(const Tx *t, size_t nt, size_t f) {
    if (t[f].kind == TK_IDENT) {
        return f + 1;
    }
    if (t[f].kind == TK_STR && f + 1 < nt && punct_is(&t[f + 1], "]")) {
        return f + 2;
    }
    return nt;
}

static int try_map_join(const char *s, size_t n, const Tx *t, size_t nt, size_t f, size_t *begin, size_t *end, Buf *str,
                        int codepoint) {
    size_t close_br;
    size_t open_br;
    size_t join_str;
    size_t tail;
    Buf sep;
    int imp = 0;
    int ok = 0;
    (void)codepoint;
    if (t[f].kind == TK_IDENT) {
        if (f < 6) {
            return 0;
        }
        if (!punct_is(&t[f - 1], ".") || !ident_is(s, &t[f - 2], "String") || !punct_is(&t[f - 3], "(") ||
            !ident_is(s, &t[f - 4], "map") || !punct_is(&t[f - 5], ".") || !punct_is(&t[f - 6], "]")) {
            return 0;
        }
        close_br = f - 6;
        tail = f + 1;
        if (tail >= nt || !punct_is(&t[tail], ")")) {
            return 0;
        }
        tail++;
    } else {
        if (f < 6 || f + 2 >= nt) {
            return 0;
        }
        if (!punct_is(&t[f - 1], "[") || !ident_is(s, &t[f - 2], "String") || !punct_is(&t[f - 3], "(") ||
            !ident_is(s, &t[f - 4], "map") || !punct_is(&t[f - 5], ".") || !punct_is(&t[f - 6], "]")) {
            return 0;
        }
        if (!punct_is(&t[f + 1], "]") || !punct_is(&t[f + 2], ")")) {
            return 0;
        }
        close_br = f - 6;
        tail = f + 3;
    }
    open_br = close_br;
    {
        int depth = 0;
        size_t i = close_br;
        int found = 0;
        for (;;) {
            if (punct_is(&t[i], "]")) {
                depth++;
            } else if (punct_is(&t[i], "[")) {
                depth--;
                if (depth == 0) {
                    open_br = i;
                    found = 1;
                    break;
                }
            }
            if (i == 0) {
                break;
            }
            i--;
        }
        if (!found) {
            return 0;
        }
    }
    if (tail + 4 >= nt || !punct_is(&t[tail], ".") || !ident_is(s, &t[tail + 1], "join") || !punct_is(&t[tail + 2], "(") ||
        t[tail + 3].kind != TK_STR || !punct_is(&t[tail + 4], ")")) {
        return 0;
    }
    join_str = tail + 3;
    buf_init(&sep);
    if (!string_value(s, n, &t[join_str], &sep, &imp) || (imp & STR_TEMPLATE)) {
        buf_free(&sep);
        return 0;
    }
    if (!units_from_args(s, t[open_br].end, t[close_br].start, 0, str)) {
        buf_free(&sep);
        return 0;
    }
    if (sep.len == 0) {
        ok = 1;
    } else {
        Buf joined;
        size_t i;
        buf_init(&joined);
        for (i = 0; i < str->len; i++) {
            if (i) {
                buf_append(&joined, sep.data, sep.len);
            }
            buf_putc(&joined, str->data[i]);
        }
        buf_free(str);
        *str = joined;
        ok = 1;
    }
    buf_free(&sep);
    if (!ok) {
        return 0;
    }
    *begin = t[open_br].start;
    *end = t[tail + 4].end;
    return 1;
}

int pass_fromcharcode(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    Tx *toks = NULL;
    size_t nt = 0;
    size_t i;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t cap = 0;
    int saw_map = 0;
    int saw_cc = 0;
    int saw_cp = 0;
    char note[96];
    tokenize(s, n, &toks, &nt);
    for (i = 0; i < nt; i++) {
        int codepoint = 0;
        size_t after;
        size_t root;
        size_t begin = 0;
        size_t end = 0;
        Buf chars;
        Buf emitted;
        const char *which = NULL;
        if (is_name_from(s, n, &toks[i], "fromCharCode")) {
            which = "fromCharCode";
        } else if (is_name_from(s, n, &toks[i], "fromCodePoint")) {
            which = "fromCodePoint";
            codepoint = 1;
        } else {
            continue;
        }
        buf_init(&chars);
        if (try_map_join(s, n, toks, nt, i, &begin, &end, &chars, codepoint)) {
            buf_init(&emitted);
            emit_js_string(&emitted, chars.data, chars.len);
            push_edit(&edits, &ne, &cap, s, begin, end, emitted.data, emitted.len);
            buf_free(&emitted);
            buf_free(&chars);
            saw_map = 1;
            continue;
        }
        buf_clear(&chars);
        after = property_after(toks, nt, i);
        root = chain_start(toks, i);
        if (root > 0 && ident_is(s, &toks[root > 0 ? root - 1 : 0], "function") && root > 0) {
            buf_free(&chars);
            continue;
        }
        if (i > 0 && toks[i].kind == TK_IDENT && ident_is(s, &toks[i - 1], "function")) {
            buf_free(&chars);
            continue;
        }
        if (after >= nt) {
            buf_free(&chars);
            continue;
        }
        if (punct_is(&toks[after], "(")) {
            size_t close = match_fwd(toks, nt, after);
            if (close >= nt) {
                buf_free(&chars);
                continue;
            }
            if (close + 1 < nt && (punct_is(&toks[close + 1], "{") || punct_is(&toks[close + 1], "=>"))) {
                buf_free(&chars);
                continue;
            }
            if (!units_from_args(s, toks[after].end, toks[close].start, codepoint, &chars)) {
                buf_free(&chars);
                continue;
            }
            end = toks[close].end;
        } else if (after + 2 < nt && punct_is(&toks[after], ".") && ident_is(s, &toks[after + 1], "apply") &&
                   punct_is(&toks[after + 2], "(")) {
            size_t open = after + 2;
            size_t close = match_fwd(toks, nt, open);
            size_t k;
            size_t comma = nt;
            size_t br = nt;
            size_t brend = nt;
            int depth = 0;
            if (close >= nt) {
                buf_free(&chars);
                continue;
            }
            for (k = open; k <= close; k++) {
                if (punct_is(&toks[k], "(")) {
                    depth++;
                } else if (punct_is(&toks[k], ")")) {
                    depth--;
                } else if (punct_is(&toks[k], ",") && depth == 1 && comma == nt) {
                    comma = k;
                }
            }
            if (comma == nt || comma + 1 >= close || !punct_is(&toks[comma + 1], "[")) {
                buf_free(&chars);
                continue;
            }
            br = comma + 1;
            brend = match_fwd(toks, nt, br);
            if (brend >= nt || brend + 1 != close) {
                buf_free(&chars);
                continue;
            }
            if (!units_from_args(s, toks[br].end, toks[brend].start, codepoint, &chars)) {
                buf_free(&chars);
                continue;
            }
            end = toks[close].end;
        } else {
            buf_free(&chars);
            continue;
        }
        buf_init(&emitted);
        emit_js_string(&emitted, chars.data, chars.len);
        push_edit(&edits, &ne, &cap, s, toks[root].start, end, emitted.data, emitted.len);
        buf_free(&emitted);
        buf_free(&chars);
        if (codepoint) {
            saw_cp = 1;
        } else {
            saw_cc = 1;
        }
        (void)which;
    }
    free(toks);
    note[0] = '\0';
    if (saw_map && saw_cc) {
        snprintf(note, sizeof note, "String.fromCharCode et map/join");
    } else if (saw_map) {
        snprintf(note, sizeof note, "Array.map(fromCharCode).join");
    } else if (saw_cc && saw_cp) {
        snprintf(note, sizeof note, "String.fromCharCode et fromCodePoint");
    } else if (saw_cp) {
        snprintf(note, sizeof note, "String.fromCodePoint");
    } else if (saw_cc) {
        snprintf(note, sizeof note, "String.fromCharCode");
    }
    return finish_edits(src, edits, ne, r, note[0] ? note : NULL);
}

int pass_join(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    Tx *toks = NULL;
    size_t nt = 0;
    size_t i;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t cap = 0;
    tokenize(s, n, &toks, &nt);
    for (i = 0; i < nt; i++) {
        size_t close;
        size_t k;
        int expect_str = 1;
        int bad = 0;
        int saw = 0;
        Buf acc;
        Buf sep;
        Buf emitted;
        int imp = 0;
        if (!punct_is(&toks[i], "[")) {
            continue;
        }
        close = match_fwd(toks, nt, i);
        if (close >= nt) {
            continue;
        }
        buf_init(&acc);
        for (k = i + 1; k < close; k++) {
            if (expect_str) {
                Buf part;
                int pimp = 0;
                if (toks[k].kind != TK_STR) {
                    bad = 1;
                    break;
                }
                buf_init(&part);
                if (!string_value(s, n, &toks[k], &part, &pimp) || (pimp & STR_TEMPLATE)) {
                    buf_free(&part);
                    bad = 1;
                    break;
                }
                buf_append(&acc, part.data, part.len);
                buf_free(&part);
                saw = 1;
                expect_str = 0;
            } else {
                if (!punct_is(&toks[k], ",")) {
                    bad = 1;
                    break;
                }
                expect_str = 1;
            }
        }
        if (bad || (saw && expect_str) || close + 4 >= nt) {
            buf_free(&acc);
            continue;
        }
        if (!punct_is(&toks[close + 1], ".") || !ident_is(s, &toks[close + 2], "join") || !punct_is(&toks[close + 3], "(")) {
            buf_free(&acc);
            continue;
        }
        buf_init(&sep);
        if (punct_is(&toks[close + 4], ")")) {
            buf_free(&sep);
            buf_free(&acc);
            continue;
        }
        if (toks[close + 4].kind != TK_STR || close + 5 >= nt || !punct_is(&toks[close + 5], ")")) {
            buf_free(&sep);
            buf_free(&acc);
            continue;
        }
        if (!string_value(s, n, &toks[close + 4], &sep, &imp) || (imp & STR_TEMPLATE) || sep.len != 0) {
            buf_free(&sep);
            buf_free(&acc);
            continue;
        }
        buf_init(&emitted);
        emit_js_string(&emitted, acc.data, acc.len);
        push_edit(&edits, &ne, &cap, s, toks[i].start, toks[close + 5].end, emitted.data, emitted.len);
        buf_free(&emitted);
        buf_free(&sep);
        buf_free(&acc);
    }
    free(toks);
    return finish_edits(src, edits, ne, r, "Array.join(\"\")");
}

int pass_concat(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    Tx *toks = NULL;
    size_t nt = 0;
    size_t i = 0;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t cap = 0;
    tokenize(s, n, &toks, &nt);
    while (i < nt) {
        Buf acc;
        int imp = 0;
        size_t j;
        if (toks[i].kind != TK_STR) {
            i++;
            continue;
        }
        buf_init(&acc);
        if (!string_value(s, n, &toks[i], &acc, &imp) || (imp & STR_TEMPLATE)) {
            buf_free(&acc);
            i++;
            continue;
        }
        j = i;
        while (j + 2 < nt && punct_is(&toks[j + 1], "+") && toks[j + 2].kind == TK_STR) {
            Buf part;
            int pimp = 0;
            buf_init(&part);
            if (!string_value(s, n, &toks[j + 2], &part, &pimp) || (pimp & STR_TEMPLATE)) {
                buf_free(&part);
                break;
            }
            buf_append(&acc, part.data, part.len);
            buf_free(&part);
            j += 2;
        }
        if (j > i) {
            Buf emitted;
            buf_init(&emitted);
            emit_js_string(&emitted, acc.data, acc.len);
            push_edit(&edits, &ne, &cap, s, toks[i].start, toks[j].end, emitted.data, emitted.len);
            buf_free(&emitted);
        }
        buf_free(&acc);
        i = j + 1;
    }
    free(toks);
    return finish_edits(src, edits, ne, r, "Concaténation de chaînes");
}

static int b64_flexible(const char *in, size_t n, Buf *out) {
    char *tmp;
    size_t i;
    size_t m = 0;
    int pad = 0;
    if (!std_b64_decode(in, n, out)) {
        tmp = malloc(n + 8);
        if (!tmp) {
            perror("malloc");
            exit(1);
        }
        for (i = 0; i < n; i++) {
            unsigned char c = (unsigned char)in[i];
            if (is_ws(c)) {
                continue;
            }
            if (c == '-') {
                c = '+';
            } else if (c == '_') {
                c = '/';
            }
            tmp[m++] = (char)c;
        }
        while (m % 4 == 1 && m > 0) {
            m--;
        }
        pad = (4 - (int)(m % 4)) % 4;
        if ((m % 4) == 1) {
            free(tmp);
            return 0;
        }
        while (pad--) {
            tmp[m++] = '=';
        }
        tmp[m] = '\0';
        if (!std_b64_decode(tmp, m, out)) {
            free(tmp);
            return 0;
        }
        free(tmp);
    }
    return 1;
}

int pass_call_decoders(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    Tx *toks = NULL;
    size_t nt = 0;
    size_t i;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t cap = 0;
    int saw_b64 = 0, saw_duc = 0, saw_du = 0, saw_un = 0;
    char note[128];
    tokenize(s, n, &toks, &nt);
    for (i = 0; i < nt; i++) {
        const char *kind = NULL;
        size_t after;
        size_t root;
        size_t close;
        Buf arg;
        Buf decoded;
        Buf emitted;
        int imp = 0;
        int ok = 0;
        if (is_name_from(s, n, &toks[i], "atob")) {
            kind = "atob";
        } else if (is_name_from(s, n, &toks[i], "decodeURIComponent")) {
            kind = "duc";
        } else if (is_name_from(s, n, &toks[i], "decodeURI")) {
            kind = "du";
        } else if (is_name_from(s, n, &toks[i], "unescape")) {
            kind = "un";
        } else {
            continue;
        }
        if (i > 0 && toks[i].kind == TK_IDENT && ident_is(s, &toks[i - 1], "function")) {
            continue;
        }
        after = property_after(toks, nt, i);
        root = chain_start(toks, i);
        if (after >= nt || !punct_is(&toks[after], "(")) {
            continue;
        }
        close = match_fwd(toks, nt, after);
        if (close >= nt || close != after + 2 || toks[after + 1].kind != TK_STR) {
            continue;
        }
        buf_init(&arg);
        buf_init(&decoded);
        if (!string_value(s, n, &toks[after + 1], &arg, &imp) || (imp & STR_TEMPLATE)) {
            buf_free(&arg);
            buf_free(&decoded);
            continue;
        }
        if (strcmp(kind, "atob") == 0) {
            ok = b64_flexible(arg.data ? arg.data : "", arg.len, &decoded);
            saw_b64 |= ok;
        } else if (strcmp(kind, "duc") == 0) {
            ok = percent_decode(arg.data ? arg.data : "", arg.len, &decoded, 0);
            saw_duc |= ok;
        } else if (strcmp(kind, "du") == 0) {
            ok = percent_decode(arg.data ? arg.data : "", arg.len, &decoded, 1);
            saw_du |= ok;
        } else {
            ok = unescape_js(arg.data ? arg.data : "", arg.len, &decoded);
            saw_un |= ok;
        }
        if (!ok) {
            buf_free(&arg);
            buf_free(&decoded);
            continue;
        }
        buf_init(&emitted);
        emit_js_string(&emitted, decoded.data, decoded.len);
        push_edit(&edits, &ne, &cap, s, toks[root].start, toks[close].end, emitted.data, emitted.len);
        buf_free(&emitted);
        buf_free(&arg);
        buf_free(&decoded);
    }
    free(toks);
    note[0] = '\0';
    {
        size_t used = 0;
        if (saw_b64) {
            used += (size_t)snprintf(note + used, sizeof note - used, "%satob (Base64)", used ? ", " : "");
        }
        if (saw_duc) {
            used += (size_t)snprintf(note + used, sizeof note - used, "%sdecodeURIComponent", used ? ", " : "");
        }
        if (saw_du) {
            used += (size_t)snprintf(note + used, sizeof note - used, "%sdecodeURI", used ? ", " : "");
        }
        if (saw_un) {
            used += (size_t)snprintf(note + used, sizeof note - used, "%sunescape", used ? ", " : "");
        }
    }
    return finish_edits(src, edits, ne, r, note[0] ? note : NULL);
}

static void reverse_cps(const char *s, size_t n, Buf *out) {
    uint32_t *cps = NULL;
    size_t cn = 0;
    size_t i;
    buf_clear(out);
    if (!utf8_decode((const unsigned char *)s, n, &cps, &cn)) {
        for (i = n; i-- > 0;) {
            buf_putc(out, s[i]);
            if (i == 0) {
                break;
            }
        }
        return;
    }
    for (i = cn; i-- > 0;) {
        append_utf8(out, cps[i]);
        if (i == 0) {
            break;
        }
    }
    free(cps);
}

int pass_reverse(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    Tx *toks = NULL;
    size_t nt = 0;
    size_t i;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t cap = 0;
    tokenize(s, n, &toks, &nt);
    for (i = 0; i + 14 < nt; i++) {
        Buf val;
        Buf rev;
        Buf empty1;
        Buf empty2;
        Buf emitted;
        int imp = 0;
        if (toks[i].kind != TK_STR || !punct_is(&toks[i + 1], ".") || !ident_is(s, &toks[i + 2], "split") ||
            !punct_is(&toks[i + 3], "(") || toks[i + 4].kind != TK_STR || !punct_is(&toks[i + 5], ")") ||
            !punct_is(&toks[i + 6], ".") || !ident_is(s, &toks[i + 7], "reverse") || !punct_is(&toks[i + 8], "(") ||
            !punct_is(&toks[i + 9], ")") || !punct_is(&toks[i + 10], ".") || !ident_is(s, &toks[i + 11], "join") ||
            !punct_is(&toks[i + 12], "(") || toks[i + 13].kind != TK_STR || !punct_is(&toks[i + 14], ")")) {
            continue;
        }
        buf_init(&empty1);
        buf_init(&empty2);
        buf_init(&val);
        if (!string_value(s, n, &toks[i + 4], &empty1, &imp) || imp || empty1.len != 0 ||
            !string_value(s, n, &toks[i + 13], &empty2, &imp) || imp || empty2.len != 0 ||
            !string_value(s, n, &toks[i], &val, &imp) || (imp & STR_TEMPLATE)) {
            buf_free(&empty1);
            buf_free(&empty2);
            buf_free(&val);
            continue;
        }
        buf_init(&rev);
        reverse_cps(val.data ? val.data : "", val.len, &rev);
        buf_init(&emitted);
        emit_js_string(&emitted, rev.data, rev.len);
        push_edit(&edits, &ne, &cap, s, toks[i].start, toks[i + 14].end, emitted.data, emitted.len);
        buf_free(&emitted);
        buf_free(&rev);
        buf_free(&val);
        buf_free(&empty1);
        buf_free(&empty2);
    }
    free(toks);
    return finish_edits(src, edits, ne, r, "split(\"\").reverse().join(\"\")");
}

static int pure_hex(const char *s, size_t n) {
    size_t i;
    if (n < 8 || (n & 1u)) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (hex_nib((unsigned char)s[i]) < 0) {
            return 0;
        }
    }
    return 1;
}

static int has_nonhex(const char *s, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) {
        if (hex_nib((unsigned char)s[i]) < 0) {
            return 1;
        }
    }
    return 0;
}

static int decode_hex_bytes(const char *s, size_t n, Buf *out) {
    size_t i;
    buf_clear(out);
    if (!pure_hex(s, n)) {
        return 0;
    }
    for (i = 0; i < n; i += 2) {
        int h = hex_nib((unsigned char)s[i]);
        int l = hex_nib((unsigned char)s[i + 1]);
        buf_putc(out, (h << 4) | l);
    }
    return 1;
}

static int decode_entities(const char *s, size_t n, Buf *out, int *nent, int *outside) {
    size_t i = 0;
    buf_clear(out);
    *nent = 0;
    *outside = 0;
    while (i < n) {
        if (s[i] == '&') {
            if (i + 3 < n && s[i + 1] == '#') {
                unsigned long cp = 0;
                size_t j;
                if (s[i + 2] == 'x' || s[i + 2] == 'X') {
                    j = i + 3;
                    if (j >= n || hex_nib((unsigned char)s[j]) < 0) {
                        buf_putc(out, '&');
                        (*outside)++;
                        i++;
                        continue;
                    }
                    while (j < n && hex_nib((unsigned char)s[j]) >= 0) {
                        cp = (cp << 4) + (unsigned)hex_nib((unsigned char)s[j]);
                        j++;
                        if (cp > 0x10FFFF) {
                            break;
                        }
                    }
                } else if (isdigit((unsigned char)s[i + 2])) {
                    j = i + 2;
                    while (j < n && isdigit((unsigned char)s[j])) {
                        cp = cp * 10 + (unsigned)(s[j] - '0');
                        j++;
                        if (cp > 0x10FFFF) {
                            break;
                        }
                    }
                } else {
                    j = i;
                }
                if (j > i + 2 && j < n && s[j] == ';' && cp <= 0x10FFFF && !(cp >= 0xD800 && cp <= 0xDFFF)) {
                    append_utf8(out, (uint32_t)cp);
                    (*nent)++;
                    i = j + 1;
                    continue;
                }
            }
            {
                static const char *names[] = {"lt;", "gt;", "amp;", "quot;", "apos;", "nbsp;", NULL};
                static const char *vals[] = {"<", ">", "&", "\"", "'", "\xC2\xA0"};
                int k;
                int hit = 0;
                for (k = 0; names[k]; k++) {
                    size_t m = strlen(names[k]);
                    if (i + 1 + m <= n && memcmp(s + i + 1, names[k], m) == 0) {
                        buf_puts(out, vals[k]);
                        (*nent)++;
                        i += 1 + m;
                        hit = 1;
                        break;
                    }
                }
                if (hit) {
                    continue;
                }
            }
        }
        if (!is_ws((unsigned char)s[i])) {
            (*outside)++;
        }
        buf_putc(out, s[i]);
        i++;
    }
    return *nent > 0;
}

int pass_hex_strings(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    Tx *toks = NULL;
    size_t nt = 0;
    size_t i;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t cap = 0;
    int saw_hex = 0;
    int saw_ent = 0;
    char note[80];
    tokenize(s, n, &toks, &nt);
    for (i = 0; i < nt; i++) {
        Buf val;
        Buf decoded;
        Buf emitted;
        int imp = 0;
        int nent = 0;
        int outside = 0;
        if (toks[i].kind != TK_STR) {
            continue;
        }
        buf_init(&val);
        if (!string_value(s, n, &toks[i], &val, &imp) || (imp & STR_TEMPLATE)) {
            buf_free(&val);
            continue;
        }
        buf_init(&decoded);
        if (decode_hex_bytes(val.data ? val.data : "", val.len, &decoded) && all_printable_ascii(decoded.data, decoded.len) &&
            has_nonhex(decoded.data, decoded.len) && looks_like_text(decoded.data, decoded.len)) {
            buf_init(&emitted);
            emit_js_string(&emitted, decoded.data, decoded.len);
            push_edit(&edits, &ne, &cap, s, toks[i].start, toks[i].end, emitted.data, emitted.len);
            buf_free(&emitted);
            saw_hex = 1;
            buf_free(&decoded);
            buf_free(&val);
            continue;
        }
        buf_clear(&decoded);
        if (decode_entities(val.data ? val.data : "", val.len, &decoded, &nent, &outside) && nent >= 2 && outside == 0 &&
            looks_like_text(decoded.data, decoded.len)) {
            buf_init(&emitted);
            emit_js_string(&emitted, decoded.data, decoded.len);
            push_edit(&edits, &ne, &cap, s, toks[i].start, toks[i].end, emitted.data, emitted.len);
            buf_free(&emitted);
            saw_ent = 1;
        }
        buf_free(&decoded);
        buf_free(&val);
    }
    free(toks);
    note[0] = '\0';
    if (saw_hex && saw_ent) {
        snprintf(note, sizeof note, "Chaîne hexadécimale et entités HTML");
    } else if (saw_hex) {
        snprintf(note, sizeof note, "Chaîne hexadécimale");
    } else if (saw_ent) {
        snprintf(note, sizeof note, "Entités HTML");
    }
    return finish_edits(src, edits, ne, r, note[0] ? note : NULL);
}

static int as_latin1(const char *s, size_t n, Buf *out) {
    uint32_t *cps = NULL;
    size_t cn = 0;
    size_t i;
    buf_clear(out);
    if (!s) {
        s = "";
        n = 0;
    }
    if (!utf8_decode((const unsigned char *)s, n, &cps, &cn)) {
        buf_set(out, s, n);
        return 1;
    }
    for (i = 0; i < cn; i++) {
        if (cps[i] > 255) {
            free(cps);
            buf_clear(out);
            return 0;
        }
        buf_putc(out, (char)cps[i]);
    }
    free(cps);
    return 1;
}

static void xor_buf(const char *s, size_t n, unsigned key, Buf *out) {
    size_t i;
    buf_clear(out);
    for (i = 0; i < n; i++) {
        buf_putc(out, (char)((unsigned char)s[i] ^ key));
    }
}

static int best_xor(const char *s, size_t n, unsigned *key_out, Buf *best) {
    unsigned key;
    long best_score;
    long base;
    long second = -2000000000;
    unsigned best_key = 0;
    int found = 0;
    int second_text = 0;
    Buf tmp;
    if (n < 8) {
        return 0;
    }
    base = richness(s, n);
    best_score = base;
    buf_init(&tmp);
    for (key = 1; key < 256; key++) {
        long sc;
        xor_buf(s, n, key, &tmp);
        sc = richness(tmp.data, tmp.len);
        if (!found || sc > best_score) {
            if (found) {
                second = best_score;
                second_text = looks_like_text(best->data, best->len);
            }
            best_score = sc;
            best_key = key;
            buf_set(best, tmp.data, tmp.len);
            found = 1;
        } else if (sc > second) {
            second = sc;
            second_text = looks_like_text(tmp.data, tmp.len);
        }
    }
    buf_free(&tmp);
    if (!found) {
        return 0;
    }
    if (best_score < base + 30) {
        return 0;
    }
    if (!looks_like_text(best->data, best->len)) {
        return 0;
    }
    if (second_text && best_score < second + 4) {
        return 0;
    }
    *key_out = best_key;
    return 1;
}

int pass_xor(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    size_t controls = 0;
    size_t i;
    Tx *toks = NULL;
    size_t nt = 0;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t cap = 0;
    unsigned file_key = 0;
    Buf decoded;
    char note[64];
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if ((c < 32 && c != '\n' && c != '\t' && c != '\r') || c == 127) {
            controls++;
        }
    }
    buf_init(&decoded);
    if (n >= 8 && controls * 5 > n) {
        if (best_xor(s, n, &file_key, &decoded) && looks_like_text(decoded.data, decoded.len)) {
            snprintf(note, sizeof note, "XOR mono-octet sur le fichier, clé 0x%02X", file_key);
            buf_set(src, decoded.data, decoded.len);
            buf_free(&decoded);
            if (r) {
                recipe_add(r, note);
            }
            return 1;
        }
    }
    tokenize(s, n, &toks, &nt);
    for (i = 0; i < nt; i++) {
        Buf val;
        int imp = 0;
        unsigned key = 0;
        size_t cbad = 0;
        size_t k;
        if (toks[i].kind != TK_STR) {
            continue;
        }
        buf_init(&val);
        if (!string_value(s, n, &toks[i], &val, &imp) || (imp & STR_TEMPLATE)) {
            buf_free(&val);
            continue;
        }
        {
            Buf latin;
            buf_init(&latin);
            if (!as_latin1(val.data, val.len, &latin) || latin.len < 8) {
                buf_free(&latin);
                buf_free(&val);
                continue;
            }
            buf_free(&val);
            val = latin;
        }
        for (k = 0; k < val.len; k++) {
            unsigned char c = (unsigned char)val.data[k];
            if (c < 32 || c > 126) {
                cbad++;
            }
        }
        if (cbad * 5 < val.len) {
            buf_free(&val);
            continue;
        }
        if (!best_xor(val.data, val.len, &key, &decoded)) {
            buf_free(&val);
            continue;
        }
        {
            Buf emitted;
            buf_init(&emitted);
            emit_js_string(&emitted, decoded.data, decoded.len);
            push_edit(&edits, &ne, &cap, s, toks[i].start, toks[i].end, emitted.data, emitted.len);
            buf_free(&emitted);
            snprintf(note, sizeof note, "XOR mono-octet, clé 0x%02X", key);
        }
        buf_free(&val);
    }
    free(toks);
    buf_free(&decoded);
    return finish_edits(src, edits, ne, r, ne ? note : NULL);
}

static int is_word_js(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

static void encode_sym(unsigned long value, unsigned radix, char *out, size_t out_cap) {
    char tmp[64];
    int n = 0;
    int i;
    unsigned long x = value;
    if (radix < 2) {
        radix = 2;
    }
    do {
        unsigned digit = (unsigned)(x % radix);
        x /= radix;
        if (digit > 35) {
            tmp[n++] = (char)(digit + 29);
        } else if (digit < 10) {
            tmp[n++] = (char)('0' + digit);
        } else {
            tmp[n++] = (char)('a' + (digit - 10));
        }
    } while (x && n < (int)sizeof tmp);
    if ((size_t)n + 1 > out_cap) {
        out[0] = '\0';
        return;
    }
    for (i = 0; i < n; i++) {
        out[i] = tmp[n - 1 - i];
    }
    out[n] = '\0';
}

typedef struct {
    char *key;
    char *val;
} Pair;

static char *pair_get(Pair *pairs, size_t np, const char *k, size_t kn) {
    size_t i;
    for (i = 0; i < np; i++) {
        if (strlen(pairs[i].key) == kn && memcmp(pairs[i].key, k, kn) == 0) {
            return pairs[i].val;
        }
    }
    return NULL;
}

static void unpack_words(const char *payload, size_t pn, Pair *pairs, size_t np, Buf *out) {
    size_t i = 0;
    buf_clear(out);
    while (i < pn) {
        if (is_word_js((unsigned char)payload[i])) {
            size_t j = i;
            char *rep;
            while (j < pn && is_word_js((unsigned char)payload[j])) {
                j++;
            }
            rep = pair_get(pairs, np, payload + i, j - i);
            if (rep) {
                buf_puts(out, rep);
            } else {
                buf_append(out, payload + i, j - i);
            }
            i = j;
        } else {
            buf_putc(out, payload[i]);
            i++;
        }
    }
}

int pass_packer(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    Tx *toks = NULL;
    size_t nt = 0;
    size_t i;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t cap = 0;
    tokenize(s, n, &toks, &nt);
    for (i = 0; i < nt; i++) {
        size_t p;
        size_t brace;
        size_t brace_end;
        size_t k;
        size_t start;
        size_t end;
        int included_eval = 0;
        Buf payload;
        Buf dict;
        Buf sep;
        Buf unpacked;
        double radix_d = 0;
        double count_d = 0;
        unsigned radix;
        unsigned long count;
        char **parts = NULL;
        size_t nparts = 0;
        Pair *pairs = NULL;
        size_t npairs = 0;
        size_t pi;
        int imp = 0;
        if (!ident_is(s, &toks[i], "function")) {
            continue;
        }
        p = i + 1;
        if (p >= nt || !punct_is(&toks[p], "(")) {
            continue;
        }
        if (p + 12 >= nt) {
            continue;
        }
        if (toks[p + 1].kind != TK_IDENT || !punct_is(&toks[p + 2], ",") || toks[p + 3].kind != TK_IDENT ||
            !punct_is(&toks[p + 4], ",") || toks[p + 5].kind != TK_IDENT || !punct_is(&toks[p + 6], ",") ||
            toks[p + 7].kind != TK_IDENT || !punct_is(&toks[p + 8], ",") || toks[p + 9].kind != TK_IDENT ||
            !punct_is(&toks[p + 10], ",") || toks[p + 11].kind != TK_IDENT || !punct_is(&toks[p + 12], ")")) {
            continue;
        }
        if (p + 13 >= nt || !punct_is(&toks[p + 13], "{")) {
            continue;
        }
        brace = p + 13;
        brace_end = match_brace(s, n, toks[brace].start);
        if (brace_end >= n || s[brace_end] != '}') {
            continue;
        }
        if (!contains_at(s + toks[brace].start, brace_end - toks[brace].start, "replace")) {
            continue;
        }
        k = brace + 1;
        while (k < nt && toks[k].start <= brace_end) {
            k++;
        }
        if (k < nt && punct_is(&toks[k], ")")) {
            k++;
        }
        if (k >= nt || !punct_is(&toks[k], "(")) {
            continue;
        }
        if (k + 12 >= nt || toks[k + 1].kind != TK_STR || !punct_is(&toks[k + 2], ",") || toks[k + 3].kind != TK_NUM ||
            !punct_is(&toks[k + 4], ",") || toks[k + 5].kind != TK_NUM || !punct_is(&toks[k + 6], ",") ||
            toks[k + 7].kind != TK_STR || !punct_is(&toks[k + 8], ".") || !ident_is(s, &toks[k + 9], "split") ||
            !punct_is(&toks[k + 10], "(") || toks[k + 11].kind != TK_STR || !punct_is(&toks[k + 12], ")")) {
            continue;
        }
        if (k + 13 >= nt || !punct_is(&toks[k + 13], ")")) {
            continue;
        }
        start = toks[i].start;
        end = toks[k + 13].end;
        if (i >= 2 && punct_is(&toks[i - 1], "(") && ident_is(s, &toks[i - 2], "eval")) {
            included_eval = 1;
            start = toks[i - 2].start;
            if (k + 14 < nt && punct_is(&toks[k + 14], ")")) {
                end = toks[k + 14].end;
            }
        }
        buf_init(&payload);
        buf_init(&dict);
        buf_init(&sep);
        if (!string_value(s, n, &toks[k + 1], &payload, &imp) || (imp & STR_TEMPLATE) ||
            !string_value(s, n, &toks[k + 7], &dict, &imp) || (imp & STR_TEMPLATE) ||
            !string_value(s, n, &toks[k + 11], &sep, &imp) || sep.len == 0) {
            buf_free(&payload);
            buf_free(&dict);
            buf_free(&sep);
            continue;
        }
        {
            size_t num_end = 0;
            if (!parse_number(s + toks[k + 3].start, toks[k + 3].end - toks[k + 3].start, 0, &radix_d, &num_end) ||
                !parse_number(s + toks[k + 5].start, toks[k + 5].end - toks[k + 5].start, 0, &count_d, &num_end)) {
                buf_free(&payload);
                buf_free(&dict);
                buf_free(&sep);
                continue;
            }
        }
        if (radix_d < 2 || radix_d > 90 || count_d < 0 || count_d > 500000 || radix_d != trunc(radix_d) ||
            count_d != trunc(count_d)) {
            buf_free(&payload);
            buf_free(&dict);
            buf_free(&sep);
            continue;
        }
        radix = (unsigned)radix_d;
        count = (unsigned long)count_d;
        {
            const char *ds = dict.data ? dict.data : "";
            size_t dl = dict.len;
            size_t a = 0;
            size_t b;
            for (;;) {
                char *one;
                size_t len;
                b = a;
                while (b + sep.len <= dl) {
                    if (memcmp(ds + b, sep.data, sep.len) == 0) {
                        break;
                    }
                    b++;
                }
                if (b + sep.len > dl) {
                    b = dl;
                }
                len = b - a;
                one = malloc(len + 1);
                if (!one) {
                    perror("malloc");
                    exit(1);
                }
                if (len) {
                    memcpy(one, ds + a, len);
                }
                one[len] = '\0';
                parts = realloc(parts, (nparts + 1) * sizeof(char *));
                if (!parts) {
                    perror("realloc");
                    exit(1);
                }
                parts[nparts++] = one;
                if (b >= dl) {
                    break;
                }
                a = b + sep.len;
            }
        }
        for (pi = 0; pi < nparts && pi < count; pi++) {
            char sym[64];
            if (parts[pi][0] == '\0') {
                continue;
            }
            encode_sym((unsigned long)pi, radix, sym, sizeof sym);
            if (sym[0] == '\0') {
                continue;
            }
            pairs = realloc(pairs, (npairs + 1) * sizeof(Pair));
            if (!pairs) {
                perror("realloc");
                exit(1);
            }
            pairs[npairs].key = malloc(strlen(sym) + 1);
            pairs[npairs].val = parts[pi];
            if (!pairs[npairs].key) {
                perror("malloc");
                exit(1);
            }
            memcpy(pairs[npairs].key, sym, strlen(sym) + 1);
            parts[pi] = NULL;
            npairs++;
        }
        buf_init(&unpacked);
        unpack_words(payload.data ? payload.data : "", payload.len, pairs, npairs, &unpacked);
        push_edit(&edits, &ne, &cap, s, start, end, unpacked.data ? unpacked.data : "", unpacked.len);
        for (pi = 0; pi < nparts; pi++) {
            free(parts[pi]);
        }
        free(parts);
        for (pi = 0; pi < npairs; pi++) {
            free(pairs[pi].key);
            free(pairs[pi].val);
        }
        free(pairs);
        buf_free(&unpacked);
        buf_free(&payload);
        buf_free(&dict);
        buf_free(&sep);
        (void)included_eval;
    }
    free(toks);
    return finish_edits(src, edits, ne, r, "Packer Dean Edwards");
}

typedef struct {
    char **vals;
    size_t *lens;
    size_t n;
    double offset;
    int rot;
} ArrCtx;

static int arr_lookup(void *ctx, double index, const char *key, size_t keylen, int has_key, Buf *out) {
    ArrCtx *a = ctx;
    long long idx;
    size_t src;
    double shifted;
    if (!a || !isfinite(index)) {
        return 0;
    }
    shifted = index - a->offset;
    if (fabs(shifted - round(shifted)) > 1e-6) {
        return 0;
    }
    idx = (long long)llround(shifted);
    if (idx < 0 || (size_t)idx >= a->n) {
        return 0;
    }
    src = ((size_t)idx + (size_t)(a->rot < 0 ? 0 : a->rot)) % a->n;
    if (!has_key) {
        buf_set(out, a->vals[src], a->lens[src]);
        return 1;
    }
    {
        uint32_t *data = NULL;
        uint32_t *kcps = NULL;
        size_t dn = 0;
        size_t kn = 0;
        int ok;
        if (!utf8_decode((const unsigned char *)a->vals[src], a->lens[src], &data, &dn)) {
            return 0;
        }
        if (!key) {
            key = "";
            keylen = 0;
        }
        if (!utf8_decode((const unsigned char *)key, keylen, &kcps, &kn) || kn == 0) {
            free(data);
            free(kcps);
            return 0;
        }
        ok = rc4_apply(data, dn, kcps, kn, out);
        free(data);
        free(kcps);
        return ok;
    }
}

static int b64_candidate(const char *s, size_t n) {
    size_t i;
    int digit = 0;
    int pad = 0;
    int lower = 0;
    int upper = 0;
    if (n < 4 || (n % 4) != 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (c >= '0' && c <= '9') {
            digit = 1;
            continue;
        }
        if (c == '=') {
            pad = 1;
            continue;
        }
        if (c >= 'a' && c <= 'z') {
            lower = 1;
            continue;
        }
        if (c >= 'A' && c <= 'Z') {
            upper = 1;
            continue;
        }
        if (c == '+' || c == '/') {
            continue;
        }
        return 0;
    }
    if (digit || pad) {
        return 1;
    }
    return lower && upper && n >= 8;
}

static int name_is_obfio(const char *s, size_t n) {
    size_t i;
    for (i = 0; i + 3 < n; i++) {
        if (s[i] == '_' && s[i + 1] == '0' && s[i + 2] == 'x' && hex_nib((unsigned char)s[i + 3]) >= 0) {
            return 1;
        }
    }
    return 0;
}

typedef struct {
    size_t header;
    size_t name_s;
    size_t name_e;
    size_t brace;
    size_t body_end;
} FnRec;

int pass_obfio(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    Tx *toks = NULL;
    size_t nt = 0;
    FnRec *fns = NULL;
    size_t nf = 0;
    size_t fncap = 0;
    size_t i;
    size_t best_fn = (size_t)-1;
    double offset = 0;
    size_t sub_at = 0;
    char **cache = NULL;
    size_t *cache_len = NULL;
    size_t nelem = 0;
    size_t arr_cap = 0;
    int encoded = 0;
    int rotator_present = 0;
    int rotator_ok = 0;
    size_t expr_at = 0;
    double target = 0;
    int rot = 0;
    ArrCtx ctx;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t ecap = 0;
    int saw = 0;

    tokenize(s, n, &toks, &nt);
    for (i = 0; i < nt; i++) {
        size_t j;
        size_t name_s = 0;
        size_t name_e = 0;
        size_t paren;
        size_t paren_end;
        size_t brace;
        size_t body_end;
        if (!ident_is(s, &toks[i], "function")) {
            continue;
        }
        j = i + 1;
        if (j < nt && toks[j].kind == TK_IDENT) {
            name_s = toks[j].start;
            name_e = toks[j].end;
            j++;
        } else if (i >= 2 && punct_is(&toks[i - 1], "=") && toks[i - 2].kind == TK_IDENT) {
            name_s = toks[i - 2].start;
            name_e = toks[i - 2].end;
        }
        if (j >= nt || !punct_is(&toks[j], "(")) {
            continue;
        }
        paren = j;
        paren_end = match_fwd(toks, nt, paren);
        if (paren_end >= nt || paren_end + 1 >= nt || !punct_is(&toks[paren_end + 1], "{")) {
            continue;
        }
        brace = paren_end + 1;
        body_end = match_brace(s, n, toks[brace].start);
        if (body_end >= n) {
            continue;
        }
        if (nf + 1 > fncap) {
            size_t nc = fncap ? fncap * 2 : 8;
            FnRec *p = realloc(fns, nc * sizeof(FnRec));
            if (!p) {
                perror("realloc");
                exit(1);
            }
            fns = p;
            fncap = nc;
        }
        fns[nf].header = i;
        fns[nf].name_s = name_s;
        fns[nf].name_e = name_e;
        fns[nf].brace = toks[brace].start;
        fns[nf].body_end = body_end;
        nf++;
    }

    for (i = 0; i + 4 < nt; i++) {
        int match = 0;
        size_t num_i = 0;
        size_t f;
        size_t smallest = (size_t)-1;
        double off = 0;
        size_t num_end = 0;
        if (toks[i].kind == TK_IDENT && punct_is(&toks[i + 1], "=") && toks[i + 2].kind == TK_IDENT &&
            punct_is(&toks[i + 3], "-") && toks[i + 4].kind == TK_NUM) {
            size_t ln = toks[i].end - toks[i].start;
            if (ln == toks[i + 2].end - toks[i + 2].start && memcmp(s + toks[i].start, s + toks[i + 2].start, ln) == 0) {
                match = 1;
                num_i = i + 4;
            }
        } else if (toks[i].kind == TK_IDENT && punct_is(&toks[i + 1], "-=") && toks[i + 2].kind == TK_NUM) {
            match = 1;
            num_i = i + 2;
        }
        if (!match) {
            continue;
        }
        if (!parse_number(s + toks[num_i].start, toks[num_i].end - toks[num_i].start, 0, &off, &num_end) || off < 0 ||
            off != trunc(off)) {
            continue;
        }
        for (f = 0; f < nf; f++) {
            if (toks[i].start > fns[f].brace && toks[i].start < fns[f].body_end) {
                size_t span = fns[f].body_end - fns[f].brace;
                if (smallest == (size_t)-1 || span < (fns[smallest].body_end - fns[smallest].brace)) {
                    smallest = f;
                }
            }
        }
        if (smallest == (size_t)-1 || fns[smallest].name_e <= fns[smallest].name_s) {
            continue;
        }
        best_fn = smallest;
        offset = off;
        sub_at = i;
        break;
    }
    (void)sub_at;
    if (best_fn == (size_t)-1) {
        free(toks);
        free(fns);
        return 0;
    }

    {
        int best_score = -1;
        size_t best_open = 0;
        size_t best_close = 0;
        int found_arr = 0;
        for (i = 0; i < nt; i++) {
            size_t close;
            size_t k;
            int bad = 0;
            int count = 0;
            int succ = 0;
            int expect = 1;
            if (!punct_is(&toks[i], "[")) {
                continue;
            }
            close = match_fwd(toks, nt, i);
            if (close >= nt || close - i < 2) {
                continue;
            }
            for (k = i + 1; k < close; k++) {
                if (expect) {
                    Buf val;
                    int imp = 0;
                    if (toks[k].kind != TK_STR) {
                        bad = 1;
                        break;
                    }
                    buf_init(&val);
                    if (!string_value(s, n, &toks[k], &val, &imp) || (imp & STR_TEMPLATE)) {
                        buf_free(&val);
                        bad = 1;
                        break;
                    }
                    if (b64_candidate(val.data ? val.data : "", val.len)) {
                        Buf dec;
                        buf_init(&dec);
                        if (custom_b64_decode(val.data ? val.data : "", val.len, &dec) && dec.len > 0 &&
                            all_printable_ascii(dec.data, dec.len) &&
                            !(dec.len == val.len && val.data && memcmp(dec.data, val.data, dec.len) == 0)) {
                            succ++;
                        }
                        buf_free(&dec);
                    }
                    buf_free(&val);
                    count++;
                    expect = 0;
                } else {
                    if (!punct_is(&toks[k], ",")) {
                        bad = 1;
                        break;
                    }
                    expect = 1;
                }
            }
            if (bad || count < 2 || (count && expect)) {
                continue;
            }
            if (succ > best_score || (succ == best_score && count > (int)(best_close - best_open))) {
                best_score = succ;
                best_open = i;
                best_close = close;
                found_arr = 1;
                encoded = succ >= 2 && succ * 2 >= count;
            }
        }
        if (!found_arr) {
            free(toks);
            free(fns);
            return 0;
        }
        if (!encoded) {
            size_t nl = fns[best_fn].name_e - fns[best_fn].name_s;
            if (!name_is_obfio(s + fns[best_fn].name_s, nl)) {
                free(toks);
                free(fns);
                return 0;
            }
        }
        {
            size_t k;
            int expect = 1;
            for (k = best_open + 1; k < best_close; k++) {
                if (!expect) {
                    expect = 1;
                    continue;
                }
                {
                    Buf val;
                    Buf dec;
                    int imp = 0;
                    char *keep;
                    size_t keep_n;
                    buf_init(&val);
                    string_value(s, n, &toks[k], &val, &imp);
                    buf_init(&dec);
                    if (encoded && custom_b64_decode(val.data ? val.data : "", val.len, &dec) && dec.len > 0) {
                        keep_n = dec.len;
                        keep = malloc(keep_n + 1);
                        if (!keep) {
                            perror("malloc");
                            exit(1);
                        }
                        memcpy(keep, dec.data, keep_n);
                        keep[keep_n] = '\0';
                    } else {
                        keep_n = val.len;
                        keep = malloc(keep_n + 1);
                        if (!keep) {
                            perror("malloc");
                            exit(1);
                        }
                        if (keep_n) {
                            memcpy(keep, val.data, keep_n);
                        }
                        keep[keep_n] = '\0';
                    }
                    if (nelem + 1 > arr_cap) {
                        size_t nc = arr_cap ? arr_cap * 2 : 8;
                        char **p = realloc(cache, nc * sizeof(char *));
                        size_t *pl = realloc(cache_len, nc * sizeof(size_t));
                        if (!p || !pl) {
                            perror("realloc");
                            exit(1);
                        }
                        cache = p;
                        cache_len = pl;
                        arr_cap = nc;
                    }
                    cache[nelem] = keep;
                    cache_len[nelem] = keep_n;
                    nelem++;
                    buf_free(&dec);
                    buf_free(&val);
                    expect = 0;
                }
            }
        }
    }
    for (i = 0; i < nf; i++) {
        int has_pi = 0;
        int has_sh = 0;
        size_t k;
        for (k = 0; k < nt; k++) {
            if (toks[k].start <= fns[i].brace || toks[k].start >= fns[i].body_end) {
                continue;
            }
            if (ident_is(s, &toks[k], "parseInt")) {
                has_pi = 1;
            }
            if (ident_is(s, &toks[k], "shift")) {
                has_sh = 1;
            }
        }
        if (!(has_pi && has_sh)) {
            continue;
        }
        rotator_present = 1;
        {
            size_t j = fns[i].body_end + 1;
            size_t expr = 0;
            int found_expr = 0;
            double tgt = 0;
            while (j < n && is_ws((unsigned char)s[j])) {
                j++;
            }
            if (j < n && s[j] == ')') {
                j++;
            }
            while (j < n && is_ws((unsigned char)s[j])) {
                j++;
            }
            if (j >= n || s[j] != '(') {
                continue;
            }
            j++;
            while (j < n && is_ws((unsigned char)s[j])) {
                j++;
            }
            if (j >= n || !is_ident_start((unsigned char)s[j])) {
                continue;
            }
            while (j < n && is_ident_cont((unsigned char)s[j])) {
                j++;
            }
            while (j < n && is_ws((unsigned char)s[j])) {
                j++;
            }
            if (j >= n || s[j] != ',') {
                continue;
            }
            j++;
            {
                size_t tpos = j;
                if (!eval_prefix(s, n, &tpos, NULL, NULL, &tgt, NULL)) {
                    continue;
                }
                while (tpos < n && is_ws((unsigned char)s[tpos])) {
                    tpos++;
                }
                if (tpos >= n || s[tpos] != ')') {
                    continue;
                }
                target = tgt;
            }
            for (k = 0; k < nt; k++) {
                if (toks[k].start <= fns[i].brace || toks[k].start >= fns[i].body_end) {
                    continue;
                }
                if (!ident_is(s, &toks[k], "parseInt")) {
                    continue;
                }
                expr = toks[k].start;
                while (expr > fns[i].brace && (is_ws((unsigned char)s[expr - 1]) || s[expr - 1] == '+' ||
                                               s[expr - 1] == '-' || s[expr - 1] == '~')) {
                    expr--;
                }
                found_expr = 1;
                break;
            }
            if (!found_expr) {
                continue;
            }
            expr_at = expr;
            rotator_ok = 1;
            break;
        }
    }

    if (rotator_present && !rotator_ok) {
        goto done_fail;
    }
    ctx.vals = cache;
    ctx.lens = cache_len;
    ctx.n = nelem;
    ctx.offset = offset;
    ctx.rot = 0;
    if (rotator_ok) {
        int found = 0;
        int R;
        for (R = 0; R < (int)nelem; R++) {
            size_t pos = expr_at;
            double val = 0;
            int saw_pi = 0;
            size_t stop;
            ctx.rot = R;
            if (!eval_prefix(s, n, &pos, arr_lookup, &ctx, &val, &saw_pi) || !saw_pi) {
                continue;
            }
            stop = pos;
            while (stop < n && is_ws((unsigned char)s[stop])) {
                stop++;
            }
            if (stop < n && s[stop] != ';' && s[stop] != '=' && s[stop] != ')' && s[stop] != ',') {
                continue;
            }
            if (isfinite(val) && fabs(val - target) < 1e-6) {
                rot = R;
                found = 1;
                break;
            }
        }
        if (!found) {
            goto done_fail;
        }
    }

    {
        size_t name_l = fns[best_fn].name_e - fns[best_fn].name_s;
        ctx.rot = rot;
        for (i = 0; i < nt; i++) {
            size_t close;
            size_t arg_s;
            size_t arg_e;
            double arg = 0;
            long long idx;
            size_t src_i;
            int has_key = 0;
            Buf key;
            Buf result;
            Buf emitted;
            int imp = 0;
            if (toks[i].kind != TK_IDENT || toks[i].end - toks[i].start != name_l ||
                memcmp(s + toks[i].start, s + fns[best_fn].name_s, name_l) != 0) {
                continue;
            }
            if (i > 0 && ident_is(s, &toks[i - 1], "function")) {
                continue;
            }
            if (i + 1 >= nt || !punct_is(&toks[i + 1], "(")) {
                continue;
            }
            close = match_fwd(toks, nt, i + 1);
            if (close >= nt) {
                continue;
            }
            arg_s = toks[i + 1].end;
            arg_e = toks[close].start;
            {
                size_t cpos = arg_s;
                int depth = 0;
                size_t cut = arg_e;
                int in_str = 0;
                char q = 0;
                for (; cpos < arg_e; cpos++) {
                    unsigned char c = (unsigned char)s[cpos];
                    if (in_str) {
                        if (c == '\\' && cpos + 1 < arg_e) {
                            cpos++;
                            continue;
                        }
                        if (c == (unsigned char)q) {
                            in_str = 0;
                        }
                        continue;
                    }
                    if (c == '"' || c == '\'' || c == '`') {
                        in_str = 1;
                        q = (char)c;
                        continue;
                    }
                    if (c == '(' || c == '[' || c == '{') {
                        depth++;
                    } else if (c == ')' || c == ']' || c == '}') {
                        if (depth) {
                            depth--;
                        }
                    } else if (c == ',' && depth == 0) {
                        cut = cpos;
                        has_key = 1;
                        break;
                    }
                }
                if (!eval_span(s + arg_s, cut - arg_s, NULL, NULL, &arg)) {
                    continue;
                }
                buf_init(&key);
                if (has_key) {
                    size_t ks = cut + 1;
                    size_t kend = 0;
                    while (ks < arg_e && is_ws((unsigned char)s[ks])) {
                        ks++;
                    }
                    if (ks >= arg_e || (s[ks] != '"' && s[ks] != '\'' && s[ks] != '`') ||
                        !parse_string_lit(s, n, ks, &key, &imp, &kend) || (imp & STR_TEMPLATE)) {
                        buf_free(&key);
                        continue;
                    }
                }
            }
            if (fabs((arg - offset) - round(arg - offset)) > 1e-6) {
                buf_free(&key);
                continue;
            }
            idx = (long long)llround(arg - offset);
            if (idx < 0 || (size_t)idx >= nelem) {
                buf_free(&key);
                continue;
            }
            src_i = ((size_t)idx + (size_t)rot) % nelem;
            buf_init(&result);
            if (has_key) {
                if (!arr_lookup(&ctx, arg, key.data, key.len, 1, &result)) {
                    buf_free(&result);
                    buf_free(&key);
                    continue;
                }
            } else {
                buf_set(&result, cache[src_i], cache_len[src_i]);
            }
            buf_init(&emitted);
            emit_js_string(&emitted, result.data ? result.data : "", result.len);
            push_edit(&edits, &ne, &ecap, s, toks[i].start, toks[close].end, emitted.data, emitted.len);
            saw = 1;
            buf_free(&emitted);
            buf_free(&result);
            buf_free(&key);
        }
    }

    for (i = 0; i < nelem; i++) {
        free(cache[i]);
    }
    free(cache);
    free(cache_len);
    free(fns);
    free(toks);
    if (!saw) {
        free(edits);
        return 0;
    }
    return finish_edits(src, edits, ne, r, encoded ? "javascript-obfuscator (tableau base64)" : "javascript-obfuscator (tableau de chaînes)");

done_fail:
    for (i = 0; i < nelem; i++) {
        free(cache[i]);
    }
    free(cache);
    free(cache_len);
    free(fns);
    free(toks);
    free(edits);
    return 0;
}

static int only_b64_text(const char *s, size_t n) {
    size_t i;
    size_t sig = 0;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (is_ws(c)) {
            continue;
        }
        sig++;
        if (!((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '+' || c == '/' || c == '=' ||
              c == '-' || c == '_')) {
            return 0;
        }
    }
    return sig >= 8;
}

static int only_hex_text(const char *s, size_t n, size_t *hexlen) {
    size_t i;
    size_t sig = 0;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (is_ws(c)) {
            continue;
        }
        if (hex_nib(c) < 0) {
            return 0;
        }
        sig++;
    }
    *hexlen = sig;
    return sig >= 8 && (sig % 2) == 0;
}

static int percent_whole(const char *s, size_t n, Buf *out) {
    size_t i;
    size_t hits = 0;
    size_t other = 0;
    for (i = 0; i < n; i++) {
        unsigned char c = (unsigned char)s[i];
        if (is_ws(c)) {
            continue;
        }
        if (c == '%' && i + 2 < n && hex_nib((unsigned char)s[i + 1]) >= 0 && hex_nib((unsigned char)s[i + 2]) >= 0) {
            hits++;
            i += 2;
            continue;
        }
        other++;
    }
    if (hits < 4 || other != 0) {
        return 0;
    }
    return percent_decode(s, n, out, 0);
}

static int codeish(const char *s, size_t n) {
    return has_char(s, n, '(') || has_char(s, n, ';') || has_char(s, n, '{') || has_char(s, n, '=');
}

int pass_eval_peel(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    Tx *toks = NULL;
    size_t nt = 0;
    size_t i;
    Edit *edits = NULL;
    size_t ne = 0;
    size_t cap = 0;
    int saw_eval = 0;
    int saw_timer = 0;
    char note[80];
    tokenize(s, n, &toks, &nt);
    for (i = 0; i < nt; i++) {
        int timer = 0;
        size_t open;
        size_t close;
        size_t root;
        size_t start;
        size_t endp;
        Buf arg;
        int imp = 0;
        if (ident_is(s, &toks[i], "eval")) {
            timer = 0;
        } else if (ident_is(s, &toks[i], "setTimeout") || ident_is(s, &toks[i], "setInterval")) {
            timer = 1;
        } else {
            continue;
        }
        if (i > 0 && ident_is(s, &toks[i - 1], "function")) {
            continue;
        }
        if (i + 1 < nt && punct_is(&toks[i + 1], "(") && i + 2 < nt && toks[i + 2].kind == TK_STR) {
            open = i + 1;
            close = match_fwd(toks, nt, open);
            root = chain_start(toks, i);
            if (close >= nt) {
                continue;
            }
            buf_init(&arg);
            if (!string_value(s, n, &toks[i + 2], &arg, &imp) || (imp & STR_TEMPLATE)) {
                buf_free(&arg);
                continue;
            }
            if (timer && !codeish(arg.data ? arg.data : "", arg.len)) {
                buf_free(&arg);
                continue;
            }
            if (i + 3 < nt && toks[i + 3].start < toks[close].start && !punct_is(&toks[i + 3], ",") &&
                toks[i + 3].start != toks[close].start) {
                buf_free(&arg);
                continue;
            }
            push_edit(&edits, &ne, &cap, s, toks[root].start, toks[close].end, arg.data ? arg.data : "", arg.len);
            buf_free(&arg);
            if (timer) {
                saw_timer = 1;
            } else {
                saw_eval = 1;
            }
            continue;
        }
        if (!timer && i + 3 < nt && punct_is(&toks[i + 1], ")") && punct_is(&toks[i + 2], "(") &&
            toks[i + 3].kind == TK_STR) {
            size_t grp = i;
            while (grp > 0 && !punct_is(&toks[grp], "(")) {
                grp--;
            }
            if (!punct_is(&toks[grp], "(") || !punct_is(&toks[i + 1], ")")) {
                continue;
            }
            open = i + 2;
            close = match_fwd(toks, nt, open);
            if (close >= nt || close != open + 2) {
                continue;
            }
            buf_init(&arg);
            if (!string_value(s, n, &toks[open + 1], &arg, &imp) || (imp & STR_TEMPLATE)) {
                buf_free(&arg);
                continue;
            }
            start = toks[grp].start;
            endp = toks[close].end;
            push_edit(&edits, &ne, &cap, s, start, endp, arg.data ? arg.data : "", arg.len);
            buf_free(&arg);
            saw_eval = 1;
        }
    }
    free(toks);
    note[0] = '\0';
    if (saw_eval && saw_timer) {
        snprintf(note, sizeof note, "eval(chaîne) et setTimeout/setInterval(chaîne)");
    } else if (saw_eval) {
        snprintf(note, sizeof note, "eval(chaîne)");
    } else if (saw_timer) {
        snprintf(note, sizeof note, "setTimeout/setInterval(chaîne)");
    }
    return finish_edits(src, edits, ne, r, note[0] ? note : NULL);
}

int pass_whole_file(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    size_t a = 0;
    size_t b = n;
    Buf decoded;
    int imp = 0;
    size_t end = 0;
    while (a < b && is_ws((unsigned char)s[a])) {
        a++;
    }
    while (b > a && is_ws((unsigned char)s[b - 1])) {
        b--;
    }
    if (a >= b) {
        return 0;
    }
    buf_init(&decoded);
    if (parse_string_lit(s, b, a, &decoded, &imp, &end) && end == b && !(imp & STR_TEMPLATE) && decoded.len > 0 &&
        codeish(decoded.data ? decoded.data : "", decoded.len) &&
        (looks_like_text(decoded.data, decoded.len) || (imp & STR_ESCAPED))) {
        if (!(decoded.len == n && s && decoded.data && memcmp(decoded.data, s, n) == 0)) {
            buf_set(src, decoded.data, decoded.len);
            buf_free(&decoded);
            if (r) {
                recipe_add(r, "Chaîne seule déballée");
            }
            return 1;
        }
    }
    buf_clear(&decoded);
    if (only_b64_text(s + a, b - a) && b64_flexible(s + a, b - a, &decoded) && looks_like_text(decoded.data, decoded.len)) {
        buf_set(src, decoded.data, decoded.len);
        buf_free(&decoded);
        if (r) {
            recipe_add(r, "Base64 (fichier entier)");
        }
        return 1;
    }
    buf_clear(&decoded);
    if (percent_whole(s + a, b - a, &decoded) && looks_like_text(decoded.data, decoded.len)) {
        buf_set(src, decoded.data, decoded.len);
        buf_free(&decoded);
        if (r) {
            recipe_add(r, "Encodage pourcent (fichier entier)");
        }
        return 1;
    }
    {
        size_t hexlen = 0;
        Buf compact;
        size_t i;
        buf_init(&compact);
        if (only_hex_text(s + a, b - a, &hexlen)) {
            for (i = a; i < b; i++) {
                if (!is_ws((unsigned char)s[i])) {
                    buf_putc(&compact, s[i]);
                }
            }
            buf_clear(&decoded);
            if (decode_hex_bytes(compact.data, compact.len, &decoded) && all_printable_ascii(decoded.data, decoded.len) &&
                has_nonhex(decoded.data, decoded.len) && looks_like_text(decoded.data, decoded.len)) {
                buf_set(src, decoded.data, decoded.len);
                buf_free(&decoded);
                buf_free(&compact);
                if (r) {
                    recipe_add(r, "Hexadécimal (fichier entier)");
                }
                return 1;
            }
        }
        buf_free(&compact);
    }
    buf_free(&decoded);
    return 0;
}

static int only_charset(const char *s, size_t n, const char *ok) {
    size_t i;
    size_t tot = 0;
    for (i = 0; i < n; i++) {
        if (is_ws((unsigned char)s[i])) {
            continue;
        }
        tot++;
        if (!strchr(ok, s[i])) {
            return 0;
        }
    }
    return tot > 40;
}

int pass_recognize_only(Buf *src, Recipe *r) {
    const char *s = bytes_of(src);
    size_t n = src->len;
    if (only_charset(s, n, "[]()!+")) {
        recipe_add(r, "JSFuck reconnu — décodage non intégré (il faut un interpréteur)");
    }
    if (contains_at(s, n, "$=~[]")) {
        recipe_add(r, "JJEncode reconnu — décodage non intégré (il faut un interpréteur)");
    }
    if (contains_at(s, n, "\xEF\xBD\x9E") || contains_at(s, n, "\xEF\xBE\x9F")) {
        recipe_add(r, "AAEncode reconnu — décodage non intégré (il faut un interpréteur)");
    }
    if (r && !recipe_contains(r, "javascript-obfuscator") && contains_at(s, n, "_0x") && contains_at(s, n, "parseInt") &&
        contains_at(s, n, "shift")) {
        recipe_add(r, "Motif javascript-obfuscator repéré, structure non résolue");
    }
    return 0;
}
