import {connectControls, inspectControl} from "./agent.js?v=85807da924480b2636bd35b7";

const mounts = new WeakMap();
const PAGE = 6;
let serial = 0;
const statuses = new Map([["active","Active"],["away","Away"],["invited","Invited"]]);
const example = [
  ["Mira Lane","Designer","active"], ["Leon Park","Engineer","active"],
  ["Anya Bell","Product","away"], ["Felix Vale","Engineer","invited"],
  ["Liv Atlas","Operations","active"], ["Noah West","Designer","active"],
  ["Elif Kaya","Product","away"], ["Kai Blue","Engineer","active"],
  ["Luna Reed","Designer","invited"], ["Ben Rowe","Operations","active"],
  ["Nia Vale","Engineer","active"], ["Leo Hart","Product","away"],
  ["Ada Day","Designer","active"], ["Emil Grey","Engineer","invited"],
  ["Iris Moss","Operations","active"]
].map(([name,role,status], i) => ({key:String(i), name, role, status,
  email:name.toLowerCase().replace(" ",".")+"@studio.example", disabled:i===3}));

function snapshot(members) {
  if (!Array.isArray(members)) throw new TypeError("Expected an array of members");
  const keys = new Set(), rows = [];
  for (const item of members) {
    const {key,name,email,role,status,disabled=false} = item ?? {};
    if (typeof key!=="string" || !key || keys.add(key).size!==rows.length+1 ||
        typeof name!=="string" || !name.trim() || typeof email!=="string" || !email.trim() ||
        typeof role!=="string" || !role.trim() || !statuses.has(status) || typeof disabled!=="boolean")
      throw new TypeError("Expected distinct member keys, name, email, role, status and optional disabled flag");
    rows.push({key,name,email,role,status,disabled,
      text:(name+" "+email+" "+role).toLowerCase()});
  }
  return rows;
}

