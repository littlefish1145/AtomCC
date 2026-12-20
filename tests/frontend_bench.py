"""Compare compiler speed and peak RSS on fixed native front-end inputs."""
import argparse
from pathlib import Path
import subprocess
import tempfile

# A small native launcher keeps Python's RSS out of wait4's child accounting.
RUNNER = r"""
#define _DEFAULT_SOURCE
#include <stdio.h>
#include <fcntl.h>
#include <sys/resource.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

int main(int argc, char **argv) {
    struct timespec start, end;
    struct rusage usage;
    int status;
    if (argc < 2 || clock_gettime(CLOCK_MONOTONIC, &start)) return 1;
    pid_t pid = fork();
    if (pid < 0) return 1;
    if (!pid) {
        int fd = open("/dev/null", O_WRONLY);
        if (fd < 0 || dup2(fd, 1) < 0) _exit(126);
        close(fd);
        execv(argv[1], argv + 1);
        _exit(127);
    }
    if (wait4(pid, &status, 0, &usage) != pid || status ||
        clock_gettime(CLOCK_MONOTONIC, &end)) return 1;
    double wall = (end.tv_sec-start.tv_sec)*1000.0 + (end.tv_nsec-start.tv_nsec)/1e6;
    double cpu = (usage.ru_utime.tv_sec+usage.ru_stime.tv_sec)*1000.0
               + (usage.ru_utime.tv_usec+usage.ru_stime.tv_usec)/1000.0;
    printf("%.3f %.3f %ld\n", wall, cpu, usage.ru_maxrss);
    return 0;
}
"""


def compare(args, directory):
    launcher = directory / 'measure'
    subprocess.run(['cc', '-O2', '-x', 'c', '-o', launcher, '-'],
                   input=RUNNER, text=True, check=True)
    tiny = directory / 'tiny.c'
    tiny.write_text('int main(void){return 0;}\n')
    unicode = directory / 'unicode.c'
    unicode.write_text('int café;\nint main(void){\n' + 'café++;\n' * 2500 +
                       'return café != 2500;}\n')
    hosted = directory / 'hosted.c'
    hosted.write_text('#include <tgmath.h>\n#include <stdio.h>\n'
                      'int main(void){return sqrt(4.0f)!=2;}\n')
    cases = [('startup', ['--help'], 31), ('tiny', [tiny], 21), ('unicode', [unicode], 21)]
    resource = ['-resource-dir', args.resource_dir] if args.resource_dir else []
    cases.append(('hosted', ['-fhosted', *resource, '-lm', hosted], 9))
    cases.append(('fixed selfhost', ['-I', args.include, '-Oz', args.seed], 7))
    calls = [args.baseline, args.candidate]
    print('Median wall ms, CPU ms, peak RSS KiB (baseline, candidate)')
    for label, flags, count in cases:
        samples = [[], []]
        for i in range(count + 1):
            for j in (i % 2, 1 - i % 2):
                command = [launcher, calls[j], *flags]
                if label != 'startup':
                    command += ['-o', directory / 'out']
                result = subprocess.check_output(command, text=True)
                if i:
                    samples[j].append(tuple(map(float, result.split())))
        medians = [[sorted(column)[len(column) // 2] for column in zip(*rows)]
                   for rows in samples]
        print(f'{label}: {medians}', flush=True)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('baseline', type=Path)
    parser.add_argument('candidate', type=Path)
    parser.add_argument('seed', type=Path, help='fixed source used by both compilers')
    parser.add_argument('-I', dest='include', required=True, help='headers for the fixed seed')
    parser.add_argument('--resource-dir')
    args = parser.parse_args()
    with tempfile.TemporaryDirectory(prefix='frontend-bench-', dir='build') as work:
        compare(args, Path(work))
