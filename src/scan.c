#include "internal.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

int is_ws(unsigned char c) {
    return c == ' ' || c == '\t' || c == '\n' || c == '\r' || c == '\v' || c == '\f';
}

int is_ident_start(unsigned char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || c == '_' || c == '$';
}

int is_ident_cont(unsigned char c) {
    return is_ident_start(c) || (c >= '0' && c <= '9');
}

int is_word_char(unsigned char c) {
    return is_ident_cont(c);
}

int keyword_at(const char *s, size_t n, size_t i, const char *kw) {
    size_t k = strlen(kw);
    if (i + k > n || memcmp(s + i, kw, k) != 0) {
        return 0;
    }
    if (i > 0 && is_ident_cont((unsigned char)s[i - 1])) {
        return 0;
    }
    if (i + k < n && is_ident_cont((unsigned char)s[i + k])) {
        return 0;
    }
    return 1;
}

void skip_ws_comments(const char *s, size_t n, size_t *i) {
    size_t p = *i;
    while (p < n) {
        if (is_ws((unsigned char)s[p])) {
            p++;
            continue;
        }
        if (p + 1 < n && s[p] == '/' && s[p + 1] == '/') {
            p += 2;
            while (p < n && s[p] != '\n') {
                p++;
            }
            continue;
        }
        if (p + 1 < n && s[p] == '/' && s[p + 1] == '*') {
            p += 2;
            while (p + 1 < n && !(s[p] == '*' && s[p + 1] == '/')) {
                p++;
            }
            if (p + 1 < n) {
                p += 2;
            } else {
                p = n;
            }
            continue;
        }
        break;
    }
    *i = p;
}

