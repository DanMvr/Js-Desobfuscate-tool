#include "internal.h"

#include <stdio.h>
#include <string.h>

static int failures = 0;

static void show(const char *name, const char *expect, const Buf *got) {
    size_t n = got->len;
    if (n > 400) {
        n = 400;
    }
    fprintf(stderr, "ÉCHEC %s\n  attendu : %s\n  obtenu  : %.*s\n", name, expect, (int)n, got->data ? got->data : "");
}

static int run(const char *name, const char *input, const char *expect, int exact) {
    Buf src;
    Recipe recipe;
    Options opt;
    int ok;
    buf_init(&src);
    recipe_init(&recipe);
    buf_set(&src, input, strlen(input));
    opt.max_rounds = 32;
    opt.do_obfio = 1;
    opt.do_xor = 1;
    opt.verbose = 1;
    opt.quiet = 0;
    deobfuscate(&src, &opt, &recipe);
    if (exact) {
        ok = src.data && strcmp(src.data, expect) == 0;
    } else {
        ok = src.data && strstr(src.data, expect) != NULL;
    }
    if (!ok) {
        show(name, expect, &src);
        failures++;
    }
    buf_free(&src);
    recipe_free(&recipe);
    return ok;
}

static int run_recipe(const char *name, const char *input, const char *fragment) {
    Buf src;
    Recipe recipe;
    Options opt;
    int ok;
    buf_init(&src);
    recipe_init(&recipe);
    buf_set(&src, input, strlen(input));
    opt.max_rounds = 32;
    opt.do_obfio = 1;
    opt.do_xor = 1;
    opt.verbose = 1;
    opt.quiet = 0;
    deobfuscate(&src, &opt, &recipe);
    ok = recipe_contains(&recipe, fragment);
    if (!ok) {
        fprintf(stderr, "ÉCHEC %s (recette sans « %s »)\n", name, fragment);
        recipe_print(&recipe, stderr);
        failures++;
    }
    buf_free(&src);
    recipe_free(&recipe);
    return ok;
}

