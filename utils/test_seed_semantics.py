#!/usr/bin/env python3
"""Verify seed semantics: non-zero pins, 0/omitted auto, deterministic debug mode."""
import argparse
from pathlib import Path
import subprocess
import tempfile

p = argparse.ArgumentParser(description=__doc__)
p.add_argument('--compiler', default='clang++')
p.add_argument('--plugin', required=True, type=Path)
a = p.parse_args()
plugin = str(a.plugin.resolve())
with tempfile.TemporaryDirectory(prefix='seed-semantics-') as d:
    root = Path(d)
    source = root/'input.cpp'
    source.write_text('''extern "C" {
__attribute__((noinline, annotate("obf: mba, bcf")))
unsigned obf_target(unsigned x) { return (x + 13U) ^ (x * 17U); }
}''')

    def run_ir(name, seed_flags):
        out = root/(name + '.ll')
        command = [
            a.compiler, '-std=c++17', '-O1', '-S', '-emit-llvm',
            str(source), '-o', str(out),
            '-Xclang', '-load', '-Xclang', plugin,
            '-fpass-plugin=' + plugin,
            '-mllvm', '-enable-obfuscation', '-mllvm', '-obf-verify',
            *seed_flags,
        ]
        subprocess.run(command, check=True)
        return out.read_text()

    fixed_a1 = run_ir('fixed_a1', ['-mllvm', '-obf-seed=12345'])
    fixed_a2 = run_ir('fixed_a2', ['-mllvm', '-obf-seed=12345'])
    fixed_b = run_ir('fixed_b', ['-mllvm', '-obf-seed=67890'])
    assert fixed_a1 == fixed_a2, 'explicit non-zero seed must be reproducible'
    assert fixed_a1 != fixed_b, 'different non-zero seeds must diverge'

    fixed_a_det = run_ir(
        'fixed_a_det',
        ['-mllvm', '-obf-seed=12345', '-mllvm', '-obf-deterministic'])
    assert fixed_a_det == fixed_a1, 'non-zero seed must take precedence over -obf-deterministic'

    auto_1 = run_ir('auto_1', [])
    auto_2 = run_ir('auto_2', [])
    assert auto_1 != auto_2, 'omitted seed must use fresh entropy per run'

    zero_1 = run_ir('zero_1', ['-mllvm', '-obf-seed=0'])
    zero_2 = run_ir('zero_2', ['-mllvm', '-obf-seed=0'])
    assert zero_1 != zero_2, 'explicit -obf-seed=0 must behave as auto, not fixed zero'

    det_1 = run_ir('det_1', ['-mllvm', '-obf-deterministic'])
    det_2 = run_ir('det_2', ['-mllvm', '-obf-deterministic'])
    assert det_1 == det_2, '-obf-deterministic must derive a stable seed'
    det_zero = run_ir(
        'det_zero',
        ['-mllvm', '-obf-seed=0', '-mllvm', '-obf-deterministic'])
    assert det_zero == det_1, '-obf-seed=0 with -obf-deterministic must match omitted seed'

    print('PASS fixed-reproducible')
    print('PASS fixed-divergence')
    print('PASS fixed-precedence')
    print('PASS auto-random')
    print('PASS explicit-zero-auto')
    print('PASS deterministic-stable')
