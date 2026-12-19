/* Shared storage and Linux I/O. The seed build declares syscall via unistd.h. */
char source[1048576];
long source_size;
char *input_name;
char *physical_name;
long splice_count;
int splice_position[65536];

/* Splicing preserves token adjacency. Count removed newlines separately
 * so line numbers still refer to the original physical source. */
long splices_before(long pos) {
    long low = 0;
    long high = splice_count;
    while (low < high) {
        long mid = (low + high) / 2;
        if (splice_position[mid] <= pos) low = mid + 1;
        else high = mid;
    }
    return low;
}
long input_line;
long input_count;
long input_devices[4096];
long input_inodes[4096];
char *pending_output;

long same_file(long *info, long index) {
    return info[0] == input_devices[index] && info[1] == input_inodes[index];
}

long slen(char *s) {
    long n = 0;
    while (s[n]) n = n + 1;
    return n;
}

long equal(char *a, char *b) {
    while (*a && *a == *b) {
        a = a + 1;
        b = b + 1;
    }
    return *a == *b;
}

void say(long fd, char *s) {
    syscall(1, fd, s, slen(s));
}

void decimal(long fd, long n) {
    char digits[24];
    long i = 24;
    do {
        i = i - 1;
        digits[i] = 48 + n % 10;
        n = n / 10;
    } while (n);
    syscall(1, fd, digits + i, 24 - i);
}

void diagnostic_prefix(void) {
    if (input_name) {
        say(2, input_name);
        say(2, ":");
        decimal(2, input_line);
        say(2, ": ");
    }
    say(2, "atomcc: ");
}

void diagnostic(char *message) {
    diagnostic_prefix();
    say(2, message);
    say(2, "\n");
}

void fail(char *message) {
    if (pending_output) syscall(87, pending_output, 0, 0);
    diagnostic(message);
    syscall(60, 1, 0, 0);
}

long open_input(char *path) {
    long fd = syscall(2, path, 0, 0);
    if (fd < 0) fail("cannot open input");
    return fd;
}

void track_input(long fd) {
    /* Linux x86-64 struct stat starts with st_dev and st_ino. */
    long info[32];
    if (syscall(5, fd, info, 0) < 0) fail("cannot inspect input file");
    if (input_count >= 4096) fail("too many input files");
    input_devices[input_count] = info[0];
    input_inodes[input_count] = info[1];
    input_count = input_count + 1;
}

long read_input(char *path) {
    long fd = open_input(path);
    track_input(fd);
    long start = source_size;
    long n = 1;
    while (n) {
        if (source_size >= 1048575) fail("source capacity exceeded");
        n = syscall(0, fd, source + source_size, 1048575 - source_size);
        if (n < 0) fail("cannot read input");
        source_size = source_size + n;
    }
    syscall(3, fd, 0, 0);
    /* Splice physical lines before recognizing comments or tokens. */
    long r = start;
    long w = start;
    while (r < source_size) {
        if (source[r] == 92) {
            long next = r + 1;
            if (next < source_size && source[next] == 13) next = next + 1;
            if (next < source_size && source[next] == 10) {
                if (splice_count == 65536) fail("line splice capacity exceeded");
                splice_position[splice_count] = w;
                splice_count = splice_count + 1;
                r = next + 1;
                continue;
            }
        }
        source[w] = source[r];
        w = w + 1;
        r = r + 1;
    }
    source_size = w;
    source[source_size] = 0;
    source_size = source_size + 1;
    return start;
}

void write_all(long fd, char *buf, long n) {
    while (n) {
        long count = syscall(1, fd, buf, n);
        if (count <= 0) fail("cannot write output");
        buf = buf + count;
        n = n - count;
    }
}

void prevent_input_overwrite(char *path) {
    long info[32];
    if (syscall(4, path, info, 0) == 0) {
        long i = 0;
        while (i < input_count) {
            if (same_file(info, i)) fail("output path matches an input");
            i = i + 1;
        }
    }
}

long create_output(char *path, char *temp) {
    long len = slen(path);
    if (len > 4060) fail("output path is too long");
    long i = 0;
    while (i < len) {
        temp[i] = path[i];
        i = i + 1;
    }
    char *suffix = ".atomcc-";
    long j = 0;
    while (suffix[j]) {
        temp[i] = suffix[j];
        i = i + 1;
        j = j + 1;
    }
    long pid = syscall(39, 0, 0, 0);
    do {
        temp[i] = '0' + pid % 10;
        i = i + 1;
        pid = pid / 10;
    } while (pid > 0);
    temp[i] = 0;
    long fd = syscall(2, temp, 193, 0777);
    if (fd < 0) fail("cannot create temporary output");
    pending_output = temp;
    return fd;
}
