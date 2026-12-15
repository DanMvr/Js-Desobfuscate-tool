#include "internal.h"

int deobfuscate(Buf *src, const Options *opt, Recipe *recipe) {
    int round;
    int maxr;
    int used = 0;

    if (!src || !opt) {
        return -1;
    }
    maxr = opt->max_rounds > 0 ? opt->max_rounds : 1;
    if (maxr > 1000) {
        maxr = 1000;
    }
    for (round = 0; round < maxr; round++) {
        int changed = 0;
        changed |= pass_unicode_idents(src, recipe);
        changed |= pass_string_escapes(src, recipe);
        changed |= pass_fromcharcode(src, recipe);
        changed |= pass_join(src, recipe);
        changed |= pass_concat(src, recipe);
        changed |= pass_call_decoders(src, recipe);
        changed |= pass_reverse(src, recipe);
        changed |= pass_hex_strings(src, recipe);
        if (opt->do_xor) {
            changed |= pass_xor(src, recipe);
        }
        changed |= pass_packer(src, recipe);
        if (opt->do_obfio) {
            changed |= pass_obfio(src, recipe);
        }
        changed |= pass_eval_peel(src, recipe);
        changed |= pass_whole_file(src, recipe);
        if (!changed) {
            break;
        }
        used++;
    }
    if (recipe) {
        recipe->rounds = used;
    }
    pass_recognize_only(src, recipe);
    return 0;
}
