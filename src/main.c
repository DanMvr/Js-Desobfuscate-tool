#include "internal.h"

#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void usage(FILE *fp) {
    fprintf(fp,
            "jsdeob — désobfuscation JavaScript automatique, dans l'esprit de CyberChef Magic.\n"
            "\n"
            "Usage :\n"
            "  jsdeob [options] [fichier]\n"
            "\n"
            "Sans fichier, lit l'entrée standard. Le source nettoyé va sur la sortie standard.\n"
            "La recette (ce qui a été reconnu) va sur la sortie d'erreur, pour pouvoir piper le code.\n"
            "\n"
            "Options :\n"
            "  -o fichier     écrire le source nettoyé dans ce fichier\n"
            "  -r N           nombre maximum de tours (défaut 32)\n"
            "  -q             ne pas afficher la recette\n"
            "  --detect       n'afficher que la recette, pas le source\n"
            "  --no-xor       ne pas tenter le XOR mono-octet\n"
            "  --no-obfio     ne pas décoder les tableaux style javascript-obfuscator\n"
            "  --selftest     lancer les tests internes\n"
            "  -h, --help     cette aide\n"
            "\n"
            "Couches reconnues seules : échappements \\\\x \\\\u octaux, identifiants Unicode,\n"
            "String.fromCharCode / fromCodePoint, concaténation, join, atob, decodeURI,\n"
            "decodeURIComponent, unescape, split/reverse/join, hex, entités HTML,\n"
            "XOR mono-octet, packer Dean Edwards, tableau de chaînes (base64 / RC4),\n"
            "eval / setTimeout d'une chaîne, et charge Base64 ou %%XX sur tout le fichier.\n"
            "\n"
            "JSFuck, JJEncode et AAEncode sont signalés : les décoder demande un interpréteur,\n"
            "que cet outil n'embarque pas. Le code n'est jamais exécuté.\n");
}

static int read_all(FILE *fp, Buf *b) {
    char tmp[8192];
    size_t n;
    while ((n = fread(tmp, 1, sizeof tmp, fp)) > 0) {
        if (b->len + n > 64u * 1024u * 1024u) {
            fprintf(stderr, "jsdeob: fichier trop gros (limite 64 Mo)\n");
            return 0;
        }
        buf_append(b, tmp, n);
    }
    if (ferror(fp)) {
        fprintf(stderr, "jsdeob: lecture impossible\n");
        return 0;
    }
    return 1;
}

int main(int argc, char **argv) {
    Options opt;
    Recipe recipe;
    Buf src;
    const char *path = NULL;
    const char *out_path = NULL;
    int detect = 0;
    int i;
    FILE *in;
    FILE *out;

    opt.max_rounds = 32;
    opt.do_obfio = 1;
    opt.do_xor = 1;
    opt.verbose = 1;
    opt.quiet = 0;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--") == 0) {
            if (i + 1 < argc) {
                path = argv[i + 1];
            }
            break;
        }
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            usage(stdout);
            return 0;
        }
        if (strcmp(argv[i], "--selftest") == 0) {
            return jsdeob_selftest() == 0 ? 0 : 1;
        }
        if (strcmp(argv[i], "-q") == 0) {
            opt.quiet = 1;
            continue;
        }
        if (strcmp(argv[i], "--detect") == 0) {
            detect = 1;
            continue;
        }
        if (strcmp(argv[i], "--no-xor") == 0) {
            opt.do_xor = 0;
            continue;
        }
        if (strcmp(argv[i], "--no-obfio") == 0) {
            opt.do_obfio = 0;
            continue;
        }
        if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "jsdeob: -o attend un fichier\n");
                return 1;
            }
            out_path = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "-r") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "jsdeob: -r attend un nombre\n");
                return 1;
            }
            opt.max_rounds = atoi(argv[++i]);
            if (opt.max_rounds < 1) {
                fprintf(stderr, "jsdeob: -r doit être >= 1\n");
                return 1;
            }
            continue;
        }
        if (argv[i][0] == '-' && argv[i][1] != '\0') {
            fprintf(stderr, "jsdeob: option inconnue %s\n", argv[i]);
            usage(stderr);
            return 1;
        }
        if (path) {
            fprintf(stderr, "jsdeob: un seul fichier à la fois\n");
            return 1;
        }
        path = argv[i];
    }

    buf_init(&src);
    recipe_init(&recipe);
    recipe.quiet = opt.quiet;
    recipe.verbose = opt.verbose;

    if (!path || strcmp(path, "-") == 0) {
        in = stdin;
    } else {
        in = fopen(path, "rb");
        if (!in) {
            fprintf(stderr, "jsdeob: impossible d'ouvrir %s (%s)\n", path, strerror(errno));
            return 1;
        }
    }
    if (!read_all(in, &src)) {
        if (in != stdin) {
            fclose(in);
        }
        buf_free(&src);
        return 1;
    }
    if (in != stdin) {
        fclose(in);
    }

    if (deobfuscate(&src, &opt, &recipe) != 0) {
        fprintf(stderr, "jsdeob: échec\n");
        buf_free(&src);
        recipe_free(&recipe);
        return 1;
    }

    if (detect) {
        recipe_print(&recipe, stdout);
    } else {
        if (out_path) {
            out = fopen(out_path, "wb");
            if (!out) {
                fprintf(stderr, "jsdeob: impossible d'écrire %s (%s)\n", out_path, strerror(errno));
                buf_free(&src);
                recipe_free(&recipe);
                return 1;
            }
        } else {
            out = stdout;
        }
        if (src.len && fwrite(src.data, 1, src.len, out) != src.len) {
            fprintf(stderr, "jsdeob: erreur d'écriture\n");
            if (out != stdout) {
                fclose(out);
            }
            buf_free(&src);
            recipe_free(&recipe);
            return 1;
        }
        if (out != stdout) {
            fclose(out);
        }
        if (!opt.quiet) {
            recipe_print(&recipe, stderr);
        }
    }

    buf_free(&src);
    recipe_free(&recipe);
    return 0;
}
