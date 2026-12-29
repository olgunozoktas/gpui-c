"""Render a paired comparison of two portable picker exports."""


def mount_report(data):
    cases = data["summary"]
    large = [row for row in cases if row["size"] == 100000]
    if len(cases)!=6 or len(large)!=2:
        raise ValueError("Incomplete picker benchmark")
    out = ['''<h2 id="combobox-mount">Combobox · first interaction</h2>
<p>The first query matches every city. The clock starts before mounting
the picker and stops after focusing the input, filtering the options and
forcing layout. The source list already exists. Eight results enter the DOM.</p>
<figure class="wasm-plot"><figcaption>100,000 options · median time to first results</figcaption>''']
    longest = max(max(row["combined"]["median"]) for row in large)
    for row in large:
        out.append(f'<div class="plot-group"><strong>{int(row["width"])} px</strong>')
        for label,value in zip(("Previous","Updated"),row["combined"]["median"],strict=True):
            out.append(f'<div class="plot-row"><span>{label}</span><svg aria-hidden="true" width="100%" height="10">'
                       f'<rect width="{100*value/longest:.3f}%" height="10" rx="3"/></svg><span>{value/1000:.2f} ms</span></div>')
        out.append('</div>')
    out.append('''</figure><div class="scroll-table"><table class="data-tbl">
<caption>Previous → updated · median ms except where noted</caption>
<thead><tr><th>Width</th><th>Options</th><th>Mount</th><th>First edit</th>
<th>Combined</th><th>Combined p95</th><th>Miss</th><th>Last match</th><th>Heap MiB</th></tr></thead><tbody>''')
    for row in cases:
        out.append(f'<tr><td>{int(row["width"])} px</td><td>{int(row["size"]):,}</td>')
        for key,stat in (("mount","median"),("first","median"),("combined","median"),
                         ("combined","p95"),("miss","median"),("last","median")):
            out.append('<td>'+' → '.join(f'{v/1000:.2f}' for v in row[key][stat])+'</td>')
        out.append('<td>'+' → '.join(f'{v/1048576:.2f}' for v in row["mountedBytes"])+'</td></tr>')
    out.append('''</tbody></table></div>
<p>Each size ran eight times after two warmups in each of eight Chromium sessions.
The combined median includes focus and comes from the complete interaction.
Heap estimates include JS backing stores after forced collection and exclude
the original option list. All times stop before display confirmation.</p>''')
    for row in large:
        result = row["combined"]
        low,high = result["ci95"]
        direction = ("The interval includes zero." if low<=0<=high else
                     "The interval favors the updated build." if high<0 else "The interval favors the previous build.")
        out.append(f'<p><strong>{int(row["width"])} px · 100,000 options</strong> · '
                   f'Combined median change {result["change"]/1000:+.2f} ms '
                   f'(paired 95% interval {low/1000:+.2f} to {high/1000:+.2f} ms). '
                   f'The updated build had a lower median in {int(result["fasterSessions"])} of eight sessions. '
                   f'{direction}</p>')
    out.append('''<p><a href="combobox-mount.json">Paired samples and intervals</a> ·
<a href="#combobox">Filtering and keyboard timings</a> ·
<a href="../ui/combobox.html">Try the example</a></p>''')
    return "".join(out)