int jsdeob_selftest(void) {
    Buf b;
    char xor_src[256];
    size_t p;
    const char *plain = "alert(1);";
    const unsigned key = 0xFF;
    size_t i;
    const char *clean = "function hello() {\n  return 1 + 2;\n}\n";
    const char *safe =
        "function item(i) {\n"
        "  i = i - 1;\n"
        "  var words = ['alpha', 'beta'];\n"
        "  return words[i];\n"
        "}\n"
        "item(1);\n";
    const char *obf =
        "function _0xarr() {\n"
        "  var _0xa = ['ywXLCNqOmsK=', 'mtiZndu2'];\n"
        "  return _0xa;\n"
        "}\n"
        "function _0xdec(i, k) {\n"
        "  var a = _0xarr();\n"
        "  i = i - 0x0;\n"
        "  var s = a[i];\n"
        "  return s;\n"
        "}\n"
        "(function (b, t) {\n"
        "  var d = _0xdec, a = b();\n"
        "  while (true) {\n"
        "    try {\n"
        "      var n = parseInt(d(0x0)) / 1;\n"
        "      if (n === t) break;\n"
        "      else a.push(a.shift());\n"
        "    } catch (e) {\n"
        "      a.push(a.shift());\n"
        "    }\n"
        "  }\n"
        "})(_0xarr, 123456);\n"
        "var out = _0xdec(0x1);\n";
    const char *plain_arr =
        "function _0xabc(i) {\n"
        "  i = i - 0x1;\n"
        "  var a = ['no', 'yes', 'maybe'];\n"
        "  return a[i];\n"
        "}\n"
        "var z = _0xabc(0x2);\n";

    buf_init(&b);
    if (!std_b64_decode("SGVsbG8=", 8, &b) || !b.data || strcmp(b.data, "Hello") != 0) {
        fprintf(stderr, "ÉCHEC std base64\n");
        failures++;
    }
    if (!custom_b64_decode("sgvSBg8=", 8, &b) || !b.data || strcmp(b.data, "Hello") != 0) {
        fprintf(stderr, "ÉCHEC alphabet javascript-obfuscator sur Hello : %s\n", b.data ? b.data : "");
        failures++;
    }
    if (!custom_b64_decode("ywXLCNqOmsK=", 12, &b) || !b.data || strcmp(b.data, "alert(1)") != 0) {
        fprintf(stderr, "ÉCHEC custom base64 alert(1) : %s\n", b.data ? b.data : "");
        failures++;
    }
    if (!custom_b64_decode("mtiZndu2", 8, &b) || !b.data || strcmp(b.data, "123456") != 0) {
        fprintf(stderr, "ÉCHEC custom base64 123456 : %s\n", b.data ? b.data : "");
        failures++;
    }
    buf_free(&b);

    run("échappements", "var s = \"\\x48\\x65\\x6c\\x6c\\x6f\";", "var s = \"Hello\";", 1);
    run("fromCharCode", "String.fromCharCode(72, 101, 108, 108, 111)", "\"Hello\"", 1);
    run("fromCharCode arith", "String.fromCharCode(70+2, 0x65)", "\"He\"", 1);
    run("fromCharCode tilde", "String.fromCharCode(~-73)", "\"H\"", 1);
    run("fromCharCode crochets", "String[\"fromCharCode\"](72, 105)", "\"Hi\"", 1);
    run("fromCharCode apply", "String.fromCharCode.apply(null, [72, 101])", "\"He\"", 1);
    run("map join", "[72, 101, 108, 108, 111].map(String.fromCharCode).join(\"\")", "\"Hello\"", 1);
    run("join", "[\"H\", \"e\", \"l\", \"l\", \"o\"].join(\"\")", "\"Hello\"", 1);
    run("concat", "\"Hel\" + \"lo\"", "\"Hello\"", 1);
    run("atob", "atob(\"SGVsbG8=\")", "\"Hello\"", 1);
    run("decodeURIComponent", "decodeURIComponent(\"%48%65%6c%6c%6f\")", "\"Hello\"", 1);
    run("unescape", "unescape(\"%48%65%6c%6c%6f\")", "\"Hello\"", 1);
    run("reverse", "\"olleH\".split(\"\").reverse().join(\"\")", "\"Hello\"", 1);
    run("hex chaîne", "var h = \"48656c6c6f\";", "var h = \"Hello\";", 1);
    run("hex laissé", "var h = \"deadbeef\";", "var h = \"deadbeef\";", 1);
    run("entités", "var e = \"&#72;&#101;&#108;&#108;&#111;\";", "var e = \"Hello\";", 1);
    run("eval", "eval(\"1+2\")", "1+2", 1);
    run("eval indirect", "(0,eval)(\"1+2\")", "1+2", 1);
    run("eval groupé", "(eval)(\"1+2\")", "1+2", 1);
    run("setTimeout", "setTimeout(\"alert(1)\", 0)", "alert(1)", 1);
    run("unicode eval", "\\u0065val(\"1+2\")", "1+2", 1);
    run("couches",
        "eval(\"\\x61\\x6c\\x65\\x72\\x74(\\\"He\\\"+String.fromCharCode(108,108)+\\\"o\\\")\")",
        "alert(\"Hello\")", 1);
    run("base64 fichier", "YWxlcnQoMSk=", "alert(1)", 1);
    run("pourcent fichier", "%61%6c%65%72%74%28%31%29", "alert(1)", 1);
    run("chaîne seule", "\"alert(1)\"", "alert(1)", 1);
    run("atob non littéral", "atob(x)", "atob(x)", 1);
    run("eval non littéral", "eval(x)", "eval(x)", 1);
    run("code propre", clean, clean, 1);
    run("fonction ordinaire", safe, safe, 1);
    run("packer",
        "eval(function(p,a,c,k,e,d){p.replace;return p}(\"1 0\",2,2,\"hello|world\".split(\"|\")))",
        "world hello", 1);
    {
        Buf packed;
        buf_init(&packed);
        buf_puts(&packed, "eval(function(p,a,c,k,e,d){p.replace;return p}(\"A\",62,37,\"");
        for (i = 0; i < 36; i++) {
            buf_putc(&packed, '|');
        }
        buf_puts(&packed, "Z\".split(\"|\")))");
        {
            Buf src;
            Recipe recipe;
            Options opt;
            buf_init(&src);
            recipe_init(&recipe);
            buf_set(&src, packed.data, packed.len);
            opt.max_rounds = 32;
            opt.do_obfio = 1;
            opt.do_xor = 1;
            opt.verbose = 0;
            opt.quiet = 1;
            deobfuscate(&src, &opt, &recipe);
            if (!src.data || strcmp(src.data, "Z") != 0) {
                show("packer base 62", "Z", &src);
                failures++;
            }
            buf_free(&src);
            recipe_free(&recipe);
        }
        buf_free(&packed);
    }
    run("obfuscateur rotation", obf, "var out = \"alert(1)\";", 0);
    run("tableau _0x", plain_arr, "var z = \"yes\";", 0);

    p = 0;
    p += (size_t)snprintf(xor_src + p, sizeof xor_src - p, "var s = \"");
    for (i = 0; plain[i]; i++) {
        p += (size_t)snprintf(xor_src + p, sizeof xor_src - p, "\\x%02x", (unsigned char)plain[i] ^ key);
    }
    snprintf(xor_src + p, sizeof xor_src - p, "\";");
    run("xor chaîne", xor_src, "alert(1);", 0);

    run_recipe("recette fromCharCode", "String.fromCharCode(65)", "fromCharCode");
    run_recipe("recette packer",
               "eval(function(p,a,c,k,e,d){p.replace;return p}(\"1 0\",2,2,\"hello|world\".split(\"|\")))",
               "Packer");
    {
        char jsf[80];
        memset(jsf, 0, sizeof jsf);
        for (i = 0; i < 60; i++) {
            jsf[i] = "[]()!+"[i % 6];
        }
        run_recipe("JSFuck", jsf, "JSFuck");
    }

    if (failures) {
        fprintf(stderr, "%d test(s) en échec\n", failures);
        return 1;
    }
    printf("selftest: ok\n");
    return 0;
}
