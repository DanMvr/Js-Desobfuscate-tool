#include "internal.h"

#include <stdlib.h>
#include <string.h>

void buf_init(Buf *b) {
    b->data = NULL;
    b->len = 0;
    b->cap = 0;
}

void buf_free(Buf *b) {
    free(b->data);
    buf_init(b);
}

void buf_clear(Buf *b) {
    b->len = 0;
    if (b->data && b->cap) {
        b->data[0] = '\0';
    }
}

void buf_reserve(Buf *b, size_t need) {
    size_t want = need + 1;
    size_t cap;
    char *p;
    if (want <= b->cap) {
        return;
    }
    cap = b->cap ? b->cap : 64;
    while (cap < want) {
        if (cap > (SIZE_MAX / 2)) {
            cap = want;
            break;
        }
        cap *= 2;
    }
    p = realloc(b->data, cap);
    if (!p) {
        perror("realloc");
        exit(1);
    }
    b->data = p;
    b->cap = cap;
}

void buf_append(Buf *b, const char *s, size_t n) {
    if (n == 0) {
        buf_reserve(b, b->len);
        if (b->data) {
            b->data[b->len] = '\0';
        }
        return;
    }
    buf_reserve(b, b->len + n);
    memcpy(b->data + b->len, s, n);
    b->len += n;
    b->data[b->len] = '\0';
}

void buf_puts(Buf *b, const char *s) {
    buf_append(b, s, strlen(s));
}

void buf_putc(Buf *b, int c) {
    char ch = (char)c;
    buf_append(b, &ch, 1);
}

void buf_set(Buf *b, const char *s, size_t n) {
    buf_clear(b);
    buf_append(b, s, n);
}

void edits_free(Edit *edits, size_t n) {
    size_t i;
    for (i = 0; i < n; i++) {
        free(edits[i].text);
    }
    free(edits);
}

void edit_add(Edit **edits, size_t *n, size_t *cap, size_t start, size_t end, const char *text, size_t text_len) {
    Edit *e;
    char *copy;
    if (start > end) {
        return;
    }
    if (*n + 1 > *cap) {
        size_t nc = *cap ? *cap * 2 : 16;
        Edit *p = realloc(*edits, nc * sizeof(Edit));
        if (!p) {
            perror("realloc");
            exit(1);
        }
        *edits = p;
        *cap = nc;
    }
    copy = malloc(text_len + 1);
    if (!copy) {
        perror("malloc");
        exit(1);
    }
    if (text_len) {
        memcpy(copy, text, text_len);
    }
    copy[text_len] = '\0';
    e = &(*edits)[*n];
    e->start = start;
    e->end = end;
    e->text = copy;
    e->text_len = text_len;
    (*n)++;
}

static int edit_cmp(const void *a, const void *b) {
    const Edit *ea = a;
    const Edit *eb = b;
    if (ea->start < eb->start) {
        return -1;
    }
    if (ea->start > eb->start) {
        return 1;
    }
    return 0;
}

void edits_apply(Buf *src, Edit *edits, size_t n) {
    Buf out;
    size_t i, cursor;
    if (n == 0) {
        return;
    }
    qsort(edits, n, sizeof(Edit), edit_cmp);
    buf_init(&out);
    cursor = 0;
    for (i = 0; i < n; i++) {
        if (edits[i].start < cursor || edits[i].end > src->len || edits[i].start > edits[i].end) {
            continue;
        }
        buf_append(&out, src->data + cursor, edits[i].start - cursor);
        buf_append(&out, edits[i].text, edits[i].text_len);
        cursor = edits[i].end;
    }
    if (cursor < src->len) {
        buf_append(&out, src->data + cursor, src->len - cursor);
    }
    free(src->data);
    *src = out;
}

void recipe_init(Recipe *r) {
    r->items = NULL;
    r->n = 0;
    r->cap = 0;
    r->verbose = 0;
    r->quiet = 0;
    r->rounds = 0;
}

void recipe_free(Recipe *r) {
    size_t i;
    for (i = 0; i < r->n; i++) {
        free(r->items[i].text);
    }
    free(r->items);
    recipe_init(r);
}

int recipe_contains(const Recipe *r, const char *fragment) {
    size_t i;
    if (!r || !fragment) {
        return 0;
    }
    for (i = 0; i < r->n; i++) {
        if (strstr(r->items[i].text, fragment)) {
            return 1;
        }
    }
    return 0;
}

void recipe_add(Recipe *r, const char *name) {
    char *copy;
    if (!r || !name) {
        return;
    }
    if (r->n + 1 > r->cap) {
        size_t nc = r->cap ? r->cap * 2 : 8;
        RecipeItem *p = realloc(r->items, nc * sizeof(RecipeItem));
        if (!p) {
            perror("realloc");
            exit(1);
        }
        r->items = p;
        r->cap = nc;
    }
    copy = malloc(strlen(name) + 1);
    if (!copy) {
        perror("malloc");
        exit(1);
    }
    memcpy(copy, name, strlen(name) + 1);
    r->items[r->n].text = copy;
    r->n++;
}

void recipe_print(const Recipe *r, FILE *fp) {
    size_t i;
    if (r->rounds > 0) {
        fprintf(fp, "%d tour%s de nettoyage.\n", r->rounds, r->rounds > 1 ? "s" : "");
    }
    if (r->n == 0) {
        fprintf(fp, "Aucun codage reconnu, le source est inchangé.\n");
        return;
    }
    fprintf(fp, "Recette automatique :\n");
    for (i = 0; i < r->n; i++) {
        fprintf(fp, "  %zu. %s\n", i + 1, r->items[i].text);
    }
}
