#ifndef JSDEOB_INTERNAL_H
#define JSDEOB_INTERNAL_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef struct {
    char *data;
    size_t len;
    size_t cap;
} Buf;

void buf_init(Buf *b);
void buf_free(Buf *b);
void buf_clear(Buf *b);
void buf_reserve(Buf *b, size_t need);
void buf_append(Buf *b, const char *s, size_t n);
void buf_puts(Buf *b, const char *s);
void buf_putc(Buf *b, int c);
void buf_set(Buf *b, const char *s, size_t n);

typedef struct {
    size_t start;
    size_t end;
    char *text;
    size_t text_len;
} Edit;

void edits_apply(Buf *src, Edit *edits, size_t n);
void edit_add(Edit **edits, size_t *n, size_t *cap, size_t start, size_t end, const char *text, size_t text_len);
void edits_free(Edit *edits, size_t n);

typedef struct {
    char *text;
} RecipeItem;

typedef struct {
    RecipeItem *items;
    size_t n;
    size_t cap;
    int verbose;
    int quiet;
    int rounds;
} Recipe;

void recipe_init(Recipe *r);
void recipe_free(Recipe *r);
void recipe_add(Recipe *r, const char *name);
int recipe_contains(const Recipe *r, const char *fragment);
void recipe_print(const Recipe *r, FILE *fp);

#define STR_TEMPLATE 1
#define STR_ESCAPED 2

typedef struct {
    int max_rounds;
    int do_obfio;
    int do_xor;
    int verbose;
    int quiet;
} Options;

int deobfuscate(Buf *src, const Options *opt, Recipe *recipe);
int jsdeob_selftest(void);

int is_ws(unsigned char c);
int is_ident_start(unsigned char c);
int is_ident_cont(unsigned char c);
int is_word_char(unsigned char c);

typedef enum {
    TK_EOF = 0,
    TK_IDENT,
    TK_NUM,
    TK_STR,
    TK_COMMENT,
    TK_REGEX,
    TK_PUNCT
} TkKind;

typedef struct {
    TkKind kind;
    size_t start;
    size_t end;
    char punct[6];
    int n_punct;
} Tok;

int lex_token(const char *s, size_t n, size_t i, int prev_value, Tok *tok, int *next_value);

int parse_string_lit(const char *s, size_t n, size_t i, Buf *decoded, int *impure, size_t *end);
int parse_number(const char *s, size_t n, size_t i, double *out, size_t *end);
int js_tonumber(const char *s, size_t n, double *out);
size_t match_brace(const char *s, size_t n, size_t open_brace);
void skip_ws_comments(const char *s, size_t n, size_t *i);
int keyword_at(const char *s, size_t n, size_t i, const char *kw);

void emit_js_string(Buf *out, const char *bytes, size_t len);
void append_utf8(Buf *out, uint32_t cp);

int utf8_decode(const unsigned char *in, size_t n, uint32_t **cps, size_t *cn);
void utf8_encode(const uint32_t *cps, size_t cn, Buf *out);

int custom_b64_decode(const char *in, size_t n, Buf *out);
int std_b64_decode(const char *in, size_t n, Buf *out);
int rc4_apply(const uint32_t *data, size_t dn, const uint32_t *key, size_t kn, Buf *out);
int percent_decode(const char *in, size_t n, Buf *out, int decode_uri_set);
int unescape_js(const char *in, size_t n, Buf *out);

long text_score(const char *s, size_t n);

int pass_whole_file(Buf *src, Recipe *r);
int pass_unicode_idents(Buf *src, Recipe *r);
int pass_string_escapes(Buf *src, Recipe *r);
int pass_fromcharcode(Buf *src, Recipe *r);
int pass_call_decoders(Buf *src, Recipe *r);
int pass_reverse(Buf *src, Recipe *r);
int pass_concat(Buf *src, Recipe *r);
int pass_join(Buf *src, Recipe *r);
int pass_packer(Buf *src, Recipe *r);
int pass_obfio(Buf *src, Recipe *r);
int pass_xor(Buf *src, Recipe *r);
int pass_hex_strings(Buf *src, Recipe *r);
int pass_eval_peel(Buf *src, Recipe *r);
int pass_recognize_only(Buf *src, Recipe *r);

#endif
