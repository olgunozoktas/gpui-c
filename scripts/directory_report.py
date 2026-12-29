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
