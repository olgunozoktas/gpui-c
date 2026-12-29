"""Static performance view for the standalone team directory."""


def directory_report(data):
    rows = data["summary"]
    large = [r for r in rows if r["size"]==100000]
    if len(rows)!=6 or len(large)!=2 or data["samples"]!=8:
        raise ValueError("Incomplete directory measurements")
    out = ['''<h2 id="directory">Team directory · six visible rows</h2>
<p>Search, sort and select people across pages in a portable HTML table.
Only the current page is mounted. Sorting and filtering still process the
full list. These measurements cover the browser component.</p>
<figure class="wasm-plot"><figcaption>100,000 members · median time through layout</figcaption>''']
    stages = ("mount","sort","search","miss","page","bulk")
    longest = max(r["metrics"][k+".layout"]["median"] for r in large for k in stages)
    for row in large:
        out.append(f'<div class="plot-group"><strong>{int(row["width"])} px</strong>')
        for key in stages:
            value = row["metrics"][key+".layout"]["median"]
            out.append(f'<div class="plot-row"><span>{key.title()}</span><svg aria-hidden="true" width="100%" height="10">'
                       f'<rect width="{100*value/longest:.3f}%" height="10" rx="3"/></svg><span>{value/1000:.2f} ms</span></div>')
        out.append('</div>')
    out.append('''</figure><div class="scroll-table"><table class="data-tbl">
<caption>Median / p95 in milliseconds and extra heap after sorting</caption>
<thead><tr><th>Width</th><th>Rows</th><th>Mount</th><th>Sort</th><th>Search</th>
<th>Miss</th><th>Page</th><th>Bulk</th><th>MiB</th></tr></thead><tbody>''')
    for row in rows:
        out.append(f'<tr><td>{int(row["width"])} px</td><td>{int(row["size"]):,}</td>')
        for k in stages:
            sample = row["metrics"][k+".layout"]
            out.append(f'<td>{sample["median"]/1000:.2f} / {sample["p95"]/1000:.2f}</td>')
        out.append(f'<td>{row["sortedBytes"]/1048576:.2f}</td></tr>')
    out.append(f'''</tbody></table></div>
<p>Three Chromium sessions, eight samples per size after two warmups.
The test selects five eligible rows, advances one page, sorts duplicate names
and searches for one address and then a missing term. Each action includes
a forced layout read. Input generation, display and network time are excluded.
Heap estimates include JS backing stores after forced collection, with the
original input retained. Large synchronous sorts can block interaction.</p>
<p><a href="../ui/directory.html">Try the directory</a> ·
<a href="../ui/directory.zip">Download example ({int(data["zipBytes"]):,} bytes)</a> ·
<a href="directory.json">Raw trials, heap and transfer sizes</a></p>''')
    return "".join(out)


def directory_pair_report(data):
    """Separate first use from repeated operations in the same paired sessions."""
    rows = data["summary"]
    large = [row for row in rows if row["size"]==100000]
    if len(large)!=2 or len(rows)!=6 or data["sessions"]!=6 or data["samples"]!=4:
        raise ValueError("Incomplete directory comparison")
    out = ['''<h2 id="directory-pair">Team directory · searching after a sort</h2>
<p>The table checks each member in source order, marks matches and reads
the marks in display order. The comparison includes mounting, sorting by
name and searching for one email address. Both versions show the same
six-row page and keep the original order of members with equal names.</p>
<figure class="wasm-plot"><figcaption>100,000 members · median ms through layout</figcaption>''']
    stages = (("Mount to first result","combined"),("Search after sorting","search"))
    for title,key in stages:
        longest = max(max(row[key]["median"]) for row in large)
        for row in large:
            out.append(f'<div class="plot-group"><strong>{title} · {int(row["width"])} px</strong>')
            for label,t in zip(("Previous","Updated"),row[key]["median"],strict=True):
                out.append(f'<div class="plot-row"><span>{label}</span><svg aria-hidden="true" width="100%" height="10">'
                           f'<rect width="{100*t/longest:.3f}%" height="10" rx="3"/></svg><span>{t/1000:.2f} ms</span></div>')
            out.append('</div>')
    out.append('''</figure>
<p>Each operation has its own scale. The combined time is measured directly,
including focus and checks between steps. Each interval estimates the change
in median time using 2,000 paired session resamples. Negative means faster.
An interval spanning zero leaves the direction uncertain.</p>
<div class="scroll-table"><table class="data-tbl"><caption>Mount through first sorted search · ms</caption>
<thead><tr><th>Width</th><th>Members</th><th>Median before → after</th><th>p95 before → after</th>
<th>Change [95% interval]</th><th>Faster sessions</th></tr></thead><tbody>''')

    def timing(sample):
        low,high = sample["ci95"]
        cells = ''.join('<td>'+' → '.join(f'{v/1000:.2f}' for v in sample[k])+'</td>' for k in ("median","p95"))
        return (cells+f'<td>{sample["change"]/1000:+.2f} [{low/1000:+.2f}, {high/1000:+.2f}]</td>'
                f'<td>{int(sample["fasterSessions"])} / 6</td></tr>')

    for row in rows:
        out.append(f'<tr><td>{int(row["width"])} px</td><td>{int(row["size"]):,}</td>'+timing(row["combined"]))
    out.append('''</tbody></table></div>
<details><summary>Individual actions at 100,000 members</summary>
<div class="scroll-table"><table class="data-tbl"><caption>Individual times in ms</caption>
<thead><tr><th>Width</th><th>Action</th><th>Median before → after</th><th>p95 before → after</th>
<th>Change [95% interval]</th><th>Faster sessions</th></tr></thead><tbody>''')
    for key,label in (("mount","Mount"),("sort","Initial sort"),("search","Find one"),
                      ("extend","Extend to no matches"),("backspace","Backspace"),("miss","Unrelated miss"),
                      ("all","All match"),("status","Filter status"),("reverse","Reverse sort"),
                      ("page","Next page"),("bulk","Select page"),("unsorted","Search after reset")):
        for row in large:
            out.append(f'<tr><td>{int(row["width"])} px</td><td>{label}</td>'+timing(row[key]))
    out.append('''</tbody></table></div></details>
<p>Six Chromium sessions, four samples after two warmups per build and size.
Order reverses in the next session. The p95 is sensitive to individual stalls.
Timings end after forced layout and exclude display time.
<a href="directory-pair.json">Sessions, heap estimates and package sizes</a> ·
<a href="#directory">Standalone results</a> · <a href="../ui/directory.html">Try the table</a></p>''')
    return "".join(out)
