"""Native platform guide content and navigation. All previews are local assets."""
from html import escape

PLATFORMS = {
    "android": dict(name="Android", kind="Mobile", state="APK built", target="Android 8+ · target 35",
        cpu="arm64-v8a · x86_64", runtime="NDK r27c · JNI", search="apk jni ime talkback phone keyboard",
        intro="Launch GPUI-C for the dashboard or GPUI Account for the offline sign-in form. Both entries use the same C renderer.",
        image="account-portable.png", size=(390,640), alt="Compact sign-in form with two validation errors",
        caption="Portable C render · 390 × 640", proof="Linux reference at phone width. No device capture yet.",
        title="Build the Android package", command="ports/android/build_local.sh\ntests/android_host/check.sh",
        setup="On Linux, set ANDROID_HOME to an SDK with platform 35, Build Tools 35.0.0 and NDK 27.2.12479018. Install CMake, Ninja, a JDK and Python 3. The build expects the verified GSAP-C sources.",
        use='Sign <code>build/android-local/gpui-c-unsigned.apk</code> with a test key before installing it. See the <a href="../../components/field/android-guide.txt">signing and installation guide</a>. Open GPUI Account, tap Email address, use Next for Password and Done to validate. Use synthetic input only.',
        verified='Both architectures passed 16 KB alignment checks. A local test package passed v2 and v3 signature verification. The JNI test uses a real JVM with a simulated surface. The C adapter took a median 69.27 ns per compose, replace and delete cycle on Linux x86-64, excluding JNI and drawing. <a href="ime.json">IME timings</a> · <a href="../../components/field/android-account.json">Focus and edit timings</a>.',
        pending="Verify actual launch, touch, keyboard resizing, TalkBack and rotation on Android. Editing is limited to the end of a field and the portable font repertoire. The form has no authentication service."),
    "ios": dict(name="iOS & iPadOS", kind="Mobile", state="Simulator tested", target="iPhone · iPad",
        cpu="arm64 · Simulator x86_64 / arm64", runtime="UIKit · XCFramework", search="apple swift mobile ipad iphone simulator xcframework uikit",
        intro="Choose the dashboard or try the offline sign-in form. The account example shares its C controls and validation rules with Android.",
        image="platform-tablet.png", size=(1024,768), alt="Light dashboard with navigation, chart and rows in a tablet layout",
        caption="Tablet layout · 1024 × 768", proof="Shared C dashboard rendered headlessly on Linux. Dashboard capture pending. See the account views below.",
        title="Build the XCFramework", command="GPUI_ENABLE_GSAP=OFF bash ports/ios/build_xcframework.sh",
        setup="Use a Mac with Xcode, the iOS and Simulator SDKs, CMake and Ninja. The script builds separate device and simulator slices and checks the Objective-C sample with ARC.",
        use="Start an iPhone or iPad simulator in Xcode. The first command launches the account sample. The second runs synthetic input checks in a separate bundle. For the dashboard, use <code>GpuiAppDelegate.m</code> with <code>examples/animated_dashboard_scene.c</code> instead.",
        extra="bash ports/ios/run_account.sh booted\nbash ports/ios/run_account.sh booted smoke",
        verified="Xcode 16.4 and 26.6 built the arm64 device library and linked both simulator architectures without GSAP. The account form passed on Intel and Apple Silicon with synthetic input. The shared form passed Linux headless tests for cancellation, stale focus, resizing, Turkish text and redacted agent data. The tablet dashboard above also uses the Linux software renderer.",
        pending="Test VoiceOver, keyboard changes, split view and rotation on physical devices. The host uses logical points and supports editing at the end of a field."),
    "macos": dict(name="macOS", kind="Desktop", state="Xcode required", target="Universal 2 · macOS 13+",
        cpu="Apple Silicon · Intel", runtime="AppKit · Core Graphics", search="mac apple appkit cocoa retina universal desktop",
        intro="Build the dashboard as an unsigned Universal 2 sample. Use the AppKit fixture to check keyboard input, window resizing and closure.",
        image="platform-mac.png", size=(800,500), alt="Dark GPUI-C dashboard with expanded sidebar and grouped bars",
        caption="Dashboard · 800 × 500", proof="Portable Linux render of the smoke runner. AppKit capture pending.",
        title="Build on a Mac", command="bash ports/macos/build_universal_app.sh\ndist/macos/GPUI-C.app/Contents/MacOS/gpui-c --platform macos --screenshot macos.ppm",
        setup="Install Xcode, CMake and Ninja. The bundle contains a smoke runner that exits after its frame sequence. Run it from a logged-in desktop.",
        use='Use the commands below to open a temporary test window. The fixture sends synthetic events directly to the view. The interactive account example remains gated on macOS.',
        extra="cmake -S . -B build/appkit -DGPUI_TEST_APPKIT=ON -DCMAKE_BUILD_TYPE=Release\ncmake --build build/appkit --target test_appkit test_macos_keys test_macos_events\nctest --test-dir build/appkit -R 'test_appkit|test_macos' --output-on-failure",
        verified='Portable tests cover Shift+Tab, Option input, shortcut filtering and close delivery under queue pressure. The portable C path measured 25.43 ns per key at the median of batch averages on Linux. <a href="../../components/field/macos-events.json">Raw timings</a>.',
        pending="Build with the Apple SDK. Check actual key dispatch, input methods, Retina coordinates, moving across displays and retained frame memory on a Mac."),
    "windows": dict(name="Windows", kind="Desktop", state="Tested in Wine", target="Windows x64",
        cpu="x86_64", runtime="Win32 · MinGW-w64", search="win32 mingw windows wine exe",
        intro="Try the Win32 account window with keyboard navigation and inline validation. The executable runs in experimental mode.",
        image="account-win32.png", size=(1120,760), alt="Windows account form captured from the Win32 example under Wine",
        caption="Win32 · Wine 10 · 1120 × 760", proof="Captured with Wine and Xvfb on Linux. Native Windows checks pending.",
        title="Cross-compile the example", command="cmake --preset win64-mingw-gsap\ncmake --build --preset win64-mingw-gsap",
        setup="Use the MinGW-w64 toolchain and Ninja with the pinned GSAP-C sources. Copy the executable, its required runtime libraries and the font notice to an isolated Windows test desktop.",
        use="Start in the build output directory. Run the test in a private session because it sends synthetic input to its window.",
        extra="account_app.exe --win32 --smoke\ntest_account_win32.exe\naccount_app.exe --win32",
        verified='In an earlier Wine run, median Tab navigation took 0.81 ms at 390 × 640 and 1.78 ms at 1120 × 760. These measurements include the software window path. <a href="../../components/field/win32.json">Window timings</a>.',
        pending="Verify on physical Windows with multiple DPI settings, Narrator and IME. Check keyboard focus after switching applications."),
    "linux": dict(name="Linux", kind="Desktop", state="Virtual display tested", target="X11 · Wayland",
        cpu="x86_64 · ARM64 via QEMU", runtime="Xlib · xkbcommon", search="x11 wayland ubuntu sway xkbcommon linux",
        intro="Run the account example on X11 or Wayland. Both backends share the same field layout, keyboard controls and validation.",
        image="account-wayland.png", size=(1120,760), alt="GPUI-C validation screen captured in a Wayland session",
        caption="Wayland · Sway · 1120 × 760", proof="Captured on Linux with a headless compositor and software rendering.",
        title="Build the native window", command="cmake --preset release-gsap\ncmake --build --preset release-gsap --target account_app",
        setup="Install CMake, Ninja and a C23 compiler. Provide X11 development headers or Wayland client libraries, protocols and xkbcommon. The GSAP preset requires the verified pinned dependency.",
        use="Run one command in the matching display session. Tab moves forward, Shift+Tab moves back and Enter checks both fields.",
        extra="./build/release-gsap/account_app --light\n./build/release-gsap/account_app --wayland",
        verified='X11 ran under Xvfb and Wayland under Sway with pixman. Median launch through first frame submission and teardown was 32.91 ms on Wayland. <a href="../../components/field/wayland.json">21 launch samples</a>.',
        pending="Check physical display latency and GPU behavior separately. ARM64 rendering was exercised under QEMU. Full input method composition remains unverified."),
}
ICONS = {
    'controls':'M3 7h4 M11 7h10 M3 17h10 M17 17h4 M7 4h4v6H7z M13 14h4v6h-4z',
    'workspace':'M3 4h18v16H3z M3 10h18 M10 10v10',
    'android':'M8 3h8a2 2 0 0 1 2 2v14a2 2 0 0 1-2 2H8a2 2 0 0 1-2-2V5a2 2 0 0 1 2-2 M11 18h2 M10 6h4',
    'ios':'M5 4h14a2 2 0 0 1 2 2v12a2 2 0 0 1-2 2H5a2 2 0 0 1-2-2V6a2 2 0 0 1 2-2 M10 17h4',
    'macos':'M4 5h16v12H4z M2 19h20',
    'windows':'M3 4h8v7H3z M14 4h7v7h-7z M3 14h8v7H3z M14 14h7v7h-7z',
    'linux':'M3 5h18v14H3z M7 9l3 3-3 3 M13 15h4',
    'design':'M3 4h18v16H3z M12 4v16 M7 10l-2 2 2 2 M17 10l2 2-2 2',
    'start':'M3 5q4-2 9 1 5-3 9-1v14q-4-2-9 1-5-3-9-1z M12 6v14',
    'api':'M7 7l-5 5 5 5 M17 7l5 5-5 5 M14 4l-4 16',
    'web':'M3 4h18v16H3z M3 9h18 M6 6.5h1',
    'matrix':'M4 5l8-3 8 3-8 4z M4 11l8 4 8-4 M4 17l8 4 8-4',
    'perf':'M3 17l6-7 4 4 8-10 M15 4h6v6',
}


