"""Offline gallery checks on a clean checkout, with no package installation."""
import copy
import hashlib
import json
import subprocess
import sys
import unittest

from build_docs_site import page_shell, verify_gdi_report, verify_wayland_parity
from component_contract import contracts, generated
from native_catalog_check import HOSTS, check_guide
from platform_guides import PLATFORMS, guide
from performance_charts import catalog_startup
from render_catalog import PREVIEWS, ROOT


class NativeCatalog(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        catalog = json.loads((ROOT / "docs/catalog.json").read_text())
        cls.components = catalog["components"]
        cls.versions = {p.relative_to(PREVIEWS).as_posix(): hashlib.sha256(p.read_bytes()).hexdigest()[:24]
                        for p in PREVIEWS.rglob("*.png")}
        cls.pages = {}
        for slug, data in PLATFORMS.items():
            body = guide(slug, data, cls.components, cls.versions)
            cls.pages[slug] = page_shell(data["name"], data["intro"], f"platforms/{slug}/",
                                         "/gpui-c/", cls.components, "test", catalog["version"], body,
                                         {"scene_id": -1, "native_catalog": True})

    def test_restore_geometry(self):
        data = json.loads((ROOT / "reports/benchmarks/catalog-restore-visibility.json").read_text())
        self.assertEqual(set(data), {"a", "b", "b2", "a2"})
        for visits in data.values():
            self.assertEqual([visit["width"] for visit in visits], [320, 390, 1360])
            for visit, baseline in zip(visits, data["a"]):
                self.assertEqual(len(visit["geometry"]), 9)
                self.assertEqual(visit["geometry"], baseline["geometry"])
                self.assertEqual(visit["initial_requests"], baseline["initial_requests"])
                self.assertEqual(visit["interaction_cls"], 0)
                self.assertFalse(any(t >= visit["interaction_start"] and value and not recent
                                     for t, value, recent in visit["events"]))

    def test_catalog_restore(self):
        from performance_charts import catalog_restore
        data = json.loads((ROOT / "reports/benchmarks/catalog-restore.json").read_text())
        chart = catalog_restore(data)
        for value in ("8.65", "3.00", "9.65", "2.30"):
            self.assertIn(f">{value} ms</span>", chart)
        for invalid in ("css", "order", "missing", "negative", "sum"):
            bad = copy.deepcopy(data)
            rows = bad["runs"][0]["visits"][0]["rows"]
            if invalid == "css":
                bad["css"]["A"] = data["css"]["B"]
            elif invalid == "order":
                bad["runs"][0]["order"] = "BA"
            elif invalid == "missing":
                rows.pop()
            elif invalid == "negative":
                rows[0][0][4] = -1
            else:
                rows[1][1][3] += 1
            with self.assertRaises(ValueError):
                catalog_restore(bad)

    def test_scene_mount_report(self):
        from scene_mount_report import chart, summarize
        report = json.loads((ROOT / "reports/benchmarks/scene-mount.json").read_text())
        self.assertEqual(chart(report).count('class="plot-row"'), 4)
        for target in ("scalar", "simd128"):
            result = summarize(report)[target, "ab"]
            self.assertEqual(len(result["visits"]), 6)
            first = sorted(row[0]/8 for visit in report["targets"][target]["ab"] for row in visit["block_us"])
            self.assertEqual(result["p95"][0], first[136])
        for mutate in (
            lambda t: t["ab"].pop(),
            lambda t: t["aa"][1]["order"].reverse(),
            lambda t: t["bb"][0]["block_us"].pop(),
            lambda t: t["modules"]["a"].update(bytes=0),
            lambda t: t["ab"][0]["block_us"][1].pop(),
        ):
            bad = copy.deepcopy(report)
            mutate(bad["targets"]["simd128"])
            with self.assertRaises(ValueError):
                summarize(bad)

    def test_dashboard_lifecycle(self):
        from lifecycle_report import chart, summarize
        base = ROOT / "reports/benchmarks"
        data = json.loads((base / "dashboard-lifecycle.json").read_text())
        archive = json.loads((base / "opt18-isolated.json").read_text())
        result = summarize(data, archive)
        self.assertEqual(result["simd128", "plain", "ab"]["b"]["p95"], 1987.5)
        self.assertEqual(result["scalar", "split", "ab"]["b"]["reverse"], 1)
        self.assertEqual(result["simd128", "split", "ab"]["b"]["gap_tail"], 2)
        self.assertIn("18 of 20 blocks", chart(data, archive))
        for mutate in (
            lambda t: t["plain"].pop("bb"),
            lambda t: t["modules"].update(a=t["modules"]["b"]),
            lambda t: t["split"]["aa"][0].update(order="ba"),
            lambda t: t["plain"]["ab"][1]["rows"].pop(),
            lambda t: t["split"]["ab"][0]["rows"][0]["a"].pop(),
            lambda t: t["split"]["bb"][2]["rows"][0]["b"].__setitem__(1, 99999999),
            lambda t: t["plain"]["aa"][0].update(quantum_us=0),
        ):
            bad = copy.deepcopy(data)
            mutate(bad["targets"]["simd128"])
            with self.assertRaises(ValueError):
                summarize(bad, archive)

    def test_dashboard_order(self):
        from dashboard_report import opt18_summary
        from performance_charts import opt18
        data = json.loads((ROOT / "reports/benchmarks/opt18-isolated.json").read_text())
        self.assertEqual(opt18(data).count('class="plot-row"'), 12)
        result = opt18_summary(data)
        self.assertEqual(result["scalar"]["active"]["wins"], 7)
        simd = result["simd128"]["active"]
        self.assertAlmostEqual(simd["ratio"], 1.028091, places=6)
        self.assertLess(simd["block_order"][0], 1)
        self.assertGreater(simd["block_order"][1], 1)
        self.assertAlmostEqual(simd["p95"][1], 676041.67, places=2)
        for mutate in (
            lambda d: d.pop("control_a"),
            lambda d: d["control_b"]["modules"].update(a=d["simd128"]["modules"]["a"]),
            lambda d: d["simd128"]["visits"][0]["order"].reverse(),
            lambda d: d["scalar"]["visits"][-1]["rows"].pop(),
            lambda d: d["scalar"]["visits"][0]["rows"][0]["a"].update(idle=float("nan")),
            lambda d: [arm.update(hash=1) for arm in d["scalar"]["visits"][0]["rows"][0].values()],
        ):
            bad = copy.deepcopy(data)
            mutate(bad)
            with self.assertRaises(ValueError):
                opt18_summary(bad)

    def test_field_gallery_budget(self):
        report = json.loads((ROOT / "reports/benchmarks/field-views.json").read_text())
        for theme in ("dark", "light"):
            self.assertEqual(set(report[theme]), HOSTS)
            for host in HOSTS:
                if host in ("macos", "android"):
                    name = "desktop" if host == "macos" else "portable"
                    files = [ROOT / "docs" / f"account-{name}.png"]
                else:
                    names = ("iPhone", "iPad") if host == "ios" else ("email", "password", "errors")
                    files = [ROOT / "docs" / host / f"{key}-{theme}.png" for key in names]
                with self.subTest(host=host, theme=theme):
                    self.assertEqual(report[theme][host], {
                        "cold_png_gets": len(files),
                        "cold_png_bytes": sum(path.stat().st_size for path in files),
                        "revisit_gets": 0,
                    })

    def test_saved_identity(self):
        from performance_charts import saved_identity
        data = json.loads((ROOT / "reports/benchmarks/saved-identity.json").read_text())
        html = saved_identity(data)
        for size in ("empty", "twelve"):
            self.assertEqual(html.count(f'data-gpui-id="plot-saved-identity-{size}-samples"'), 1)
        for mutation in (
            lambda r: r["open"]["results"]["baseline"]["empty"]["samples_ms"].pop(),
            lambda r: r["open"]["results"]["candidate"]["twelve"]["candidate_first"].update(p95_ms=0),
            lambda r: r["same"]["results"]["candidate"].update(finder_sha256="wrong"),
            lambda r: r["edit"].update(cycles=1),
            lambda r: r["earlier"]["results"]["baseline"]["edit_cycle"].update(median_ms=0),
            lambda r: r["after"]["median_ms"].update(remaining_layout=-1),
        ):
            bad = copy.deepcopy(data)
            mutation(bad)
            with self.assertRaises(ValueError):
                saved_identity(bad)

    def test_wide_redraw(self):
        from wide_redraw_report import chart, summarize
        original, direct = [json.loads((ROOT / f"reports/benchmarks/wide-{name}.json").read_text())
                            for name in ("opt19", "direct")]
        html = chart(original, direct)
        self.assertEqual(html.count('class="plot-row"'), 24)
        for mutation in (
            lambda r: r["runs"].pop(),
            lambda r: r["runs"][2].update(order="AB"),
            lambda r: r["runs"][0]["cases"][0].update(hash=0),
            lambda r: r["runs"][0]["cases"][0]["times"][1].__setitem__(0, False),
            lambda r: r["modules"].update(scalarB=r["modules"]["scalarA"]),
        ):
            bad = copy.deepcopy(direct)
            mutation(bad)
            with self.assertRaises(ValueError):
                summarize(bad, True)
        exact = copy.deepcopy(original)
        for run in exact["runs"]:
            for case in run["cases"]:
                case["times"] = [[1 if tag == "A" else 2 for tag in run["order"]]] * 8
        for paired, controls in summarize(exact, False).values():
            self.assertEqual(paired, [2] * 4)
            self.assertEqual(controls, [1] * 4)

    def test_dashboard_repeat(self):
        from wide_redraw_report import repeat_chart
        data = json.loads((ROOT / "reports/benchmarks/wide-repeat.json").read_text())
        self.assertEqual(repeat_chart(data).count('class="plot-row"'), 4)
        for mutation in (
            lambda r: r["runs"][0].update(order="AB"),
            lambda r: r["runs"][-1]["cases"][0]["times"].pop(),
            lambda r: r["runs"][0]["cases"][0].update(early=0),
            lambda r: r["modules"]["scalarB"].pop(),
        ):
            bad = copy.deepcopy(data)
            mutation(bad)
            with self.assertRaises(ValueError):
                repeat_chart(bad)

    def test_guide_startup(self):
        from performance_charts import guide_startup
        data = json.loads((ROOT / "reports/benchmarks/guide-startup.json").read_text())
        html = guide_startup(data)
        self.assertIn(">12 of 12<", html)
        self.assertIn(">3 of 12<", html)
        self.assertEqual(html.count(">0 of 12<"), 2)
        for mutation in (
            lambda r: r["baseline"]["samples"].pop(),
            lambda r: r["candidate"]["samples"][0]["stages"][0]["boxes"][3].__setitem__(0, 1),
            lambda r: r["candidate"]["samples"][1]["stages"][0].update(target=42),
            lambda r: r["candidate"]["samples"][0].update(cls=1.0),
            lambda r: r["candidate"]["hashes"].update({"platforms/catalog.css": "missing"}),
        ):
            bad = copy.deepcopy(data)
            mutation(bad)
            with self.assertRaises(ValueError):
                guide_startup(bad)

    def test_touch_trace(self):
        report = json.loads((ROOT / "reports/benchmarks/catalog-startup.json").read_text())
        self.assertIn("27 CSS pixels", catalog_startup(report))
        for mutation in (
            lambda r: r["baseline"]["guides"].pop("ios"),
            lambda r: r["baseline"]["guides"]["linux"]["direct"]["events"][0].update(clientY=0),
            lambda r: r["candidate"]["guides"]["android"]["direct"]["events"].pop(),
            lambda r: r["candidate"]["guides"]["macos"]["delayed"]["after"].update(y=0),
            lambda r: r["candidate"]["guides"]["windows"]["direct"].update(viewer=False),
        ):
            bad = copy.deepcopy(report)
            mutation(bad)
            with self.assertRaises(ValueError):
                catalog_startup(bad)

    def test_gdi_report(self):
        report = json.loads((ROOT / "reports/benchmarks/account-gdi.json").read_text())
        verify_gdi_report(ROOT, report)
        for field, value in (("png_sha256", ""), ("linux_sha256", ""), ("system_differences", -1),
                             ("embedded_differences", 1), ("gdi_differences", 1)):
            with self.subTest(field=field), self.assertRaises(ValueError):
                bad = copy.deepcopy(report)
                bad["frames"][0][field] = value
                verify_gdi_report(ROOT, bad)

    def test_wayland_parity(self):
        evidence = json.loads((ROOT / "reports/benchmarks/account-wayland-parity.json").read_text())
        verify_wayland_parity(ROOT, evidence)
        for field, value in (("source_sha256", "0" * 64), ("differing_pixels", 1),
                             ("attempts", 0), ("name", evidence["frames"][1]["name"]),
                             ("rgb_sha256", evidence["frames"][1]["rgb_sha256"])):
            with self.subTest(field=field), self.assertRaises(ValueError):
                bad = copy.deepcopy(evidence)
                bad["frames"][0][field] = value
                verify_wayland_parity(ROOT, bad)

    def test_manifest(self):
        subprocess.run([sys.executable, "-BS", str(ROOT / "scripts/render_catalog.py"), "--check"], check=True)

    def test_agents(self):
        source = (ROOT / "wasm/gpui-c.js").read_text()
        self.assertTrue(generated(source, self.components) == source, "Run scripts/component_contract.py")

    def test_bad_contracts(self):
        items = copy.deepcopy(self.components)
        items[-1]["id"] = items[0]["id"]
        with self.assertRaisesRegex(ValueError, "duplicate component"):
            contracts(items)
        items = copy.deepcopy(self.components)
        for group in ("props", "actions"):
            member = next(c[group][0] for c in items if c.get(group))
            original = member["id"]
            for bad in (True, 1.5, -1, 2**32):
                member["id"] = bad
                with self.assertRaisesRegex(ValueError, "uint32"):
                    contracts(items)
            member["id"] = original

    def test_platforms(self):
        self.assertEqual(HOSTS, self.pages.keys())
        for slug, page in self.pages.items():
            with self.subTest(slug=slug):
                self.assertIn('src="../previews.js"', page)
                self.assertIn('href="../catalog.css"', page)
                self.assertIn('src="../../assets/docs-app.js" async', page)
                self.assertLess(page.index('src="../previews.js"'), page.index('src="../../assets/docs-app.js"'))
                check_guide(page, slug, self.components, self.versions)

    def test_bad_cards(self):
        page = self.pages["android"]

        def url(name):
            return f"../previews/{name}?v={self.versions[name]}"

        first, second = url("light/button.png"), url("light/checkbox.png")
        swapped = page.replace(first, "@swap@").replace(second, first).replace("@swap@", second)
        src = f'src="{url("button.png")}"'
        moved = page.replace(src, "").replace("data-dark=", src + " data-dark=", 1)
        field = page.index(">", page.index('data-native-id="field"')) + 1
        for mutation in (swapped, moved, page + f'<img {src}>',
                         page.replace('data-native-id="button"', 'data-native-id="button" data-light="x" data-dark="y"'),
                         page.replace('width="760" height="320"', 'width="320" height="760"', 1),
                         page.replace('data-gpui-id="native-android-button"', 'data-gpui-id="other"'),
                         page.replace("components/field/#field-android", "components/field/#field-ios"),
                         page.replace('data-native-id="field"', 'data-native-id="button"'),
                         page[:field] + '<img alt="">' + page[field:],
                         page.replace('href="../../components/button/" data-native-id=', 'href="#" data-native-id='),
                         page.replace('data-symbols="', 'data-symbols="wrong ', 1)):
            self.assertNotEqual(mutation, page)
            with self.assertRaises(ValueError):
                check_guide(mutation, "android", self.components, self.versions)

    def test_bad_sources(self):
        page = self.pages["android"]
        start = page.rindex("<button", 0, page.index('data-native-source-filter="wasm"'))
        button = page[start:page.index("</button>", start) + len("</button>")]
        copy_button = button.replace("native-android-source-wasm", "other")
        mutations = {
            "missing source": page.replace('data-native-source="wasm"', "", 1),
            "wrong browser source": page.replace('data-native-source="wasm"', 'data-native-source="native"', 1),
            "wrong native source": page.replace('data-native-source="native"', 'data-native-source="wasm"', 1),
            "missing filter": page.replace(button, ""),
            "duplicate filter": page.replace(button, button + copy_button),
            "wrong ID": page.replace(button, copy_button),
            "wrong group": page.replace('role="group"', 'role="list"'),
            "wrong filter": page.replace('data-native-source-filter="native"', 'data-native-source-filter="other"'),
            "no selection": page.replace('aria-pressed="true"', 'aria-pressed="false"'),
            "two selections": page.replace(button, button.replace('aria-pressed="false"', 'aria-pressed="true"')),
            "outside gallery": page + copy_button,
        }
        for case, mutation in mutations.items():
            with self.subTest(case=case):
                self.assertNotEqual(mutation, page)
                with self.assertRaises(ValueError):
                    check_guide(mutation, "android", self.components, self.versions)

    def test_bad_zoom_actions(self):
        page = self.pages["android"]
        start = page.rindex("<button", 0, page.index('data-native-zoom="button"'))
        zoom = page[start:page.index("</button>", start) + len("</button>")]
        native = page.index("</a>", page.index('data-native-id="x11-platform"')) + len("</a>")
        extra = zoom.replace('zoom="button"', 'zoom="x11-platform"').replace("zoom-button", "zoom-x11-platform")
        mutations = {
            "missing": page.replace(zoom, ""),
            "duplicate": page.replace(zoom, zoom + zoom.replace("zoom-button", "zoom-copy")),
            "nested in link": page.replace("</a>" + zoom, zoom + "</a>"),
            "not a sibling": page.replace(zoom, "<div>" + zoom + "</div>"),
            "wrong card": page.replace('data-native-zoom="button"', 'data-native-zoom="checkbox"'),
            "wrong ID": page.replace("native-android-zoom-button", "other"),
            "wrong label": page.replace("Enlarge Button preview", "Enlarge Checkbox preview"),
            "wrong popup": page.replace('aria-haspopup="dialog"', 'aria-haspopup="menu"'),
            "wrong target": page.replace('aria-controls="native-viewer"', 'aria-controls="missing"'),
            "missing dialog": page.replace('id="native-viewer"', 'id="missing"'),
            "visible without JS": page.replace(zoom, zoom.replace(" hidden", "")),
            "disabled": page.replace(zoom, zoom.replace(" hidden", " hidden disabled")),
            "native-only": page[:native] + extra + page[native:],
            "outside gallery": page + extra,
        }
        for case, mutation in mutations.items():
            with self.subTest(case=case):
                self.assertNotEqual(mutation, page)
                with self.assertRaises(ValueError):
                    check_guide(mutation, "android", self.components, self.versions)


if __name__ == "__main__":
    unittest.main(verbosity=2)
