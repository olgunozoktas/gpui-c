"""Validate the archived paired Linux guide trials before charting them."""
import math
from statistics import median


# Pages af972ea (be21c92) and e42dfee (c742e63).
INPUTS = {'A': {'assets/docs-app.js': 'bf02500a1ac48b2d4ab57d5166ffca155a653171c332ae698606db66c6eacbda',
       'platforms/catalog.css': 'b15291bb62c984d6b3cb8ff53e1fd53eeb4688c3c8c98d5f720743b828a72848',
       'platforms/linux/index.html': 'd588283b743bf9b9bea8ba2b730fcc16ea4d03e16ad23c5b5208378311869ba5',
       'platforms/previews.js': '78bf452272ac343cb35eedca6fceb149849ee279cb1adff7d16c4a2e070cf319',
       'platforms/previews/button.png': '58affa2061c5640e96edc0dcd58bd4e4f5bcda68bf4a24f02eb92b8891c1aeb8',
       'platforms/previews/light/button.png': 'c2ad3cab739c3b772348ed59fc205953b893c4743e5db5fa8e4864ff7c6e3ee4'},
 'B': {'assets/docs-app.js': 'bf02500a1ac48b2d4ab57d5166ffca155a653171c332ae698606db66c6eacbda',
       'platforms/catalog.css': '8ba7bc5907682abb8aee3d601660e8dc5faf3182a1e76ac08be7ade55391dbce',
       'platforms/linux/index.html': '6e79473449664bbd8519b82a50cb41304941d544f4babc53c1fc83e20f09f74e',
       'platforms/previews.js': 'ae853940ca36ef52155a7e12acb39c9c98d7b2ff373fc00db3b80d4215925f55',
       'platforms/previews/button.png': '58affa2061c5640e96edc0dcd58bd4e4f5bcda68bf4a24f02eb92b8891c1aeb8',
       'platforms/previews/light/button.png': 'c2ad3cab739c3b772348ed59fc205953b893c4743e5db5fa8e4864ff7c6e3ee4'}}


SHARED = {'assets/styles.css': '728817175223503197fbac9d3a470f339bc17e2e3ddc2b30cce6f49b64b41603',
 'assets/theme.js': 'e76229441c1841176463e64112a4cec7678d8e1e2cb80463bf28470618d005e2'}


def schedule(rounds):
    if rounds < 2 or rounds % 2:
        raise ValueError("Use a positive even round count")
    for index in range(rounds):
        themes = ("light", "dark")
        for theme in (themes if index % 4 in (0, 3) else themes[::-1]):
            yield index, theme, "AB" if index % 2 == 0 else "BA"


METRICS = ("open_layout_ms", "open_decode_ms", "close_sync_ms", "close_event_ms")


def percentile95(values):
    return sorted(values)[math.ceil(.95 * len(values)) - 1]


def validate(report, pilot):
    expected_inputs = INPUTS if pilot else {arm: {**d, **SHARED} for arm, d in INPUTS.items()}
    if (report["sha256"] != expected_inputs or report["viewport"] != {"width": 1280, "height": 800}
            or report["rounds"] != 12 or report["repeats"] != 10):
        raise ValueError("Unexpected viewer comparison inputs")
    for pair, expected in zip(report["pairs"], schedule(12), strict=True):
        if (pair["round"], pair["theme"], pair["order"]) != expected:
            raise ValueError("Unbalanced viewer sequence")
        for arm in "AB":
            validate_trial(pair[arm])


def validate_trial(trial):
    if trial["additional_png_gets"] != 0:
        raise ValueError("Uncached viewer image")
    columns = []
    for key in METRICS:
        metric = trial[key]
        samples = metric["samples"]
        values = [metric["first"], *samples]
        if (len(samples) != 10 or any(type(n) not in (int, float) or
                                      not math.isfinite(n) or n < 0 for n in values)
                or metric["median"] != median(samples) or metric["p95"] != percentile95(samples)):
            raise ValueError("Invalid viewer measurements")
        columns.append(values)
    if any(layout > decode or sync > event for layout, decode, sync, event in zip(*columns)):
        raise ValueError("Inconsistent viewer timer boundaries")