def icon(slug):
    return f'<svg width="18" height="18" viewBox="0 0 24 24" aria-hidden="true" fill="none" stroke="currentColor" stroke-width="1.65" stroke-linejoin="round" stroke-linecap="round"><path d="{ICONS[slug]}"/></svg>'


def nav(slug, name, route, rp, active):
    current = ' aria-current="page"' if active == route else ''
    return f'<a class="nav-link nav-icon{" active" if current else ""}" data-gpui-id="nav-{slug}" href="{rp}{route}"{current}>{icon(slug)}{escape(name)}</a>'


def links(rp):
    return '<nav class="os-links" aria-label="Platform guides">' + ''.join(
        f'<a href="{rp}platforms/{slug}/">{icon(slug)}{escape(data["name"])}</a>'
        for slug, data in PLATFORMS.items()) + '</nav>'


def snippet(cmd, key):
    label = "Copy build commands" if key == "platform-build" else "Copy run commands"
    return f'''<div class="code-head"><span>Terminal</span><button type="button" class="btn-ghost" data-copy-target="{key}" aria-label="{label}">Copy</button>
<span id="{key}-feedback" class="sr-only" role="status"></span></div>
<pre id="{key}"><code>{escape(cmd)}</code></pre>'''


def themed_image(width, height, dark, alt="", attrs=""):
    # Avoid starting the default download before the saved theme is known.
    image = f'<img loading="lazy" decoding="async" width="{width}" height="{height}" alt="{alt}"'
    return f'{image}{attrs}><noscript>{image} src="{dark}"></noscript>'


