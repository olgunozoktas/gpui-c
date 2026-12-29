"""Deterministic tests of the sanitized renderer-thread trace reductions."""
import unittest

from bench_dialog_cpu import compare, extract


class DialogTrace(unittest.TestCase):
    def setUp(self):
        self.events = [
            dict(name="TimeStamp", ph="I", pid=4, tid=9, ts=i*10, tts=i*6,
                 args={"data":{"message":"mirror-start" if i%2 == 0 else "mirror-end"}})
            for i in range(16)
        ]

    def test_event_bounds(self):
        for name,tid,start,duration in [
            ("UpdateLayoutTree",9,1,7), ("Layout",9,2,3), ("Layout",7,1,7),
            ("MinorGC",9,4,8), ("MajorGC",9,14,1), ("MajorGC",9,20,10),
        ]:
            self.events.append(dict(name=name,ph="X",pid=4,tid=tid,ts=start,dur=duration))
        self.assertEqual(extract(self.events[::-1],1), [[80,48,1,1,1]])

    def test_broken_pairs(self):
        for field,value in (("tid",10),("pid",6),("tts",-1),("ts",25)):
            with self.subTest(field=field), self.assertRaises(ValueError):
                extract([self.events[0],dict(self.events[1],**{field:value}),*self.events[2:]],1)
        with self.assertRaises(ValueError):
            extract(self.events[:-1],1)

    def test_pairs_preserve_whole_session(self):
        rows = [dict(session=i,width=w,site=s,trace=t,times=[100*i+1+d,100*i+3+d])
                for i in range(6) for w in (390,1360) for t in (True,False)
                for s,d in (("base",0),("candidate",20 if t else -1))]
        with self.assertRaises(ValueError):
            compare(rows[:-1],6)
        self.assertEqual(compare(rows,6),compare(rows[::-1],6))
        for row in compare(rows,6):
            self.assertEqual((row["low"],row["delta"],row["high"]),(-1,-1,-1))


if __name__ == "__main__":
    unittest.main()
