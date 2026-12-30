import {connectControls} from "./agent.js?v=77c2a9074bcdbf2d1fadafaa";

export function mountMedia(host) {
  const cards = [];
  const cleanup = [];
  function component(name, title, tag, init) {
    const card = document.createElement("section");
    card.className = "gk-stack gk-gap-2 gk-panel gk-rounded gk-p-3";
    card.dataset.gpuiScope = name;
    cards.push(card);
    const heading = document.createElement("strong");
    heading.textContent = title;
    const media = document.createElement(tag);
    media.setAttribute("aria-label", title);
    media.dataset.gpuiComponent = name;
    media.dataset.gpuiId = name;
    media.dataset.gpuiPart = "surface";
    card.append(heading, media);
    const state = data => media.dataset.gpuiState = JSON.stringify(data);
    const actions = [];
    function action(id, text, run) {
      const button = document.createElement("button");
      button.type = "button";
      button.className = "gk-control";
      button.textContent = text;
      button.dataset.gpuiAction = id;
      button.onclick = run;
      actions.push(id);
      card.append(button);
    }
    host.append(card);
    init(media, state, action);
    media.dataset.gpuiActions = JSON.stringify(actions);
  }
  component("plot", "Requests per hour", "canvas", (canvas, state, action) => {
    const ctx = canvas.getContext("2d");
    const values = [18,32,25,48,37,62,40,54,72,41,39,55];
    canvas.width = 480;
    canvas.height = 220;
    let bars = true;
    function draw() {
      ctx.clearRect(0,0,480,220);
      ctx.lineWidth = 4;
      ctx.strokeStyle = ctx.fillStyle = "#8276ef";
      ctx.beginPath();
      values.forEach((value,i) => {
        const x = 20 + i * 40, y = 210 - value * 2.7;
        if (bars) ctx.fillRect(x-12,y,24,210-y);
        else ctx.lineTo(x,y);
      });
      ctx.stroke();
      state({bars, values});
      canvas.setAttribute("aria-label", "Requests by hour: " + values.join(", "));
    }
    action("toggle", "Switch line / bars", () => { bars = !bars; draw(); });
    draw();
  });
  component("canvas", "Sketch pad", "canvas", (canvas, state, action) => {
    canvas.width = 480;
    canvas.height = 220;
    const ctx = canvas.getContext("2d");
    ctx.strokeStyle = "#7668e3";
    ctx.lineWidth = 5;
    ctx.lineCap = "round";
    let strokes = 0;
    function cursor(e) {
      const b = canvas.getBoundingClientRect();
      return [(e.clientX-b.left)*480/b.width, (e.clientY-b.top)*220/b.height];
    }
    canvas.onpointerdown = e => {
      canvas.setPointerCapture(e.pointerId);
      ctx.beginPath();
      ctx.moveTo(...cursor(e));
      state({strokes:++strokes});
    };
    canvas.onpointermove = e => {
      if (canvas.hasPointerCapture(e.pointerId)) { ctx.lineTo(...cursor(e)); ctx.stroke(); }
    };
    action("clear", "Clear drawing", () => { ctx.clearRect(0,0,480,220); state({strokes:strokes=0}); });
    state({strokes});
  });
  component("image", "Generated landscape", "img", (image, state, action) => {
    const source = document.createElement("canvas");
    const ctx = source.getContext("2d");
    image.alt = "A pale sun above two overlapping ridges";
    let dusk = true;
    function draw() {
      ctx.fillStyle = dusk ? "#493778" : "#8fcce8";
      ctx.fillRect(0,0,300,150);
      ctx.fillStyle = "#ffda8f";
      ctx.beginPath(); ctx.arc(202,53,26,0,Math.PI*2); ctx.fill();
      for (let i=0;i<2;i++) {
        ctx.fillStyle = i ? "#152545" : "#6863ad";
        ctx.beginPath(); ctx.moveTo(0,150);
        for (let x=0;x<=300;x++) ctx.lineTo(x,90+28*i+22*Math.sin(x/51+i*3));
        ctx.lineTo(300,150); ctx.fill();
      }
      image.src = source.toDataURL();
      state({dusk});
    }
    action("light", "Change lighting", () => { dusk = !dusk; draw(); });
    draw();
  });
  component("shader", "Fragment shader", "canvas", (canvas, state, action) => {
    const gl = canvas.getContext("webgl");
    if (!gl) {
      canvas.before(Object.assign(document.createElement("p"), {textContent:"WebGL unavailable"}));
      canvas.hidden = true;
      state({available:false});
      return;
    }
    const program = gl.createProgram();
    function stage(type, code) {
      const shader = gl.createShader(type);
      gl.shaderSource(shader, code);
      gl.compileShader(shader);
      gl.attachShader(program, shader);
      gl.deleteShader(shader);
    }
    stage(gl.VERTEX_SHADER, "attribute vec2 p;void main(){gl_Position=vec4(p,0.,1.);}");
    stage(gl.FRAGMENT_SHADER, "precision mediump float; uniform float phase; void main(){vec2 uv=gl_FragCoord.xy/150.; float s=sin(6.*uv.x+phase+3.*uv.y); gl_FragColor=vec4(.45+.32*s,.28+.52*uv.y,.85-.2*s,1.);}");
    gl.linkProgram(program);
    if (!gl.getProgramParameter(program, gl.LINK_STATUS)) { gl.deleteProgram(program); state({available:false}); return; }
    gl.useProgram(program);
    const buf = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER,buf);
    gl.bufferData(gl.ARRAY_BUFFER,new Float32Array([-1,-1,3,-1,-1,3]),gl.STATIC_DRAW);
    const p = gl.getAttribLocation(program,"p");
    gl.enableVertexAttribArray(p);
    gl.vertexAttribPointer(p,2,gl.FLOAT,false,0,0);
    let phase = 0;
    function draw() {
      gl.uniform1f(gl.getUniformLocation(program,"phase"),phase);
      gl.drawArrays(gl.TRIANGLES,0,3);
      state({available:true,phase});
    }
    action("shift", "Shift gradient", () => { phase++; draw(); });
    draw();
    cleanup.push(() => { gl.deleteBuffer(buf); gl.deleteProgram(program); });
  });
  component("video", "Local video", "video", (video, state) => {
    video.controls = true;
    video.playsInline = true;
    const input = document.createElement("input");
    input.type = "file";
    input.accept = "video/*";
    input.setAttribute("aria-label", "Choose local video");
    let url;
    const release = () => { if (url) URL.revokeObjectURL(url); };
    input.onchange = () => {
      const file = input.files[0];
      if (!file) return;
      release();
      url = URL.createObjectURL(file);
      video.src = url;
    };
    video.after(input);
    state({paused:true});
    cleanup.push(release);
  });
  component("web-view", "Isolated local document", "iframe", (frame, state, action) => {
    frame.title = "Local reading view";
    frame.setAttribute("sandbox", "");
    let index = 0;
    const pages = ["<h2>Local preview</h2><p>Page one</p>", "<h2>Reading mode</h2><p>Page two</p>"];
    function show() { frame.srcdoc = pages[index]; state({index}); }
    action("next", "Next document", () => { index = 1-index; show(); });
    show();
  });
  const binding = connectControls(host);
  return {destroy() { binding.destroy(); cleanup.forEach(fn => fn()); cards.forEach(c => c.remove()); }};
}