def catalog(slug, components, versions):
    groups = {}
    for item in components:
        key = item["id"]
        source = "wasm" if item["browser_capable"] else "native"
        label = "WebAssembly preview" if source == "wasm" else "Native only"
        preview = zoom = ""
        if item["browser_capable"]:
            dark = f"../previews/{key}.png?v={versions[key + '.png']}"
            light = f"../previews/light/{key}.png?v={versions['light/' + key + '.png']}"
            preview = themed_image(760, 320, dark, attrs=f' data-dark="{dark}" data-light="{light}"')
            zoom = (f'<button hidden data-native-zoom="{key}" data-gpui-id="native-{slug}-zoom-{key}" '
                    f'aria-label="Enlarge {escape(item["name"])} preview" aria-haspopup="dialog" '
                    'aria-controls="native-viewer"></button>')
        description = escape(item["summary"])
        if key == "x11-platform":
            description = "Linux X11 window backend. " + ("Requires Xlib." if slug == "linux" else "For Linux hosts only.")
        elif key == "vulkan-renderer":
            description = "Experimental Linux Vulkan backend using libvulkan.so.1. Check driver availability separately."
        elif key == "field":
            description = {
                "android": "Try the offline account form. Android keyboard and TalkBack checks are pending.",
                "linux": "Test validation and keyboard navigation on X11 or Wayland.",
                "windows": "Try the Win32 account example. Window tests ran under Wine.",
                "ios": "The offline account sample uses separate keyboard responders for email and password. Device checks are pending.",
                "macos": "Shared single-line field. The interactive AppKit account demo is gated.",
            }[slug]
        fragment = f"#field-{slug}" if key == "field" else ""
        groups.setdefault(item["category"], []).append(
            f'<div class="native-card"><a href="../../{escape(item["route"])}{fragment}" data-native-id="{key}" data-native-source="{source}" '
            f'data-gpui-id="native-{slug}-{key}" data-symbols="{escape(" ".join(item["symbols"]))}">'
            f'{preview}<small>{label}</small><strong>{escape(item["name"])}</strong><span>{description}</span>'
            f'<code>{escape(item["symbols"][0])}</code></a>{zoom}</div>')
    filters = "".join(
        f'<button type="button" data-native-source-filter="{value}" aria-pressed="{str(value == "all").lower()}" '
        f'data-gpui-id="native-{slug}-source-{value}" data-gpui-component="button" '
        f'data-gpui-part="control" data-gpui-action="click" data-gpui-actions="[&quot;click&quot;]">{name}</button>'
        for value, name in (("all", "All"), ("wasm", "WebAssembly"), ("native", "Native only")))
    content = "".join(f'<section><h3>{escape(name)}</h3><div class="native-grid">{"".join(cards)}</div></section>'
                      for name, cards in groups.items())
    return f"""<section class="native-catalog" id="components" data-gpui-scope="native-{slug}" data-gpui-component="catalog">
<h2>Component reference</h2>
<p>Explore all {len(components)} GPUI-C entries. WebAssembly images show the browser renderer. Native-only entries link to host-specific documentation. Check the host tests above for {escape(PLATFORMS[slug]["name"])} support.</p>
<p>Search by name, category or C symbol. Expand a preview and use the arrow keys to browse matches. Choose 1:1 to pan at full size.</p>
<header hidden><label><span class="sr-only">Filter components</span>
<input type="search" id="native-filter" data-gpui-id="native-{slug}-filter" placeholder="Name or C symbol" maxlength="100" autocomplete="off"></label>
<span role="status" data-gpui-id="native-{slug}-count">{len(components)} entries</span>
<div class="native-sources" role="group" aria-label="Reference type">{filters}</div></header>
{content}</section>
<dialog id="native-viewer" aria-labelledby="viewer-title" data-gpui-scope="native-{slug}-viewer" data-gpui-component="dialog">
<div class="viewer-bar">
<div aria-live="polite" aria-atomic="true"><small>WebAssembly preview · <span id="viewer-count"></span></small>
<strong id="viewer-title"></strong></div>
<button data-viewer-close data-gpui-id="native-{slug}-close" aria-label="Close preview" autofocus>×</button>
</div>
<div class="viewer-frame" tabindex="0" role="region" aria-label="Preview image" data-gpui-id="native-{slug}-frame"></div>
<div class="viewer-bar">
<button data-viewer-prev data-gpui-id="native-{slug}-prev" aria-label="Previous preview">←</button>
<button data-viewer-next data-gpui-id="native-{slug}-next" aria-label="Next preview">→</button>
<button data-viewer-size data-gpui-id="native-{slug}-size" aria-label="Actual size" aria-pressed="false">1:1</button>
<a data-gpui-id="native-{slug}-reference" href="#components">View docs →</a>
</div>
</dialog>"""


