import {controlAvailability} from "./agent.js?v=77c2a9074bcdbf2d1fadafaa";

// Stop once the selected range is full. Do not allocate a copy of a long
// clipboard string just to take its first few digits.
function codeDigits(text, room) {
  let result = "";
  for (let i = 0; result.length < room && i < text.length; ++i) {
    const n = text.charCodeAt(i);
    if (n >= 48 && n <= 57) result += text[i];
    else if (n >= 0xff10 && n <= 0xff19) result += n - 0xff10;
    else if (n >= 0x660 && n <= 0x669) result += n - 0x660;
    else if (n >= 0x6f0 && n <= 0x6f9) result += n - 0x6f0;
  }
  return result;
}

export function bindCodeInput(code, options, refresh) {
  function insertDigits(event, text) {
    if (event.defaultPrevented || !event.cancelable || code.readOnly ||
        controlAvailability(code)?.disabled !== false) return;
    const start = code.selectionStart, end = code.selectionEnd;
    const room = 6 - code.value.length + end - start;
    const digits = codeDigits(text, room);
    event.preventDefault();
    if (!digits) return;
    code.setRangeText(digits, start, end, "end");
    code.dispatchEvent(new Event("input", {bubbles:true}));
  }
  code.addEventListener("beforeinput", event => {
    if (event.isComposing || !event.inputType.startsWith("insert") ||
        !event.data || /^[0-9]{1,6}$/.test(event.data)) return;
    insertDigits(event, event.data);
  }, options);
  code.addEventListener("paste", event => {
    if (event.defaultPrevented || !event.clipboardData) return;
    const text = event.clipboardData.getData("text/plain");
    // Let native plain paste keep the browser's undo and change behavior.
    if (event.isTrusted && /^[0-9]{1,6}$/.test(text)) return;
    insertDigits(event, text);
  }, options);
  code.addEventListener("compositionend", () => {
    if (!/^[0-9]{0,6}$/.test(code.value)) code.dispatchEvent(new Event("input", {bubbles:true}));
  }, options);
  code.addEventListener("input", event => {
    if (event.isComposing) return;
    // Some input methods do not provide cancelable beforeinput events.
    const text = code.value;
    if (/^[0-9]{0,6}$/.test(text)) return;
    const caret = codeDigits(text.slice(0, code.selectionStart), 6).length;
    code.value = codeDigits(text, 6);
    code.setSelectionRange(caret, caret);
    refresh();
  }, options);
}
