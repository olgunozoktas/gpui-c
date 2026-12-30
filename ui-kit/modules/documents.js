import {connectControls} from "./agent.js?v=77c2a9074bcdbf2d1fadafaa";
function part(root, tag, name, text = "", classes = "") {
  const node = document.createElement(tag);
  node.dataset.gpuiPart = name;
  node.className = classes;
  node.textContent = text;
  root.append(node);
  return node;
}

function action(root, id, label, run) {
  const button = part(root, "button", "action", label, "gk-control");
  button.type = "button";
  button.dataset.gpuiAction = id;
  button.onclick = run;
  return button;
}

function input(root, label, multiline = false) {
  const node = part(root, multiline ? "textarea" : "input", "input", "", "gk-control");
  node.setAttribute("aria-label", label);
  node.placeholder = label;
  node.autocomplete = "off";
  return node;
}

function row(root) {
  return part(root, "div", "toolbar", "", "gk-row gk-gap-2");
}

function calendar(root, publish) {
  const bar = row(root);
  const today = new Date();
  let cursor = new Date(today.getFullYear(), today.getMonth(), today.getDate());
  let selected = null;
  function move(offset) {
    cursor = new Date(cursor.getFullYear(), cursor.getMonth() + offset, 1);
    render();
  }
  action(bar, "previous", "‹", () => move(-1)).setAttribute("aria-label", "Previous month");
  const month = part(bar, "strong", "month");
  month.setAttribute("aria-live", "polite");
  action(bar, "next", "›", () => move(1)).setAttribute("aria-label", "Next month");
  const grid = part(root, "div", "days", "", "gk-days");
  grid.onkeydown = event => {
    const delta = {ArrowLeft:-1, ArrowRight:1, ArrowUp:-7, ArrowDown:7}[event.key];
    if (!delta) return;
    event.preventDefault();
    cursor.setDate(cursor.getDate() + delta);
    render();
    grid.querySelector('[tabindex="0"]').focus();
  };
  function render() {
    const year = cursor.getFullYear(), index = cursor.getMonth();
    month.textContent = cursor.toLocaleDateString("en", {month:"long", year:"numeric"});
    grid.replaceChildren();
    for (const name of ["Su","Mo","Tu","We","Th","Fr","Sa"]) part(grid, "span", "weekday", name);
    for (let i = 0; i < new Date(year, index, 1).getDay(); i++) part(grid, "span", "space");
    const count = new Date(year, index + 1, 0).getDate();
    for (let day = 1; day <= count; day++) {
      const date = new Date(year, index, day);
      const button = action(grid, "pick-" + day, String(day), () => {
        selected = date;
        cursor = new Date(date);
        render();
        grid.querySelector('[tabindex="0"]').focus();
      });
      button.setAttribute("aria-label", date.toDateString());
      button.setAttribute("aria-pressed", String(+date === selected?.getTime()));
      button.tabIndex = day === cursor.getDate() ? 0 : -1;
      if (today.toDateString() === date.toDateString()) button.setAttribute("aria-current", "date");
    }
    publish({year, month:index + 1, selected:!!selected});
  }
  render();
}

function command(root, publish) {
  const query = input(root, "Filter commands");
  query.type = "search";
  const list = part(root, "div", "commands", "", "gk-stack gk-gap-2");
  const sample = part(root, "strong", "sample", "Draft title");
  const note = part(root, "output", "result", "Choose a command");
  let runs = 0;
  const commands = ["Uppercase title", "Lowercase title", "Reset title"].map((name, index) =>
    action(list, ["upper","lower","reset"][index], name, () => {
      sample.textContent = ["DRAFT TITLE", "draft title", "Draft title"][index];
      note.textContent = name + " applied";
      runs++;
      query.value = "";
      filter();
      query.focus();
    }));
  function filter() {
    for (const item of commands) item.hidden = !item.textContent.toLowerCase().includes(query.value.trim().toLowerCase());
    const matches = commands.filter(item => !item.hidden).length;
    if (query.value) note.textContent = matches ? "Choose a command" : "No matches";
    publish({matches, runs});
  }
  query.oninput = filter;
  root.onkeydown = event => {
    const visible = commands.filter(item => !item.hidden);
    const index = visible.indexOf(event.target);
    if (event.key === "Escape") {
      query.value = "";
      filter();
      query.focus();
    } else if (event.key === "Enter" && event.target === query) {
      event.preventDefault();
      visible[0]?.click();
    } else if (["ArrowUp","ArrowDown"].includes(event.key) && visible.length) {
      event.preventDefault();
      const next = event.key === "ArrowDown" ? index + 1 : index <= 0 ? visible.length - 1 : index - 1;
      visible[next % visible.length].focus();
    }
  };
  filter();
}

