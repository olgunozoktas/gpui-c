"""Check matched directory statistics under common session drift."""
import unittest

from bench_directory_pair import STAGES, analyze
from paired_kit import GROUPS, SIDES


class DirectoryPair(unittest.TestCase):
    def test_aggregate_and_validity(self):
        rows = []
        for width,size in GROUPS:
            for i in range(6):
                for side in SIDES:
                    t = 1000*(i+1)
                    metrics = {k:[t]*4 for k in STAGES}
                    metrics["search"] = [t-(50 if side=="candidate" else 0)]*4
                    metrics["combined"] = [2*t+metrics["search"][0]+9]*4
                    rows.append(dict(width=width,size=size,session=i,peak=6,side=side,
                                     metrics=metrics,mountedBytes=5,sortedBytes=6,afterDestroyBytes=1))
        data = dict(trials=rows[::-1],sessions=6,samples=4,seed=1)
        for row in analyze(data):
            self.assertEqual(row["combined"]["ci95"],[-50,-50])
            self.assertEqual(row["search"]["fasterSessions"],6)
            self.assertEqual(row["sort"]["change"],0)
        for bad in (rows[1:], rows+[rows[0]], rows[:-1]+[dict(rows[-1],peak=7)]):
            with self.assertRaises(ValueError):
                analyze(dict(data,trials=bad))
        rows[0]["metrics"]["combined"][0] = 2000
        with self.assertRaises(ValueError):
            analyze(data)


if __name__=="__main__":
    unittest.main()