def account_sequence(platform, captures):
    def preview(key, title, action):
        w, h, light, dark = captures[key]
        if (w, h) != (390, 640):
            raise ValueError(f"Unexpected desktop dimensions for {key}")
        label = f"Open full-size {platform.title()} form with {title.lower()}"
        return f'''<figure>
<a aria-label="{escape(label)}" data-gpui-id="{platform}-preview-{key}" data-capture-size="{w}x{h}" data-light="{light}" data-dark="{dark}" href="{dark}">
{themed_image(w, h, dark, escape(label))}</a>
<figcaption><strong>{title}</strong><br>{action}</figcaption>
</figure>'''

    return f'''<div class="account-views desktop-views">
{preview("email", "Email focus", "Open the form")}
{preview("password", "Password focus", "Press Tab")}
{preview("errors", "Validation errors", "Press Enter")}
</div>'''


def windows_example(report, captures):
    from statistics import median

    rows = []
    for sample, size in zip(report["timings"], ((390, 640), (1120, 760)), strict=True):
        times = sorted(sample["tab_to_gdi_ns"])
        if ((sample["width"], sample["height"]) != size or sample["warmups"] != 12
                or len(times) != 102 or any(type(ns) is not int or ns <= 0 for ns in times)):
            raise ValueError("Invalid Win32 Tab measurements")
        rows.append(f'<tr><th scope="row">{size[0]} × {size[1]}</th>'
                    f'<td>{median(times)/1e6:.2f} ms</td><td>{times[96]/1e6:.2f} ms</td></tr>')
    differences = sum(frame["system_differences"] for frame in report["frames"])
    return f'''<section id="account" data-gpui-scope="windows-account" data-gpui-component="example">
<h2>Keyboard focus in Win32</h2>
<p>Follow the outline from email to password and back to the first invalid field. Switch themes or
open any image at full size. These are empty forms from a Windows x64 test running under Wine.</p>
{account_sequence("windows", captures)}
<section class="account-parity" data-gpui-component="test-result" data-gpui-id="windows-account-parity" data-result="passed">
<h3>How fonts affect the result</h3>
<dl>
<div><dt>GDI frames matched</dt><dd>6 of 6</dd></div>
<div><dt>Linux · embedded font</dt><dd>0 differences</dd></div>
<div><dt>Linux · system font</dt><dd>{differences:,} differences</dd></div>
</dl>
<p>Every pixel matched the Win32 client area and the Linux X11 build using the same embedded font.
With system fonts enabled, {differences:,} of 1,497,600 pixels differed across the six frames.</p>
<p>For consistent text in these examples, build Linux with <code>-DGPUI_USE_SYSTEM_FONTS=OFF</code>.
The embedded font covers a limited set of characters. Keep the default for broader language support.</p>
<p class="native-proof">Wine {escape(report["wine"])} · Xvfb · 390 × 640 at 1×.
<a data-gpui-id="windows-linux-reference" href="../linux/#account">Compare Linux frames</a></p>
</section>
<h3>Tab to GDI submission</h3>
<p>The <a data-gpui-id="windows-tab-pairs" href="../../performance/#win32-tabs">paired Win32 benchmark</a>
compares sending the full frame with sending only the rows between changes. The table below
shows an earlier full-frame run with GSAP enabled.</p>
<table><thead><tr><th scope="col">Window</th><th scope="col">Median</th><th scope="col">p95</th></tr></thead>
<tbody>{"".join(rows)}</tbody></table>
<p>102 Tab presses per size after 12 warmups. These times cover synthetic input through GDI
submission, excluding pixel verification and monitor refresh. This shared-host run was slower
than the earlier run above. The runs had different background workloads.</p>
<p><a href="account-gdi.json" data-gpui-id="windows-gdi-result">Frame comparisons and raw Tab timings</a></p>
</section>'''