export function mountDirectory(host, {members=example,onChange}={}) {
  if (onChange!=null && typeof onChange!=="function") throw new TypeError("Invalid callback");
  if (mounts.has(host)) throw new Error("Destroy the directory before remounting");
  const rows = snapshot(members);
  // An option getter can reenter mount while validation is in progress.
  if (mounts.has(host)) throw new Error("Directory mounted during validation");
  const doc = host.ownerDocument, prefix = "gk-directory-"+(++serial);
  const slots = new Map(), selected = new Set(), visible = new Map();
  const controller = new AbortController(), {signal} = controller;
  function node(parent,tag,cls,text) {
    const el = doc.createElement(tag);
    if (cls) el.className = cls;
    if (text!==undefined) el.textContent = text;
    parent.append(el);
    return el;
  }
  const root = node(host,"section","gk-directory");
  root.dataset.gpuiComponent = root.dataset.gpuiScope = "directory";
  root.dataset.gpuiId = prefix;
  root.setAttribute("aria-label","Team directory");
  mounts.set(host,root);
  const owner = root.closest("form");
  const owned = () => !signal.aborted && mounts.get(host)===root && root.parentNode===host &&
    root.isConnected && root.closest("form")===owner;
  function register(el,part,label,action="activate",index) {
    const id = prefix+"-"+(index===undefined ? part : "row-"+index);
    Object.assign(el.dataset,{gpuiId:id,gpuiPart:part,gpuiAction:action});
    el.setAttribute("aria-label",label);
    const parents = [];
    for (let n=el.parentElement; n && n!==root; n=n.parentElement) parents.push(n);
    slots.set(id,{el,part,action,parents,index});
    return el;
  }
  function inspect(id,options) {
    finishReset();
    const slot = slots.get(id);
    if (!slot || !owned()) return null;
    const {el,parents,part,action,index} = slot;
    let child = el;
    for (const parent of parents) {
      if (child.parentNode!==parent) return null;
      child = parent;
    }
    if (child.parentNode!==root || el.form!==owner || el.dataset.gpuiPart!==part) return null;
    const result = inspectControl(root,el,id,action,options);
    if (!result || !owned() || slots.get(id)!==slot) return null;
    if (index!==undefined) {
      result.disabled ||= rows[index].disabled;
      result.checked = selected.has(index);
    } else if (el===bulk) {
      result.checked = bulk.checked;
      result.mixed = bulk.indeterminate;
    } else if (el===search) result.disabled ||= search.readOnly;
    else if (part.startsWith("sort-")) result.sort = el.parentElement.ariaSort || "none";
    return result;
  }
  function allowed(el) {
    const id = el.dataset.gpuiId;
    return slots.get(id)?.el===el && inspect(id)?.disabled===false &&
      (!el.checkVisibility || el.checkVisibility({visibilityProperty:true}));
  }
  function button(parent,part,text,label=text) {
    const el = node(parent,"button","",text);
    el.type = "button";
    return register(el,part,label);
  }
  function checkbox(parent) {
    const el = node(parent,"input");
    el.type = "checkbox";
    return el;
  }
  const head = node(root,"div","gd-head");
  node(head,"h3","","Team directory");
  const total = node(head,"span","gd-total");
  const resetButton = button(head,"reset","Reset");
  const tools = node(root,"div","gd-tools");
  const field = node(tools,"div","gd-find");
  const search = register(node(field,"input"),"search","Search members","set");
  search.type = "search";
  search.placeholder = "Search name, email or role";
  search.autocomplete = "off";
  const filter = register(node(tools,"select"),"status","Filter by status","set");
  for (const [value,label] of [["all","All statuses"],...statuses])
    node(filter,"option","",label).value = value;
  const table = node(root,"table");
  table.setAttribute("aria-label","Team members");
  const header = node(node(table,"thead"),"tr");
  const bulk = register(checkbox(node(header,"th")),"select-page","Select eligible members on this page","toggle");
  const headers = new Map();
  for (const [key,label] of [["name","Member"],["role","Role"],["status","Status"]]) {
    const th = node(header,"th");
    th.scope = "col";
    headers.set(key,button(th,"sort-"+key,label,"Sort by "+key));
  }
  const body = node(table,"tbody");
  const empty = node(root,"div","gd-empty");
  node(empty,"strong","","No members found");
  node(empty,"span","","Try a different search or reset the filters.");
  const footer = node(root,"div","gd-footer");
  const summary = node(footer,"span","gd-count");
  summary.setAttribute("role","status");
  const clear = button(footer,"clear","Clear selection");
  const prev = button(footer,"previous","‹","Previous page");
  const position = node(footer,"span","gd-position");
  const next = button(footer,"next","›","Next page");
  const binding = connectControls(root);
  let page = 0, sort = "", descending = false, query = "", status = "all";
  let revision = 0, pendingReset;
  let matches = null, count = rows.length, order = null, sortKeys = null, composing = false;
  const selection = () => Array.from(selected,i=>rows[i].key);
  function publish() {
    let eligible=0, checked=0;
    for (const [index,box] of visible) {
      box.checked = selected.has(index);
      if (!rows[index].disabled) eligible++;
      if (box.checked) checked++;
    }
    bulk.disabled = eligible===0;
    bulk.checked = eligible>0 && checked===eligible;
    bulk.indeterminate = checked>0 && checked<eligible;
    bulk.setAttribute("aria-checked",bulk.indeterminate ? "mixed" : String(bulk.checked));
    const pages = Math.max(1,Math.ceil(count/PAGE));
    clear.hidden = !selected.size;
    prev.disabled = !page;
    next.disabled = page+1>=pages;
    total.textContent = String(count);
    summary.textContent = (selected.size ? selected.size+" selected · " : "")+
      (count ? (page*PAGE+1)+"–"+Math.min(count,(page+1)*PAGE)+" of "+count : "0 members");
    position.textContent = (page+1)+" / "+pages;
    root.dataset.gpuiState = JSON.stringify({count,page:page+1,pages,selected:selected.size,
      sort,direction:sort ? (descending?"descending":"ascending") : "none"});
    binding.refresh();
  }
  function draw() {
    // Removing the focused row can synchronously run host callbacks.
    const current = ++revision;
    const active = root.getRootNode().activeElement;
    if (body.contains(active)) active.blur();
    if (current!==revision || signal.aborted) return;
    for (const index of visible.keys()) slots.delete(prefix+"-row-"+index);
    visible.clear();
    body.replaceChildren();
    if (current!==revision || signal.aborted) return;
    empty.hidden = !!count;
    for (const [key,el] of headers) {
      if (sort===key) el.parentElement.setAttribute("aria-sort",descending?"descending":"ascending");
      else el.parentElement.removeAttribute("aria-sort");
    }
    for (let i=page*PAGE;i<Math.min(count,(page+1)*PAGE);i++) {
      const index = matches ? matches[i] : order ? order[i] : i;
      const item = rows[index];
      const tr = node(body,"tr");
      const box = register(checkbox(node(tr,"td")),"select-row","Select "+item.name+" ("+item.email+")","toggle",index);
      box.disabled = item.disabled;
      visible.set(index,box);
      const member = node(node(tr,"th"),"div","gd-member");
      member.parentElement.scope = "row";
      const initials = item.name.trim().split(/\s+/u,2).map(x=>String.fromCodePoint(x.codePointAt(0))).join("");
      node(member,"span","gd-avatar gd-color-"+index%6,initials.toUpperCase()).setAttribute("aria-hidden","true");
      const info = node(member,"div");
      node(info,"strong","",item.name);
      const address = node(info,"small");
      const split = item.email.indexOf("@");
      if (split>0) {
        address.append(item.email.slice(0,split));
        node(address,"wbr");
        address.append(item.email.slice(split));
      } else address.textContent = item.email;
      node(tr,"td","gd-role",item.role);
      node(node(tr,"td"),"span","gd-badge gd-"+item.status,statuses.get(item.status));
    }
    publish();
  }
  function apply(narrow=false) {
    page = 0;
    if (!query && status==="all") {
      matches = null;
    } else if (narrow && matches && matches.length<=PAGE) {
      // A text extension with unchanged status and order can only drop rows.
      matches = matches.filter(i=>rows[i].text.includes(query));
    } else {
      // Read the larger strings in source order. Only the byte flags are
      // accessed indirectly when projecting matches into the sorted view.
      const flags = order ? new Uint8Array(rows.length) : null;
      matches = [];
      for (let i=0;i<rows.length;i++) {
        const row = rows[i];
        if ((status==="all" || row.status===status) && (!query || row.text.includes(query))) {
          if (flags) flags[i] = 1;
          else matches.push(i);
        }
      }
      if (flags) {
        for (let i=0;i<order.length;i++) {
          const index = order[i];
          if (flags[index]) matches.push(index);
        }
      }
    }
    count = matches ? matches.length : rows.length;
    draw();
  }
  function sortBy(key) {
    if (sort===key) {
      // Reverse the groups, then restore source order inside each tie.
      descending = !descending;
      order.reverse();
      for (let start=0;start<order.length;) {
        let end = start+1;
        const value = sortKeys[order[start]];
        while (end<order.length && sortKeys[order[end]]===value) end++;
        for (let a=start,b=end-1;a<b;a++,b--) {
          const tmp = order[a];
          order[a] = order[b];
          order[b] = tmp;
        }
        start = end;
      }
    } else {
      descending = false;
      sort = key;
      sortKeys = rows.map(row=>row[key].toLowerCase());
      order = rows.map((_,i)=>i);
      order.sort((a,b)=>sortKeys[a]===sortKeys[b] ? a-b : sortKeys[a]<sortKeys[b] ? -1 : 1);
    }
    apply();
  }
  function finishReset() {
    if (!pendingReset || pendingReset.eventPhase) return;
    const event = pendingReset;
    pendingReset = null;
    if (!event.defaultPrevented) reset();
  }
  function reset() {
    if (!owned()) return;
    pendingReset = null;
    selected.clear();
    composing = descending = false;
    order = sortKeys = null;
    query = search.value = sort = "";
    status = filter.value = "all";
    apply();
  }
  function edit() {
    if (pendingReset && !pendingReset.eventPhase) {
      const draft = search.value;
      finishReset();
      if (!owned()) return;
      search.value = draft;
    }
    if (!composing && allowed(search)) {
      const previous = query;
      query = search.value.trim().toLowerCase();
      apply(query.startsWith(previous));
    }
  }
  search.addEventListener("compositionstart",()=>{composing=true;},{signal});
  search.addEventListener("compositionend",()=>{composing=false;edit();},{signal});
  search.addEventListener("input",e=>{if(!e.isComposing) edit();},{signal});
  filter.addEventListener("change",()=>{
    if (pendingReset && !pendingReset.eventPhase) {
      const value = filter.value;
      finishReset();
      if (!owned()) return;
      filter.value = value;
    }
    if (!allowed(filter) || (filter.value!=="all" && !statuses.has(filter.value))) return;
    status = filter.value;
    apply();
  },{signal});
  root.addEventListener("change",e=>{
    const el = e.target;
    if (el.type!=="checkbox") return;
    finishReset();
    if (!allowed(el)) {
      if (owned()) publish();
      return;
    }
    if (el===bulk) {
      const eligible = [...visible].filter(([i])=>!rows[i].disabled);
      if (!eligible.length || eligible.some(([,box])=>!allowed(box))) return publish();
      const all = eligible.every(([i])=>selected.has(i));
      for (const [i] of eligible) all ? selected.delete(i) : selected.add(i);
    } else {
      const index = slots.get(el.dataset.gpuiId).index;
      if (visible.get(index)!==el || selected.has(index)===el.checked) return publish();
      if (el.checked) selected.add(index);
      else selected.delete(index);
    }
    publish();
    onChange?.(selection());
  },{signal});
  root.addEventListener("click",e=>{
    finishReset();
    const el = e.target.closest("button");
    if (!el || !allowed(el)) return;
    if (el===resetButton) return reset();
    if (el===clear) {
      if (!selected.size) return;
      selected.clear();
      publish();
      search.focus();
      if (owned() && !selected.size) onChange?.([]);
      return;
    }
    if (el===prev || el===next) {
      const target = page+(el===next ? 1 : -1);
      if (target<0 || target*PAGE>=count) return;
      const focused = root.getRootNode().activeElement===el;
      page = target;
      draw();
      if (owned() && focused && el.disabled) (el===next ? prev : next).focus();
      return;
    }
    for (const [key,button] of headers) if (el===button) return sortBy(key);
  },{signal});
  owner?.addEventListener("reset",e=>{
    pendingReset = e;
    setTimeout(finishReset,0);
  },{signal});
  draw();
  return {root,inspect,reset,get selected(){finishReset();return selection();},destroy(){
    if (signal.aborted) return;
    controller.abort();
    mounts.delete(host);
    binding.destroy();
    slots.clear();
    visible.clear();
    selected.clear();
    rows.length = 0;
    order = sortKeys = matches = onChange = pendingReset = null;
    search.value = query = "";
    body.replaceChildren();
    root.remove();
  }};
}