def summary(report, *, pilot=False):
    validate(report, pilot)
    result = {}
    for theme in ("light", "dark"):
        pairs = [pair for pair in report["pairs"] if pair["theme"] == theme]
        result[theme] = {}
        for key in METRICS:
            trials = {arm: [pair[arm][key] for pair in pairs] for arm in "AB"}
            values = {}
            for field in ("first", "median"):
                delta = [b[field] - a[field] for a, b in zip(trials["A"], trials["B"])]
                values[field] = {
                    **{arm: median(t[field] for t in trials[arm]) for arm in "AB"},
                    "paired_delta": median(delta),
                    "faster": sum(d < 0 for d in delta),
                    **{order: median(d for d, pair in zip(delta, pairs) if pair["order"] == order)
                       for order in ("AB", "BA")},
                }
            values["pooled_p95"] = {arm: percentile95([v for t in trials[arm] for v in t["samples"]])
                                    for arm in "AB"}
            result[theme][key] = values
    return result


def factors(data):
    arms = ("GF", "G", "F", "none")
    groups = data["sessions"]
    hashes = data["sha256"]
    if len(groups) != 8 or data["theme"] != "dark" or hashes["GF"] != {**INPUTS["B"], **SHARED}:
        raise ValueError("Unexpected viewer factor study")
    for arm in arms:
        for name, digest in hashes["GF"].items():
            if name.endswith(".html"):
                continue
            changed = (name == "platforms/catalog.css" and "G" not in arm or
                       name == "platforms/previews.js" and "F" not in arm)
            if (hashes[arm][name] != digest) != changed:
                raise ValueError("Unexpected factor asset")
    for i, group in enumerate(groups):
        if list(group) != [arms[(i + offset) % 4] for offset in (0, 1, 3, 2)]:
            raise ValueError("Unexpected factor order")
        for trial in group.values():
            validate_trial(trial)
    return {arm: percentile95([n for group in groups for n in group[arm]["open_decode_ms"]["samples"]])
            for arm in arms}


def wait_summary(report):
    """Summarize post-layout waits. Keep task probes out of primary samples."""
    if (report["sha256"] != {arm: {**hashes, **SHARED} for arm, hashes in INPUTS.items()}
            or report["viewport"] != {"width": 1280, "height": 800}):
        raise ValueError("Unexpected viewer wait inputs")
    plan = [(probe, i, theme, arm) for probe in (False, True)
            for i, theme, order in schedule(4) for arm in order]
    results = {}
    for context, (probe, session, theme, arm) in zip(report["contexts"], plan, strict=True):
        if (context["probe"] is not probe or context["session"] != session
                or context["theme"] != theme or context["arm"] != arm
                or context["additional_png_gets"] != 0 or len(context["cycles"]) != 22):
            raise ValueError("Missing or reordered viewer wait context")
        fields = {"layout", "wait", "task"} if probe else {"layout", "wait"}
        for i, cycle in enumerate(context["cycles"]):
            if cycle["kind"] != ("viewer" if i % 2 == session // 2 else "thumbnail"):
                raise ValueError("Unexpected decode target")
            if set(cycle) != fields | {"kind"} or any(
                    type(cycle[key]) not in (int, float) or not math.isfinite(cycle[key])
                    or cycle[key] < 0 for key in fields):
                raise ValueError("Invalid wait sample")
        for kind in ("viewer", "thumbnail"):
            group = results.setdefault((probe, theme, arm, kind), [])
            samples = [r for r in context["cycles"][2:] if r["kind"] == kind]
            group.append(samples)
    stats = {}
    for label, groups in results.items():
        samples = [sample for group in groups for sample in group]
        stats[label] = {
            "median": median(median(r["wait"] for r in group) for group in groups),
            "p95": percentile95([r["wait"] for r in samples]),
            "slow_waits": [sum(r["wait"] >= 16 for r in group) for group in groups],
            "slow_opens": [sum(r["layout"] + r["wait"] >= 50 for r in group) for group in groups],
        }
        if label[0]:
            stats[label]["task_p95"] = percentile95([r["task"] for r in samples])
            stats[label]["overlap"] = sum(r["wait"] >= 16 and r["task"] >= 16 for r in samples)
    return stats
