"""Exercise the upstream timing protocol without building the compilers."""
from pathlib import Path
from types import SimpleNamespace
import sys
import tempfile
import unittest

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'bench/js/upstream'))
from run import Case, Run


class WarmTrials(unittest.TestCase):
    def simulate(self, order, batches, bad=None):
        with tempfile.TemporaryDirectory() as work:
            case = Case(dict(suite='suite', name='name', entry='entry.ts'),
                        SimpleNamespace(warmup=1, rounds=3, batches=batches), Path(work))
            case.engine['coil'] = {}
            case.oracle = Run(0, b'partial __aotHarnessTime 1\nlast', b'err')
            tags = []
            def trial(engine, tag):
                tags.append(tag)
                # Two groups with markedly different medians. Pool the
                # samples before taking a median and ignore the first trial.
                times = (800, 7, 8, 9) if tag.endswith('-2') else (900, 1, 2, 7)
                out = b''.join(case.oracle.stdout + b'__aotHarnessTime %d\n' % ms for ms in times)
                if tag == bad:
                    out = out.replace(b'partial', b'wrong', 1)
                return Run(30, out, case.oracle.stderr * 4)
            case.run = trial
            case.measure(order)
            return tags, case.engine

    def test_balanced(self):
        tags, rows = self.simulate(0, 2)
        self.assertEqual(tags, ['node-warm', 'coil', 'coil-2', 'node-warm-2'])
        for engine in ('coil', 'node-warm'):
            self.assertTrue(rows[engine]['verified'])
            self.assertEqual(rows[engine]['warmup_ms'], [900, 800])
            self.assertEqual(rows[engine]['samples_ms'], [1, 2, 7, 7, 8, 9])
            self.assertEqual(rows[engine]['median_ms'], 7)
            self.assertEqual([b['median_ms'] for b in rows[engine]['batches']], [2, 8])
        self.assertEqual(rows['coil']['speedup_vs_node'], 1)
        self.assertEqual([b['position'] for b in rows['coil']['batches']], [2, 1])

    def test_initial_order(self):
        tags, rows = self.simulate(1, 1)
        self.assertEqual(tags, ['coil', 'node-warm'])
        self.assertEqual(rows['node-warm']['median_ms'], 2)

    def test_bad_second_warmup(self):
        tags, rows = self.simulate(1, 3, bad='coil-2')
        self.assertNotIn('coil-3', tags)
        self.assertTrue(rows['node-warm']['verified'])
        self.assertIn('batch 2', rows['coil']['error'])
        self.assertFalse(rows['coil'].get('verified'))
        self.assertNotIn('median_ms', rows['coil'])
        self.assertNotIn('speedup_vs_node', rows['coil'])


if __name__ == '__main__':
    unittest.main()