// Bound the longest common subsequence table to a small interactive example.
function diff(root, publish) {
  const before = input(root, "Before", true), after = input(root, "After", true);
  before.value = "Prepare\nReview\nRelease";
  after.value = "Prepare\nTest\nReview\nPublish";
  before.maxLength = after.maxLength = 4096;
  const output = part(root, "pre", "comparison");
  function compare() {
    const lines = node => node.value ? node.value.split("\n") : [];
    const a = lines(before), b = lines(after);
    output.replaceChildren();
    if (Math.max(a.length, b.length) > 200) {
      output.textContent = "Use up to 200 lines on each side.";
      publish({limited:true});
      return;
    }
    const lengths = Array.from({length:a.length + 1}, () => new Uint16Array(b.length + 1));
    for (let i = a.length - 1; i >= 0; i--) {
      for (let j = b.length - 1; j >= 0; j--) {
        lengths[i][j] = a[i] === b[j] ? 1 + lengths[i+1][j+1] : Math.max(lengths[i+1][j], lengths[i][j+1]);
      }
    }
    let i = 0, j = 0;
    while (i < a.length || j < b.length) {
      if (a[i] === b[j]) {
        part(output, "span", "same", "  " + a[i++] + "\n");
        j++;
      } else if (i < a.length && lengths[i+1][j] >= lengths[i][j+1]) {
        part(output, "del", "removed", "- " + a[i++] + "\n");
      } else part(output, "ins", "added", "+ " + b[j++] + "\n");
    }
    publish({limited:false, added:b.length - lengths[0][0], removed:a.length - lengths[0][0]});
  }
  before.oninput = after.oninput = compare;
  compare();
}

function rich(root, publish) {
  const toolbar = row(root);
  const editor = part(root, "div", "editor", "Select a word and apply formatting.", "gk-control");
  editor.contentEditable = "plaintext-only";
  editor.setAttribute("role", "textbox");
  editor.setAttribute("aria-multiline", "true");
  editor.setAttribute("aria-label", "Rich text");
  function sync() {
    publish({formatted:!!editor.querySelector("strong,em,u"), empty:!editor.textContent});
  }
  for (const [tag, label] of [["strong","Bold"],["em","Italic"],["u","Underline"]]) {
    const button = action(toolbar, tag, label, () => {
      const selection = window.getSelection();
      if (!selection.rangeCount || !editor.contains(selection.getRangeAt(0).commonAncestorContainer) || selection.isCollapsed) {
        editor.focus();
        selection.selectAllChildren(editor);
      }
      const range = selection.getRangeAt(0);
      const mark = document.createElement(tag);
      mark.append(range.extractContents());
      range.insertNode(mark);
      editor.focus();
      selection.selectAllChildren(mark);
      sync();
    });
    button.onmousedown = event => event.preventDefault();
  }
  action(toolbar, "clear", "Clear formatting", () => {
    editor.textContent = editor.innerText;
    editor.focus();
    sync();
  });
  editor.oninput = sync;
  sync();
}

function selectionDemo(root, publish, signal) {
  const sample = part(root, "div", "sample");
  part(sample, "p", "paragraph", "Drag from this line");
  part(sample, "p", "paragraph", "into the next one.");
  const note = part(root, "output", "status");
  action(root, "select", "Select both lines", () => window.getSelection().selectAllChildren(sample));
  function update() {
    const selected = window.getSelection();
    const active = !selected.isCollapsed && selected.containsNode(sample, true);
    note.textContent = active ? "Selection active" : "No selection";
    publish({active});
  }
  document.addEventListener("selectionchange", update, {signal});
  update();
}