static int hex_val(int c) {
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

static int interesting_escape(char kind) {
    return !(kind == 'n' || kind == 'r' || kind == 't' || kind == 'b' || kind == 'f' || kind == 'v' ||
             kind == '\\' || kind == '\'' || kind == '"' || kind == '`');
}

int parse_string_lit(const char *s, size_t n, size_t i, Buf *decoded, int *impure, size_t *end) {
    char q;
    int interesting = 0;
    if (i >= n) {
        return 0;
    }
    q = s[i];
    if (q != '\'' && q != '"' && q != '`') {
        return 0;
    }
    int encoded = 0;
    *impure = 0;
    buf_clear(decoded);
    i++;
    while (i < n) {
        unsigned char c = (unsigned char)s[i];
        if (c == (unsigned char)q) {
            *end = i + 1;
            if (interesting || encoded) {
                *impure |= STR_ESCAPED;
            }
            return 1;
        }
        if (c == '\\') {
            int h1, h2, h3, h4;
            if (i + 1 >= n) {
                return 0;
            }
            c = (unsigned char)s[++i];
            if (c == '\n') {
                interesting = 1;
                i++;
                continue;
            }
            if (c == '\r') {
                interesting = 1;
                i++;
                if (i < n && s[i] == '\n') {
                    i++;
                }
                continue;
            }
            if (c == 'x') {
                if (i + 2 >= n) {
                    return 0;
                }
                h1 = hex_val((unsigned char)s[i + 1]);
                h2 = hex_val((unsigned char)s[i + 2]);
                if (h1 < 0 || h2 < 0) {
                    return 0;
                }
                append_utf8(decoded, (uint32_t)((h1 << 4) | h2));
                i += 3;
                encoded = 1;
                continue;
            }
            if (c == 'u') {
                if (i + 1 < n && s[i + 1] == '{') {
                    uint32_t cp = 0;
                    int digits = 0;
                    i += 2;
                    while (i < n && s[i] != '}') {
                        int h = hex_val((unsigned char)s[i]);
                        if (h < 0 || digits >= 6) {
                            return 0;
                        }
                        cp = (cp << 4) | (uint32_t)h;
                        digits++;
                        i++;
                    }
                    if (i >= n || s[i] != '}' || digits == 0 || cp > 0x10FFFF) {
                        return 0;
                    }
                    append_utf8(decoded, cp);
                    i++;
                    encoded = 1;
                    continue;
                }
                if (i + 4 >= n) {
                    return 0;
                }
                h1 = hex_val((unsigned char)s[i + 1]);
                h2 = hex_val((unsigned char)s[i + 2]);
                h3 = hex_val((unsigned char)s[i + 3]);
                h4 = hex_val((unsigned char)s[i + 4]);
                if (h1 < 0 || h2 < 0 || h3 < 0 || h4 < 0) {
                    return 0;
                }
                append_utf8(decoded, (uint32_t)((h1 << 12) | (h2 << 8) | (h3 << 4) | h4));
                i += 5;
                encoded = 1;
                continue;
            }
            if (c >= '0' && c <= '7') {
                int val = c - '0';
                int digits = 1;
                i++;
                while (digits < 3 && i < n && s[i] >= '0' && s[i] <= '7') {
                    val = (val << 3) + (s[i] - '0');
                    digits++;
                    i++;
                }
                if (val > 255) {
                    val &= 255;
                }
                append_utf8(decoded, (uint32_t)val);
                encoded = 1;
                continue;
            }
            if (interesting_escape((char)c) && c != '0') {
                interesting = 1;
            }
            if (c == 'n') {
                buf_putc(decoded, '\n');
            } else if (c == 'r') {
                buf_putc(decoded, '\r');
            } else if (c == 't') {
                buf_putc(decoded, '\t');
            } else if (c == 'b') {
                buf_putc(decoded, '\b');
            } else if (c == 'f') {
                buf_putc(decoded, '\f');
            } else if (c == 'v') {
                buf_putc(decoded, '\v');
            } else             if (c == '0') {
                buf_putc(decoded, '\0');
                encoded = 1;
            } else {
                append_utf8(decoded, c);
            }
            i++;
            continue;
        }
        if (q == '`' && c == '$' && i + 1 < n && s[i + 1] == '{') {
            int depth = 1;
            *impure |= STR_TEMPLATE;
            i += 2;
            while (i < n && depth > 0) {
                if (s[i] == '\'' || s[i] == '"' || s[i] == '`') {
                    Buf ignore;
                    int imp = 0;
                    size_t e = i;
                    buf_init(&ignore);
                    if (parse_string_lit(s, n, i, &ignore, &imp, &e)) {
                        buf_free(&ignore);
                        i = e;
                        continue;
                    }
                    buf_free(&ignore);
                }
                if (s[i] == '{') {
                    depth++;
                } else if (s[i] == '}') {
                    depth--;
                }
                i++;
            }
            continue;
        }
        if (c == '\n' && q != '`') {
            return 0;
        }
        buf_putc(decoded, (char)c);
        i++;
    }
    return 0;
}

int parse_number(const char *s, size_t n, size_t i, double *out, size_t *end) {
    size_t start = i;
    int sign = 1;
    if (i < n && (s[i] == '+' || s[i] == '-')) {
        if (s[i] == '-') {
            sign = -1;
        }
        i++;
    }
    if (i >= n || !isdigit((unsigned char)s[i])) {
        return 0;
    }
    if (s[i] == '0' && i + 1 < n && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
        long long v = 0;
        int digits = 0;
        i += 2;
        while (i < n && hex_val((unsigned char)s[i]) >= 0) {
            v = (v << 4) + hex_val((unsigned char)s[i]);
            digits++;
            i++;
        }
        if (!digits) {
            return 0;
        }
        *out = (double)(sign < 0 ? -v : v);
        *end = i;
        return 1;
    }
    if (s[i] == '0' && i + 1 < n && (s[i + 1] == 'b' || s[i + 1] == 'B')) {
        long long v = 0;
        int digits = 0;
        i += 2;
        while (i < n && (s[i] == '0' || s[i] == '1')) {
            v = (v << 1) + (s[i] - '0');
            digits++;
            i++;
        }
        if (!digits) {
            return 0;
        }
        *out = (double)(sign < 0 ? -v : v);
        *end = i;
        return 1;
    }
    if (s[i] == '0' && i + 1 < n && (s[i + 1] == 'o' || s[i + 1] == 'O')) {
        long long v = 0;
        int digits = 0;
        i += 2;
        while (i < n && s[i] >= '0' && s[i] <= '7') {
            v = (v << 3) + (s[i] - '0');
            digits++;
            i++;
        }
        if (!digits) {
            return 0;
        }
        *out = (double)(sign < 0 ? -v : v);
        *end = i;
        return 1;
    }
    {
        char *stopped = NULL;
        double v;
        size_t avail = n - start;
        size_t take = avail > 128 ? 128 : avail;
        char tmp[129];
        memcpy(tmp, s + start, take);
        tmp[take] = '\0';
        v = strtod(tmp, &stopped);
        if (stopped == tmp) {
            return 0;
        }
        *out = v;
        *end = start + (size_t)(stopped - tmp);
        return 1;
    }
}

int js_tonumber(const char *s, size_t n, double *out) {
    size_t a = 0, b = n;
    int sign = 1;
    while (a < b && is_ws((unsigned char)s[a])) {
        a++;
    }
    while (b > a && is_ws((unsigned char)s[b - 1])) {
        b--;
    }
    if (a == b) {
        *out = 0;
        return 1;
    }
    if (s[a] == '+' || s[a] == '-') {
        if (s[a] == '-') {
            sign = -1;
        }
        a++;
    }
    if (a + 1 < b && s[a] == '0' && (s[a + 1] == 'x' || s[a + 1] == 'X')) {
        long long v = 0;
        size_t i = a + 2;
        int digits = 0;
        if (i >= b) {
            return 0;
        }
        for (; i < b; i++) {
            int h = hex_val((unsigned char)s[i]);
            if (h < 0) {
                return 0;
            }
            v = (v << 4) + h;
            digits++;
        }
        if (!digits) {
            return 0;
        }
        *out = (double)(sign < 0 ? -v : v);
        return 1;
    }
    {
        size_t end = 0;
        double v;
        if (!parse_number(s + a, b - a, 0, &v, &end) || a + end != b) {
            return 0;
        }
        *out = sign < 0 ? -v : v;
        if (sign < 0 && v < 0) {
            *out = v;
        } else if (sign < 0) {
            *out = -v;
        } else {
            *out = v;
        }
        return 1;
    }
}

static int try_regex(const char *s, size_t n, size_t i, size_t *end) {
    size_t p;
    int in_class = 0;
    if (i >= n || s[i] != '/') {
        return 0;
    }
    if (i + 1 < n && (s[i + 1] == '/' || s[i + 1] == '*')) {
        return 0;
    }
    p = i + 1;
    if (p < n && s[p] == '/') {
        return 0;
    }
    while (p < n) {
        unsigned char c = (unsigned char)s[p];
        if (c == '\n') {
            return 0;
        }
        if (c == '\\') {
            if (p + 1 >= n || s[p + 1] == '\n') {
                return 0;
            }
            p += 2;
            continue;
        }
        if (c == '[') {
            in_class = 1;
        } else if (c == ']' && in_class) {
            in_class = 0;
        } else if (c == '/' && !in_class) {
            p++;
            while (p < n && is_ident_cont((unsigned char)s[p])) {
                p++;
            }
            *end = p;
            return 1;
        }
        p++;
    }
    return 0;
}

int lex_token(const char *s, size_t n, size_t i, int prev_value, Tok *tok, int *next_value) {
    unsigned char c;
    if (i >= n) {
        tok->kind = TK_EOF;
        tok->start = i;
        tok->end = i;
        tok->n_punct = 0;
        *next_value = prev_value;
        return 0;
    }
    c = (unsigned char)s[i];
    tok->start = i;
    tok->n_punct = 0;
    tok->punct[0] = '\0';

    if (c == '/' && i + 1 < n && s[i + 1] == '/') {
        i += 2;
        while (i < n && s[i] != '\n') {
            i++;
        }
        tok->kind = TK_COMMENT;
        tok->end = i;
        *next_value = prev_value;
        return 1;
    }
    if (c == '/' && i + 1 < n && s[i + 1] == '*') {
        i += 2;
        while (i + 1 < n && !(s[i] == '*' && s[i + 1] == '/')) {
            i++;
        }
        if (i + 1 < n) {
            i += 2;
        } else {
            i = n;
        }
        tok->kind = TK_COMMENT;
        tok->end = i;
        *next_value = prev_value;
        return 1;
    }
    if (c == '\'' || c == '"' || c == '`') {
        Buf decoded;
        int impure = 0;
        size_t end = i;
        buf_init(&decoded);
        if (!parse_string_lit(s, n, i, &decoded, &impure, &end)) {
            buf_free(&decoded);
            tok->kind = TK_PUNCT;
            tok->punct[0] = (char)c;
            tok->n_punct = 1;
            tok->punct[1] = '\0';
            tok->end = i + 1;
            *next_value = 0;
            return 1;
        }
        buf_free(&decoded);
        tok->kind = TK_STR;
        tok->end = end;
        *next_value = 1;
        return 1;
    }
    if (c == '/' && !prev_value) {
        size_t end = i;
        if (try_regex(s, n, i, &end)) {
            tok->kind = TK_REGEX;
            tok->end = end;
            *next_value = 1;
            return 1;
        }
    }
    if (is_ident_start(c)) {
        static const char *non_values[] = {
            "return", "throw", "case", "else", "do", "typeof", "void", "delete",
            "in", "instanceof", "of", "new", "await", "yield", "debugger",
            "if", "for", "while", "switch", "catch", "with", "function", "class",
            "var", "let", "const", "import", "export", "default", "break",
            "continue", "try", "finally", "extends", NULL
        };
        int k;
        size_t begin = i;
        i++;
        while (i < n && is_ident_cont((unsigned char)s[i])) {
            i++;
        }
        tok->kind = TK_IDENT;
        tok->end = i;
        *next_value = 1;
        for (k = 0; non_values[k]; k++) {
            size_t L = strlen(non_values[k]);
            if (i - begin == L && memcmp(s + begin, non_values[k], L) == 0) {
                *next_value = 0;
                break;
            }
        }
        return 1;
    }
    if (isdigit(c) || (c == '.' && i + 1 < n && isdigit((unsigned char)s[i + 1]))) {
        double dummy;
        size_t end = i;
        if (c != '.' && parse_number(s, n, i, &dummy, &end)) {
            tok->kind = TK_NUM;
            tok->end = end;
            *next_value = 1;
            return 1;
        }
        if (c == '.') {
            char *stop = NULL;
            size_t take = n - i > 128 ? 128 : n - i;
            char tmp[129];
            memcpy(tmp, s + i, take);
            tmp[take] = '\0';
            strtod(tmp, &stop);
            if (stop != tmp) {
                tok->kind = TK_NUM;
                tok->end = i + (size_t)(stop - tmp);
                *next_value = 1;
                return 1;
            }
        }
    }

    {
        static const char *multi[] = {
            ">>>=", "===", "!==", ">>>", ">>=", "<<=", "**=", "&&=", "||=", "?\?=",
            "==", "!=", "<=", ">=", "&&", "||", "??", "++", "--", "+=", "-=", "*=",
            "/=", "%=", "&=", "|=", "^=", "<<", ">>", "=>", "?.", "**", NULL
        };
        int m;
        for (m = 0; multi[m]; m++) {
            size_t k = strlen(multi[m]);
            if (i + k <= n && memcmp(s + i, multi[m], k) == 0) {
                tok->kind = TK_PUNCT;
                memcpy(tok->punct, multi[m], k);
                tok->punct[k] = '\0';
                tok->n_punct = (int)k;
                tok->end = i + k;
                if (strcmp(multi[m], "++") == 0 || strcmp(multi[m], "--") == 0) {
                    *next_value = prev_value ? 1 : 0;
                } else if (strcmp(multi[m], "=>") == 0) {
                    *next_value = 0;
                } else {
                    *next_value = 0;
                }
                return 1;
            }
        }
    }
    tok->kind = TK_PUNCT;
    tok->punct[0] = (char)c;
    tok->punct[1] = '\0';
    tok->n_punct = 1;
    tok->end = i + 1;
    if (c == ')' || c == ']') {
        *next_value = 1;
    } else {
        *next_value = 0;
    }
    return 1;
}

size_t match_brace(const char *s, size_t n, size_t open_brace) {
    size_t i;
    int depth = 1;
    int prev = 0;
    if (open_brace >= n || s[open_brace] != '{') {
        return n;
    }
    i = open_brace + 1;
    while (i < n && depth > 0) {
        Tok tok;
        int next = 0;
        size_t close_at;
        if (is_ws((unsigned char)s[i])) {
            i++;
            continue;
        }
        if (!lex_token(s, n, i, prev, &tok, &next) || tok.end <= i) {
            return n;
        }
        close_at = tok.start;
        if (tok.kind == TK_PUNCT && tok.n_punct == 1 && tok.punct[0] == '{') {
            depth++;
        } else if (tok.kind == TK_PUNCT && tok.n_punct == 1 && tok.punct[0] == '}') {
            depth--;
            if (depth == 0) {
                return close_at;
            }
        }
        prev = next;
        i = tok.end;
    }
    return n;
}