def linux_example(report, captures, parity):
    from statistics import median

    def row(theme):
        runs = report["runsNs"]
        if len(runs) != 3 or any(len(run[theme]) != 32 for run in runs):
            raise ValueError("Expected three X11 runs per theme")
        values = sorted(ns for run in runs for ns in run[theme])
        if not all(type(ns) is int and ns > 0 for ns in values):
            raise ValueError("Invalid X11 timing")
        mid = median(values) / 1000
        tail = values[(len(values) * 95 + 99) // 100 - 1] / 1000
        if report["summary"][theme] != dict(medianUs=mid, p95Us=tail):
            raise ValueError("Stale X11 statistics")
        return f'<tr><th scope="row">{theme.title()}</th><td>{mid/1000:.2f} ms</td><td>{tail/1000:.2f} ms</td></tr>'

    return f'''<section id="account" data-gpui-scope="linux-account" data-gpui-component="example">
<h2>Keyboard focus on X11 and Wayland</h2>
<p>Follow the focus ring through an empty sign-in form. Switch themes to compare the two palettes.
Select a frame to inspect it at full size.</p>
{account_sequence("linux", captures)}
<p>Enter returns focus to the first invalid field. The controls use agent IDs 8301–8303 for email,
password and submit. The two error messages use 8304 and 8305.</p>
<section class="account-parity" data-gpui-component="test-result" data-gpui-id="linux-account-parity" data-result="passed">
<h3>Same pixels on both backends</h3>
<dl>
<div><dt>Frames matched</dt><dd>{len(parity["frames"])} of 6</dd></div>
<div><dt>RGB pixels checked</dt><dd>{len(parity["frames"])*390*640:,}</dd></div>
<div><dt>Different pixels</dt><dd>0</dd></div>
</dl>
<p>Each image above matched the mapped X11 window on Xvfb. We repeated the steps in the Wayland app
and compared the compositor output with the same images in both themes.</p>
<p class="native-proof">Linux x86-64 · 390 × 640 at 1× · Sway {escape(parity["sway"])} with headless pixman.
This checks software rendering at one size. Physical displays and GPU drivers still need testing.
<a data-gpui-id="linux-wayland-result" href="account-wayland-parity.json">Frame hashes and readback attempts</a></p>
</section>
<h3>How long does a focus change take on X11?</h3>
<p>We sent Tab and Shift+Tab alternately and timed each change until the test confirmed every pixel on
the X server. The median is the middle time. The 95th percentile shows how long slower changes took.</p>
<table><thead><tr><th scope="col">Theme</th><th scope="col">Median</th><th scope="col">p95</th></tr></thead>
<tbody>{row("dark")}{row("light")}</tbody></table>
<p>96 samples per theme across three sessions. Timings include synchronization, drawing, polling
and full image comparison. They exclude the physical keyboard and monitor. Dark ran first each time,
so these results cannot isolate the cost of the palette.
<a href="account-x11.json" data-gpui-id="linux-x11-timings">Raw X11 measurements</a></p></section>'''


def ios_example(report, captures):
    def preview(device):
        w, h, light, dark = captures[device]
        family = {"iPhone": "phone", "iPad": "tablet"}.get(device, device)
        label = f"Open full-size {device} sign-in form"
        return f'''<figure>
<a aria-label="{escape(label)}" data-gpui-id="ios-preview-{family}" data-capture-size="{w}x{h}" data-light="{light}" data-dark="{dark}" href="{dark}">
{themed_image(w, h, dark, escape(label))}</a>
<figcaption><strong>{escape(device)}</strong> · {w} × {h}</figcaption>
</figure>'''

    from statistics import median
    timings = {}
    for row in report:
        if row["pairs"] != 2048 or len(row["batch_ns"]) != 101 or min(row["batch_ns"]) <= 0:
            raise ValueError("Unexpected iOS account benchmark")
        timings[row["case"]] = median(row["batch_ns"]) / row["pairs"]
    return f'''<section id="account" data-gpui-scope="ios-account" data-gpui-component="example">
<h2>Offline account form</h2>
<p>Switch the site theme to compare the light and dark forms. Select a preview to see it at full size.</p>
<div class="account-views">
{preview("iPhone")}
{preview("iPad")}
</div>
<p class="native-proof">iPhone 16 Pro and iPad Pro 11-inch (M4) · iOS 18.5 Simulator · Xcode 16.4.
Run 52741544108 captured the empty UIKit views at one pixel per logical point.
Views exclude the keyboard and system bars. They cannot establish Retina sharpness.</p>
<h3>Try an empty submission</h3>
<p>Choose Sign in to reveal both validation messages. Use a sample address, choose Next,
enter eight sample characters and choose Done. The demo never contacts an authentication service.</p>
<p>Agents can activate email, password and submit with IDs 8301–8303. The snapshot omits
entered text. The C model keeps only a character count for the password.</p>
<h3>Simulator results</h3>
<p>Run 52723112263 · Revision <code>5b4924f</code> · GSAP off</p>
<div class="ios-runs">
<section data-gpui-id="ios-arm64" data-gpui-component="test-result" data-result="passed">
<h4>Apple Silicon · arm64</h4>
<p>Xcode 26.6 · Runtime 26.5</p>
<ul><li>iPhone 17 Pro</li><li>iPad Pro 13-inch (M5)</li></ul>
<strong>Both passed</strong></section>
<section data-gpui-id="ios-x86_64" data-gpui-component="test-result" data-result="passed">
<h4>Intel · x86_64</h4>
<p>Xcode 16.4 · Runtime 18.5</p>
<ul><li>iPhone 16 Pro</li><li>iPad Pro 11-inch (M4)</li></ul>
<strong>Both passed</strong></section>
</div>
<p>Each run checks an empty submission, typing and deleting ş, moving to the secure field,
and successful validation. The test checks accessibility metadata while the password field
is populated and after submission. It calls UIKit directly. Physical taps, keyboards and
VoiceOver still need device tests.</p>
<h3>Portable input timings</h3>
<p>In a Linux headless window, inserting and deleting ş took {timings["edit"]:.2f} ns per pair.
Moving to password with Next and activating email again took {timings["focus"]:.2f} ns.
These are medians of 101 batch averages. They exclude UIKit, rendering and keyboard latency.</p>
<p><a data-gpui-id="ios-timing" href="account.json">Raw timings</a> ·
<a data-gpui-id="ios-guide" href="account.txt">Build and test guide</a></p></section>'''


def guide(slug, data, components, versions, example=""):
    w,h = data['size']
    facts = ''.join(f'<div><dt>{k}</dt><dd>{data[v]}</dd></div>' for k,v in [
        ('Target','target'),('Architecture','cpu'),('Backend','runtime')])
    return f'''<article class="native-guide os-{slug}">
<div class="native-path"><a href="../../index.html#platforms">Native platforms</a> / {data["kind"]}<a href="#components" data-gpui-id="browse-{slug}">Browse all {len(components)} entries ↓</a></div>
<section class="native-hero">
<div class="native-copy"><span class="native-state">{data["state"]}</span>
<h1>{escape(data["name"])}</h1><p>{data["intro"]}</p><dl>{facts}</dl></div>
<figure><a href="{data["image"]}"><img width="{w}" height="{h}" src="{data["image"]}" alt="{data["alt"]}"></a>
<figcaption>{data["caption"]}</figcaption></figure></section>
<p class="native-proof">{data["proof"]} Select the image to view it at full size.</p>
<h2>{data["title"]}</h2><p>{data["setup"]}</p>{snippet(data["command"],"platform-build")}
<h2>Run the sample</h2><p>{data["use"]}</p>{snippet(data["extra"],"platform-run") if "extra" in data else ""}
<div class="native-evidence"><section><h2>What we tested</h2><p>{data["verified"]}</p></section>
<section><h2>Still to verify</h2><p>{data["pending"]}</p></section></div>
{example}
{catalog(slug, components, versions)}
<h2>Explore other platforms</h2>{links("../../")}
<p><a href="../design/">Compare the Open Design C and RS panels</a></p></article>'''

DESIGN = """<article class="native-guide panel-study">
<div class="native-path"><a href="../android/">Android</a> / Design study</div>
<h1>Open Design C vs RS</h1>
<p class="lead">One Android guide, 54 nodes and the same 1152 × 720 canvas. Drag across the image to reveal C on the left and RS on the right. Use the slider below for keyboard control. These are design studies, separate from the native app captures.</p>
<figure class="panel-compare">
<div class="compare-stage">
<img src="design-rs.png" width="1152" height="720" alt="Open Design RS panel with the build command below the preview">
<img src="design-c.png" width="1152" height="720" alt="Open Design C panel with a more compact title block">
<span aria-hidden="true"></span>
</div>
<figcaption><strong>RS only</strong><input type="range" min="0" value="50" max="100" aria-label="Percentage of C preview shown" id="compare-position" data-gpui-component="slider" data-gpui-id="design-split" data-gpui-part="control" data-gpui-action="set" data-gpui-actions='["set"]' ><strong>C only</strong></figcaption>
</figure>
<div class="native-evidence">
<section><h2>Open Design C</h2><p>The title and build command sit higher. The active Android row has more space around its text. This is the C library’s HTML export, captured with Chromium using the system font. Its headless PPM path omitted text in our test.</p><a href="design-c.png">View the C panel</a></section>
<section><h2>Open Design RS</h2><p>The navigation and summary use taller text lines. The command starts lower on the page. This is the native PNG export at 1× using the Inter fallback.</p><a href="design-rs.png">View the RS panel</a></section>
</div>
<h2>How we compared them</h2>
<p>Both tools imported the <a href="panel.txt">same source markup</a>. The export paths and fonts differ, so the images describe layout and typography only. They do not measure renderer speed. The shipped pages use responsive HTML, system fonts and native links. At narrow widths, the preview follows the summary and navigation moves into the menu.</p>
<p><a href="../android/">Open the finished Android guide</a></p></article>"""

STYLE = """
.sidebar { padding:18px 14px; scrollbar-width:thin; scrollbar-color:var(--border) transparent; }
.sidebar .nav-group { padding:0 0 14px; margin:0 0 14px; border-bottom:1px solid var(--border); }
.sidebar .nav-title { letter-spacing:.095em; margin-bottom:5px; }
.sidebar .nav-link { min-height:36px; border-radius:8px; font-weight:500; }
.sidebar .nav-icon { gap:12px; justify-content:flex-start; }
.sidebar .nav-icon svg { color:var(--text-muted); }
.sidebar .active { background:color-mix(in srgb,var(--accent) 14%,transparent); color:var(--accent); font-weight:650; }
.sidebar .active svg { color:inherit; }
.sidebar .active::after { content:''; margin-left:auto; width:5px; height:5px; border-radius:50%; background:currentColor; }
.ref-group summary { display:flex; align-items:center; gap:12px; cursor:pointer; list-style:none; padding:8px 10px; min-height:40px; border-radius:8px; font-size:.87rem; font-weight:500; color:var(--text-muted); }
.ref-group summary::-webkit-details-marker { display:none; }
.ref-group summary::after { content:''; margin-left:auto; margin-right:4px; width:6px; height:6px; border-right:1.5px solid; border-bottom:1.5px solid; transform:rotate(-45deg); }
.ref-group[open] summary::after { transform:rotate(45deg); }
.ref-group[open] summary { color:var(--text); }
.ref-group summary:hover { background:var(--elevated); color:var(--text); }
.ref-group summary:focus-visible { outline:2px solid var(--accent); outline-offset:-2px; }
.ref-group .nav-link { margin-left:18px; padding-left:20px; font-size:.82rem; }
.ref-group[open] { padding-bottom:8px; }
@media(max-width:900px) { .ref-group summary,.ref-group .nav-link { min-height:44px; } }
.sidebar .kit-link { margin-top:4px; border:0; color:var(--text); }
.sidebar .nav-link:focus-visible,.os-links a:focus-visible { outline:2px solid var(--accent); outline-offset:1px; }
.os-links { display:flex; flex-wrap:wrap; gap:8px; margin:18px 0; }
.main-content .os-links a { color:var(--text); text-decoration:none; font-size:.88rem; background:var(--surface); border:1px solid var(--border); border-radius:10px; padding:10px 14px; display:inline-flex; gap:9px; align-items:center; }
.os-links a svg { color:var(--accent); }
.main-content .os-links a:hover { border-color:var(--accent); }
.native-guide { --tint:#9c95ff; overflow-wrap:anywhere; }
.os-android { --tint:#40d9ae; }
.os-ios { --tint:#65a7ff; }
.os-windows { --tint:#4caef5; }
.os-linux { --tint:#f0b269; }
.native-path,.native-proof,.native-guide .code-head { font-size:.845rem; color:var(--text-muted); }
.native-path { margin:2px 0 20px; }
.native-path a { text-decoration:none; margin-right:6px; }
.native-hero { display:grid; grid-template-columns:minmax(0,1fr) minmax(0,1.18fr); align-items:center; gap:clamp(18px,3vw,42px); background:var(--surface); border:1px solid var(--border); border-radius:20px; padding:clamp(18px,2vw,32px); }
.native-copy { padding:4px 0 4px 5px; }
.native-state { display:inline-flex; align-items:center; gap:8px; color:var(--text); font-size:.8rem; font-weight:600; }
.native-state::before { content:''; width:8px; height:8px; border-radius:50%; background:color-mix(in srgb,var(--tint) 82%,var(--text)); box-shadow:0 0 0 4px color-mix(in srgb,var(--tint) 12%,transparent); }
.native-guide h1 { font-size:clamp(2rem,3.7vw,3.35rem); line-height:1.1; letter-spacing:-.045em; margin:16px 0; }
.native-guide p { line-height:1.65; }
.native-copy p,.native-evidence p { color:var(--text-muted); }
.native-copy dl { margin:20px 0 0; font-size:.88rem; }
.native-copy dl div { display:flex; gap:12px; justify-content:space-between; align-items:baseline; padding:10px 0; border-top:1px solid var(--border); }
.native-copy dt { color:var(--text-muted); }
.native-copy dd { margin:0; font-weight:600; text-align:right; }
.native-hero figure { display:grid; place-content:center; text-align:center; margin:0; height:100%; padding:24px 16px 16px; border-radius:13px; background:radial-gradient(ellipse at 50% 30%,color-mix(in srgb,var(--tint) 24%,var(--bg)),transparent 80%),color-mix(in srgb,var(--tint) 8%,var(--bg)); }
.native-hero img { display:block; width:100%; height:auto; border-radius:7px; margin:auto; box-shadow:0 12px 28px #0003; }
.os-android img { max-width:196px; border-radius:12px; }
.native-hero figcaption { font-size:.78rem; font-weight:550; margin-top:18px; }
.native-guide pre { white-space:pre-wrap; overflow-wrap:anywhere; margin:0; }
.native-guide .code-head { padding:8px 12px; margin:0; background:var(--surface); border:1px solid var(--border); border-bottom:0; border-radius:12px 12px 0 0; }
.native-guide .code-head + pre { border-radius:0 0 12px 12px; }
.native-evidence { display:grid; grid-template-columns:1fr 1fr; gap:24px; }
.panel-compare { margin:0; }
.compare-stage { position:relative; touch-action:pan-y pinch-zoom; cursor:ew-resize; user-select:none; overflow:hidden; border-radius:14px; border:1px solid var(--border); }
.compare-stage img { pointer-events:none; display:block; width:100%; height:auto; }
.compare-stage img+img { position:absolute; inset:0; clip-path:inset(0 calc(100% - var(--split,50%)) 0 0); }
.compare-stage span { position:absolute; top:0; bottom:0; left:var(--split,50%); width:2px; background:#b5adff; }
.compare-stage span::after { content:'‹  ›'; white-space:pre; position:absolute; top:50%; left:50%; transform:translate(-50%,-50%); display:grid; place-items:center; width:36px; height:36px; border-radius:50%; color:#201947; background:#e2dfff; box-shadow:0 2px 10px #0005; font:bold 18px system-ui; }
.compare-stage[data-edge] span { visibility:hidden; }
.panel-compare figcaption { display:flex; align-items:center; gap:18px; margin:10px 0; }
.panel-compare input { flex:1; min-width:0; height:40px; accent-color:var(--action); cursor:ew-resize; }
@media(max-width:900px) {
.sidebar .nav-link { min-height:44px; }
.sidebar.open { box-shadow:18px 0 36px #0003; }
}
@media(max-width:720px),(min-width:901px) and (max-width:1040px) {
.native-hero,.native-evidence { grid-template-columns:minmax(0,1fr); gap:10px; }
.native-hero figure { height:auto; }
.native-evidence { gap:0; }
.native-copy { padding:0; }
}
"""