function view(root, publish) {
  const article = part(root, "article", "article");
  part(article, "strong", "heading", "Reading a patch");
  const line = part(article, "p", "paragraph", "A plus sign marks ");
  part(line, "em", "emphasis", "new lines.");
  const more = part(article, "details", "details");
  part(more, "summary", "summary", "Other symbols");
  part(more, "p", "paragraph", "A minus sign marks a removed line. A space marks an unchanged line.");
  more.ontoggle = () => publish({expanded:more.open});
  more.ontoggle();
}

function text(root, publish) {
  const sample = part(root, "p", "sample", "Adjust the size of ");
  part(sample, "strong", "emphasis", "this text.");
  const size = input(root, "Font size");
  Object.assign(size, {type:"range", min:1, max:3, value:2});
  size.oninput = () => {
    sample.className = "gk-size-" + size.value;
    publish({size:size.valueAsNumber});
  };
  size.oninput();
}

function entry(root, publish) {
  const field = input(root, "Short note", true);
  field.maxLength = 120;
  const count = part(root, "output", "count");
  field.oninput = () => {
    count.textContent = (120 - field.value.length) + " characters left";
    publish({filled:!!field.value, full:field.value.length === 120});
  };
  action(root, "clear", "Clear", () => {
    field.value = "";
    field.oninput();
    field.focus();
  });
  field.oninput();
}

function keyboard(root, publish) {
  const field = input(root, "Focus to type");
  field.enterKeyHint = "done";
  const status = part(root, "output", "status");
  const dismiss = action(root, "dismiss", "Dismiss keyboard", () => field.blur());
  field.onkeydown = event => {
    if (["Escape", "Enter"].includes(event.key) && !event.isComposing) {
      event.preventDefault();
      dismiss.focus();
    }
  };
  field.onfocus = field.onblur = () => {
    const focused = document.activeElement === field;
    status.textContent = focused ? "Press Enter to finish" : "Input inactive";
    publish({focused});
  };
  field.onblur();
}

function terminal(root, publish) {
  const log = part(root, "pre", "log", "Local demo · type help");
  log.setAttribute("role", "log");
  const field = input(root, "Demo command");
  field.maxLength = 80;
  field.spellcheck = false;
  let runs = 0;
  function run() {
    const command = field.value.trim();
    if (command === "clear") log.textContent = "";
    else {
      const reply = command === "help" ? "help · echo MESSAGE · clear"
        : command.startsWith("echo ") ? command.slice(5) : "Unknown command. Try help.";
      log.textContent = (log.textContent + "\n› " + command + "\n" + reply).slice(-4096);
    }
    log.scrollTop = log.scrollHeight;
    field.value = "";
    field.focus();
    publish({runs:++runs});
  }
  field.onkeydown = event => {
    if (event.key === "Enter" && !event.isComposing) {
      event.preventDefault();
      run();
    }
  };
  action(root, "run", "Run", run);
  publish({runs});
}

export function mountDocuments(host) {
  const controller = new AbortController();
  const cards = [];
  for (const [slug, title, render] of [
    ["calendar", "Calendar", calendar], ["command", "Command palette", command],
    ["diff-view", "Compare lines", diff], ["rich-editor", "Rich editor", rich],
    ["text-selection", "Text selection", selectionDemo], ["text-view", "Text view", view],
    ["text", "Text", text], ["input", "Input", entry], ["keyboard", "Keyboard", keyboard],
    ["terminal", "Terminal", terminal]
  ]) {
    const root = part(host, "section", "example", "", "gk-document gk-panel gk-rounded gk-p-3 gk-stack gk-gap-2");
    root.dataset.gpuiScope = root.dataset.gpuiComponent = slug;
    root.setAttribute("aria-label", title);
    part(root, "strong", "title", title, "gk-title");
    render(root, state => { root.dataset.gpuiState = JSON.stringify(state); }, controller.signal);
    cards.push(root);
  }
  const binding = connectControls(host);
  return {destroy() {
    binding.destroy();
    controller.abort();
    for (const card of cards) card.remove();
  }};
}
