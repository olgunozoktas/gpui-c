import unittest

from analyze_accordion_matrix import SITES, analyze, paint_gate, contrasts, verify_merged
from bench_accordion_matrix import OLD_ADAPTER, cpu_samples, expected_redirect


class Matrix(unittest.TestCase):
    def test_redirect_control(self):
        for site in SITES:
            self.assertEqual(expected_redirect(site, "other"), [True, True])
            self.assertEqual(expected_redirect(site, OLD_ADAPTER),
                             [True, site not in ("j0w0", "j0w1")])

    def test_time_marks(self):
        events = [dict(ts=30+i*4,tts=i*3,name="TimeStamp",pid=1,tid=2,
                       args={"data":{"message":"acc-"+("start" if i%2==0 else "end")}})
                  for i in range(4)]
        self.assertEqual(cpu_samples(events[::-1],2), [[4,3],[4,3]])
        for edit in (dict(pid=2),dict(tid=1),dict(ts=55),dict(tts=-1)):
            with self.assertRaises(ValueError):
                cpu_samples([events[0],dict(events[1],**edit),*events[2:]],2)
        with self.assertRaises(ValueError):
            cpu_samples(events[:-1],2)

    def test_idle_and_parked_counts(self):
        counts = dict(idle=40,idlePaints=0,followUpPaints=0,burstPaints=2,forcedPaints=16)
        window = ["parked",0,1,[],0,8,8]
        runs = [dict(site=s,width=w,counts=[counts]*4,trials=[dict(parked=[window]*24)]*4)
                for s in ("base","candidate") for w in (390,1360)]
        self.assertEqual(len(paint_gate(dict(runs=runs))),4)
        window[4] = 1
        with self.assertRaises(ValueError):
            paint_gate(dict(runs=runs))
        window[4] = 0
        counts["idlePaints"] = 1
        with self.assertRaises(ValueError):
            paint_gate(dict(runs=runs))

    def test_interaction(self):
        self.assertEqual(contrasts([0,3,4,9,10,12])["interaction"],2)

    def test_instrumented_cells(self):
        trials = []
        for i in range(2):
            for width in (390,1360):
                for site in SITES:
                    calls = 7 if site in ("base","j0w0","j0w1") else 0
                    writes = 0 if site=="candidate" else 7
                    rows = [dict(pointer=p,times=[100],dispatch=[60],hash=1,cpu=[[110,90]],
                                 variant="scalar" if width==390 else "simd128",
                                 probes=[[calls,1,writes,20,10,5]]) for p in ("heading","parked")]
                    trials.append(dict(width=width,site=site,session=i,trace=True,
                                       redirect=[True,True],rows=rows))
        data = dict(samples=1,trials=trials,
                    probeKeys=["focusCalls","membershipUs","menuWrites","wasmStepUs","presentUs","syncUs"])
        verify_merged(data)
        with self.assertRaises(ValueError):
            verify_merged(dict(data,trials=trials[1:]))
        trials[-1]["rows"][0]["probes"][0][2] = 7
        with self.assertRaises(ValueError):
            verify_merged(data)

    def test_session_pairing(self):
        trials = []
        for i in range(6):
            for width in (390,1360):
                for site,offset in zip(SITES,(0,3,4,7,10,8),strict=True):
                    samples = [i*101+offset+j for j in range(3)]
                    rows = [dict(pointer=p,times=[x*2 for x in samples],dispatch=samples) for p in ("heading","parked")]
                    trials.append(dict(width=width,site=site,session=i,trace=False,rows=rows))
        data = dict(seed=1,sessions=6,samples=3,trials=trials[::-1])
        for row in analyze(data):
            for effects in row["effects"].values():
                for key,delta in dict(jsOldWasm=4,jsNewWasm=4,wasmOldJs=3,wasmNewJs=3,
                                      historical=7,release=-2).items():
                    if row["stage"]=="times":
                        delta *= 2
                    self.assertEqual(effects[key],dict(delta=delta,low=delta,high=delta))
        pair = dict(data,trials=[t for t in trials if t["site"] in SITES[-2:]])
        for row in analyze(pair,SITES[-2:]):
            d = -4 if row["stage"]=="times" else -2
            self.assertEqual(row["effects"]["median"],{"release":dict(delta=d,low=d,high=d)})
        for invalid in (trials[:-1],trials+[trials[0]],trials[:-1]+[dict(trials[-1],session=9)]):
            with self.assertRaises(ValueError):
                analyze(dict(data,trials=invalid))


if __name__ == "__main__":
    unittest.main()
