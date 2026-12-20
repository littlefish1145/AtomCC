"""Run the initial ISO C23 clause matrix without an external C toolchain."""
import argparse
import json
from pathlib import Path
import subprocess
import tempfile

parser = argparse.ArgumentParser()
parser.add_argument('compiler', type=Path)
parser.add_argument('--strict', action='store_true', help='fail for any remaining known gap')
parser.add_argument('--report', type=Path, help='write machine-readable results')
args = parser.parse_args()
compiler = args.compiler.resolve()
matrix = json.loads(Path(__file__).with_name('matrix.json').read_text())
results = []

with tempfile.TemporaryDirectory(prefix='atomcc-c23-') as directory:
    src, exe = Path(directory)/'case.c', Path(directory)/'case'
    for case in matrix['cases']:
        modes = ['-O0', '-Oz'] if case['expect'] == 'run' else ['-Oz']
        for mode in modes:
            src.write_text(case['source']+'\n', encoding='utf-8')
            exe.unlink(missing_ok=True)
            actual_exit = None
            try:
                compiled = subprocess.run([str(compiler), mode, str(src), '-o', str(exe)],
                                          capture_output=True, timeout=60)
                if case['expect'] == 'reject':
                    passed = compiled.returncode == 1 and bool(compiled.stderr.strip()) and not exe.exists()
                    reason = compiled.stderr.decode(errors='replace')
                elif compiled.returncode == 0 and exe.is_file():
                    ran = subprocess.run([str(exe)], capture_output=True, timeout=20)
                    actual_exit = ran.returncode
                    passed = actual_exit == case['exit']
                    reason = f'exit {ran.returncode}'
                else:
                    passed = False
                    reason = compiled.stderr.decode(errors='replace')
                if 'known_gap' in case:
                    status = 'XPASS' if passed else 'FAIL'
                    if not passed and (
                        (compiled.returncode == 1 and case.get('gap_diagnostic') and
                         case['gap_diagnostic'] in reason) or
                        (compiled.returncode == 0 and actual_exit is not None and
                         actual_exit == case.get('gap_exit'))
                    ):
                        status = 'XFAIL'
                else:
                    status = 'PASS' if passed else 'FAIL'
                # Crashes and timeouts are never accepted as known gaps.
                if compiled.returncode not in (0, 1):
                    status = 'FAIL'
            except (subprocess.TimeoutExpired, OSError) as error:
                status, reason = 'FAIL', str(error)
            row = dict(id=case['id'], clause=case['clause'], area=case['area'],
                       mode=mode, status=status, detail=reason)
            results.append(row)
            print(f"{status:5} {case['clause']:9} {case['id']} {mode}", flush=True)
            if status in ('FAIL', 'XPASS'):
                print(reason.rstrip(), flush=True)

if args.report:
    args.report.write_text(json.dumps(dict(reference=matrix['reference'], compiler=str(compiler),
                                          results=results), indent=2)+'\n')
failures = sum(r['status'] in ('FAIL', 'XPASS') for r in results)
gaps = sum(r['status'] == 'XFAIL' for r in results)
print(f'{len(results)} checks, {failures} failures, {gaps} known-gap checks')
raise SystemExit(bool(failures or (args.strict and gaps)))
