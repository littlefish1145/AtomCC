long option_prefix(char *arg, char *prefix) {
    while (*prefix && *arg == *prefix) {
        arg++;
        prefix++;
    }
    return !*prefix;
}

int main(int argc, char **argv) {
    long i = 1;
    long files = 0;
    long explicit_output = 0;
    char *output = "a.out";
    while (i < argc) {
        char *arg = argv[i];
        if (arg[0] == '-' && arg[1] == 'I') {
            if (arg[2]) add_include_dir(arg + 2);
            else {
                if (++i == argc) fail("-I requires a directory");
                add_include_dir(argv[i]);
            }
        } else if (equal(arg, "-resource-dir") || equal(arg, "--sysroot")) {
            if (++i == argc || !argv[i][0]) fail("expected directory after option");
            if (equal(arg, "--sysroot")) sysroot = argv[i];
            else resource_dir = argv[i];
        } else if (option_prefix(arg, "--sysroot=") || option_prefix(arg, "-resource-dir=")) {
            char *dir = arg + (arg[1] == '-' ? 10 : 14);
            if (!*dir) fail("expected directory after option");
            if (arg[1] == '-') sysroot = dir;
            else resource_dir = dir;
        } else if (equal(arg, "-fhosted")) hosted = 1;
        else if (equal(arg, "-ffreestanding")) hosted = 0;
        else if (equal(arg, "-nostdinc")) no_system_includes = 1;
        else if (equal(arg, "-o")) {
            i = i + 1;
            if (i == argc) fail("-o requires an output path");
            output = argv[i];
            explicit_output = 1;
        } else if (equal(arg, "-O0")) optimize = 0;
        else if (equal(arg, "-c")) object_mode = 1;
        else if (equal(arg, "-lc")) libc_mode = 1;
        else if (equal(arg, "-lm")) libc_mode = libm_mode = 1;
        else if (equal(arg, "-Oz")) optimize = 1;
        else if (equal(arg, "--tokens")) dump_tokens = 1;
        else if (equal(arg, "-E")) dump_tokens = 2;
        else if (equal(arg, "--emit-ir")) dump_ir = 1;
        else if (equal(arg, "--help")) {
            say(1, "Usage: atomcc [-I dir] [-c|-lc|-lm] [-O0|-Oz] [-o output] source.c...\n       atomcc [-E|--tokens|--emit-ir] source.c...\n       [-fhosted|-ffreestanding] [-resource-dir dir] [--sysroot dir] [-nostdinc]\n");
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
    if (libc_mode && (object_mode || dump_tokens)) fail("library options require executable output");
    aggregate_size[0] = 32;
    aggregate_align[0] = 16;
    aggregate_size[1] = 24;
    aggregate_align[1] = 8;
    configure_headers();
    long definitions = predefined_text();
    long definitions_end = source_size - 1;
    pc = object_mode ? 232 : 288;
    if (libc_mode) pc = 400;
    i = 1;
    while (i < argc) {
        if (equal(argv[i], "-o") || equal(argv[i], "-I") ||
            equal(argv[i], "-resource-dir") || equal(argv[i], "--sysroot")) i = i + 1;
        else if (argv[i][0] != '-') {
            if (!dump_tokens && equal(argv[i], output)) fail("output path matches an input");
            once_count = 0;
            search_slot = -1;
            macro_count = 0;
            parameter_used = 0;
            predefined_count = 0;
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
    if (!dump_tokens) runtime_translation_unit(definitions, definitions_end);
    if (dump_tokens == 2) say(1, "\n");
    input_name = 0;
    if (dump_ir) return 0;
    if (optimize && !dump_tokens) relax_code();
    if (object_mode) write_object(output);
    else if (!dump_tokens) write_elf(output);
    return 0;
}
