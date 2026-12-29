import unittest

from analyze_combobox_mount import analyze, STAGES
from bench_combobox_mount import GROUPS, SIDES


class PairedMount(unittest.TestCase):
    def test_matched_sessions(self):
        trials = []
        for w,s in GROUPS:
            for i in range(6):
                for side in SIDES:
                    v = 1000*i + (100 if side=="base" else 80)
                    metrics = {k:[v]*4 for k in STAGES}
                    metrics["combined"] = [2*v+5]*4
                    trials.append(dict(width=w,size=s,session=i,side=side,peak=8,
                                       metrics=metrics,mountedBytes=v,afterDestroyBytes=0))
        data = dict(trials=trials[::-1],sessions=6,samples=4,seed=1)
        for row in analyze(data):
            self.assertEqual(row["mount"]["ci95"],[-20,-20])
            self.assertEqual(row["combined"]["change"],-40)
            self.assertEqual(row["combined"]["fasterSessions"],6)
        for bad in (trials[:-1],trials+[trials[0]],trials[:-1]+[dict(trials[-1],session=9)]):
            with self.assertRaises(ValueError):
                analyze(dict(data,trials=bad))
        trials[0]["metrics"]["combined"][0] = 0
        with self.assertRaises(ValueError):
            analyze(data)


if __name__=="__main__":
    unittest.main()
