#include "atom.h"

int main(int argc, char **argv) {
    long i = 1;
    long files = 0;
    long explicit_output = 0;
    char *output = "a.out";
    while (i < argc) {
        char *arg = argv[i];
        if (arg[0] == '-' && arg[1] == 'I') {
            if (dir_count == 128) fail("too many include directories");
            if (arg[2]) include_dirs[dir_count] = arg + 2;
            else {
                i = i + 1;
                if (i == argc) fail("-I requires a directory");
                include_dirs[dir_count] = argv[i];
            }
            dir_count = dir_count + 1;
        } else if (equal(arg, "-o")) {
            i = i + 1;
            if (i == argc) fail("-o requires an output path");
            output = argv[i];
            explicit_output = 1;
        } else if (equal(arg, "-O0")) optimize = 0;
        else if (equal(arg, "-c")) object_mode = 1;
        else if (equal(arg, "-lc")) libc_mode = 1;
        else if (equal(arg, "-Oz")) optimize = 1;
        else if (equal(arg, "--tokens")) dump_tokens = 1;
        else if (equal(arg, "-E")) dump_tokens = 2;
        else if (equal(arg, "--emit-ir")) dump_ir = 1;
        else if (equal(arg, "--help")) {
            say(1, "Usage: atomcc [-I dir] [-c|-lc] [-O0|-Oz] [-o output] source.c...\n       atomcc [-E|--tokens|--emit-ir] source.c...\n");
            return 0;
        } else if (arg[0] == '-') fail("unknown option");
        else files = files + 1;
        i = i + 1;
    }
    if (dump_ir && (dump_tokens || object_mode || libc_mode || explicit_output))
        fail("--emit-ir cannot be combined with another output mode");
    if (!files) fail("no input files");
    if (dump_tokens && !equal(output, "a.out")) fail("--tokens writes to stdout");
    if (object_mode && dump_tokens) fail("-c cannot be combined with --tokens");
    if (object_mode && !explicit_output) output = "a.o";
    if (libc_mode && (object_mode || dump_tokens)) fail("-lc requires executable output");
    aggregate_size[0] = 32;
    aggregate_align[0] = 16;
    long definitions = predefined_text();
    long definitions_end = source_size - 1;
    pc = object_mode ? 232 : 288;
    if (libc_mode) pc = 400;
    i = 1;
    while (i < argc) {
        if (equal(argv[i], "-o") || equal(argv[i], "-I")) i = i + 1;
        else if (argv[i][0] != '-') {
            if (!dump_tokens && equal(argv[i], output)) fail("output path matches an input");
            macro_count = 0;
            parameter_used = 0;
            predefined_count = 0;
            tu_base = globals;
            tag_count = 0;
            tag_base = 0;
            long clear = 1;
            while (clear <= globals) {
                g_ext_decl[clear] = 0;
                clear = clear + 1;
            }
            cursor = definitions;
            limit = definitions_end;
            space();
            predefined_count = macro_count;
            physical_name = input_name = argv[i];
            scan_line = 1 - splice_count;
            input_line = 1;
            cursor = read_input(argv[i]);
            limit = source_size - 1;
            next();
            if (dump_tokens) {
                while (token) next();
            } else translation_unit();
        }
        i = i + 1;
    }
    if (!dump_tokens && (runtime_needed || decimal_runtime_needed || ckd_runtime_needed || atomic_runtime_needed)) {
        tu_base = globals;
        tag_count = 0;
        tag_base = 0;
        runtime_translation_unit(definitions, definitions_end);
    }
    if (dump_tokens == 2) say(1, "\n");
    input_name = 0;
    if (dump_ir) return 0;
    if (optimize && !dump_tokens) relax_code();
    if (object_mode) write_object(output);
    else if (!dump_tokens) write_elf(output);
    return 0;
}
