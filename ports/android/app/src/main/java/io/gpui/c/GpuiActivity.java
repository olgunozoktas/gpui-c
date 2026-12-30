package io.gpui.c;

import android.app.Activity;
import android.graphics.Rect;
import android.os.Bundle;
import android.text.InputType;
import android.view.Choreographer;
import android.view.KeyEvent;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.WindowInsets;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityManager;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityNodeProvider;

import android.view.inputmethod.BaseInputConnection;
import android.view.inputmethod.EditorInfo;
import android.view.inputmethod.InputConnection;
import android.view.inputmethod.InputMethodManager;
import android.widget.FrameLayout;

public class GpuiActivity extends Activity implements SurfaceHolder.Callback, Choreographer.FrameCallback {
    static { System.loadLibrary("gpui_android_app"); }

    private static final int EV_SUSPEND = 12, EV_RESUME = 13, EV_MEMORY_WARNING = 16;
    private static final int NEXT_FRAME = 1, TREE_CHANGED = 2, READY = 4;
    private static final int BUTTON = 2, SWITCH = 4, TEXT_INPUT = 7, DIALOG = 11;
    private static final int EMAIL = 8301, PASSWORD = 8302, EMAIL_ERROR = 8304, PASSWORD_ERROR = 8305;
    private static final int NONE = Integer.MIN_VALUE;

    private static native long nativeCreate(boolean account);
    private static native void nativeDestroy(long handle);
    private static native boolean nativeSurface(long handle, Surface surface, int width, int height, float density);
    private static native int nativeStepFrame(long handle, double nowSec);
    private static native void nativeOnLifecycle(long handle, int kind);
    private static native int nativeField(long handle);
    private static native boolean nativeReplace(long handle, int field, int erase, char[] text);
    private static native boolean nativeOnTouch(long handle, int action, float x, float y);
    private static native boolean nativeKey(long handle, int keyCode, int unicode, boolean shift);
    private static native int[] nativeIds(long handle);
    private static native String nativeNode(long handle, int id, int[] data);
    private static native boolean nativeClick(long handle, int id);

    private long handle;
    private Dashboard view;
    private boolean account, resumed, attached, posted, ready;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        account = this instanceof AccountActivity || getIntent().getBooleanExtra("account", false);
        handle = nativeCreate(account);
        view = new Dashboard();
        view.getHolder().addCallback(this);
        FrameLayout root = new FrameLayout(this);
        root.addView(view);
        if (android.os.Build.VERSION.SDK_INT >= 35) {
            root.setOnApplyWindowInsetsListener(new View.OnApplyWindowInsetsListener() {
                @Override public WindowInsets onApplyWindowInsets(View v, WindowInsets insets) {
                    android.graphics.Insets safe = insets.getInsets(WindowInsets.Type.systemBars()
                            | WindowInsets.Type.displayCutout() | WindowInsets.Type.ime());
                    v.setPadding(safe.left, safe.top, safe.right, safe.bottom);
                    return insets;
                }
            });
        }
        setContentView(root);
    }

    private void requestFrame() {
        if (resumed && attached && !posted) {
            posted = true;
            Choreographer.getInstance().postFrameCallback(this);
        }
    }

    private void stopFrames() {
        if (posted) Choreographer.getInstance().removeFrameCallback(this);
        posted = false;
        view.pointer = NONE;
        view.dropEditor();
        // Old bounds must not be used between a lifecycle change and the first new frame.
        if (ready) {
            ready = false;
            view.treeChanged();
        }
    }

    @Override public void surfaceCreated(SurfaceHolder holder) {
        // Android always follows creation with surfaceChanged and the actual dimensions.
    }

    @Override public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        stopFrames();
        attached = nativeSurface(handle, holder.getSurface(), width, height, getResources().getDisplayMetrics().density);
        requestFrame();
    }

    @Override public void surfaceDestroyed(SurfaceHolder holder) {
        stopFrames();
        attached = false;
        nativeSurface(handle, null, 0, 0, 1);
    }

    @Override protected void onPause() {
        resumed = false;
        stopFrames();
        nativeOnLifecycle(handle, EV_SUSPEND);
        super.onPause();
    }

    @Override protected void onResume() {
        super.onResume();
        resumed = true;
        nativeOnLifecycle(handle, EV_RESUME);
        requestFrame();
    }

    @Override protected void onDestroy() {
        stopFrames();
        attached = false;
        view.getHolder().removeCallback(this);
        nativeDestroy(handle);
        handle = 0;
        super.onDestroy();
    }

    @Override public void onLowMemory() {
        super.onLowMemory();
        nativeOnLifecycle(handle, EV_MEMORY_WARNING);
        requestFrame();
    }

    @Override public void doFrame(long time) {
        posted = false;
        if (!resumed || !attached) return;
        int result = nativeStepFrame(handle, time / 1_000_000_000.0);
        boolean wasReady = ready;
        ready = (result & READY) != 0;
        if (!ready) {
            view.pointer = NONE;
            view.dropEditor();
        } else if (!wasReady && account && view.hasFocus()) view.syncEditor(false);
        if (wasReady != ready || (result & TREE_CHANGED) != 0) view.treeChanged();
        if ((result & NEXT_FRAME) != 0) requestFrame();
    }

    @Override public boolean dispatchKeyEvent(KeyEvent event) {
        if (account && ready && event.getAction() == KeyEvent.ACTION_DOWN
                && !event.isCtrlPressed() && !event.isMetaPressed() && !event.isAltPressed()) {
            int code = event.getKeyCode();
            int unicode = event.getUnicodeChar();
            boolean command = code == KeyEvent.KEYCODE_TAB || code == KeyEvent.KEYCODE_ENTER
                    || code == KeyEvent.KEYCODE_NUMPAD_ENTER || code == KeyEvent.KEYCODE_DEL;
            boolean printable = Character.isValidCodePoint(unicode) && !Character.isISOControl(unicode)
                    && Character.getType(unicode) != Character.SURROGATE;
            if ((command || printable) && nativeKey(handle, code, unicode, event.isShiftPressed())) {
                view.finishMark();
                view.syncEditor(false);
                requestFrame();
                return true;
            }
        }
        return super.dispatchKeyEvent(event);
    }

    private final class Dashboard extends SurfaceView {
        final AccessibilityManager manager = getSystemService(AccessibilityManager.class);
        int pointer = NONE, focused = NONE, hovered = NONE;

        Dashboard() {
            super(GpuiActivity.this);
            setFocusableInTouchMode(account);
            setImportantForAutofill(View.IMPORTANT_FOR_AUTOFILL_NO_EXCLUDE_DESCENDANTS);
            setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_YES);
        }

        private Editor editor;
        private int editorField;

        void dropEditor() {
            editor = null;
            editorField = 0;
        }

        void finishMark() {
            if (editor != null) editor.tail.finish();
        }

        void syncEditor(boolean show) {
            if (!ready || !account) return;
            int field = nativeField(handle);
            InputMethodManager ime = getSystemService(InputMethodManager.class);
            if (field == 0) {
                dropEditor();
                ime.hideSoftInputFromWindow(getWindowToken(), 0);
                return;
            }
            if (show) requestFocus();
            if (!hasFocus()) return;
            if (editorField != field || editor == null) {
                dropEditor();
                editorField = field;
                ime.restartInput(this);
            }
            if (show) ime.showSoftInput(this, InputMethodManager.SHOW_IMPLICIT);
        }

        @Override public boolean onCheckIsTextEditor() { return account; }

        @Override public InputConnection onCreateInputConnection(EditorInfo info) {
            if (!account || !ready || !hasFocus()) return null;
            int field = nativeField(handle);
            if (field == 0) return null;
            editorField = field;
            info.inputType = InputType.TYPE_CLASS_TEXT | InputType.TYPE_TEXT_FLAG_NO_SUGGESTIONS |
                    (field == PASSWORD ? InputType.TYPE_TEXT_VARIATION_PASSWORD :
                            InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS);
            info.imeOptions = EditorInfo.IME_FLAG_NO_PERSONALIZED_LEARNING | EditorInfo.IME_FLAG_NO_EXTRACT_UI |
                    (field == PASSWORD ? EditorInfo.IME_ACTION_DONE : EditorInfo.IME_ACTION_NEXT);
            info.initialSelStart = info.initialSelEnd = 0;
            editor = new Editor(field);
            return editor;
        }

        // Append-only editor. The IME sees an empty surrounding buffer. Only
        // the length of the provisional suffix survives a composing callback.
        private final class Editor extends BaseInputConnection {
            final int field;

            Editor(int field) {
                super(Dashboard.this, true);
                this.field = field;
            }

            private boolean current() {
                return editor == this && ready && resumed && attached && hasWindowFocus()
                        && Dashboard.this.hasFocus() && nativeField(handle) == field;
            }

            final ImeTail tail = new ImeTail() {
                @Override boolean apply(int erase, char[] units) {
                    if (!current() || !nativeReplace(handle, field, erase, units)) return false;
                    requestFrame();
                    return true;
                }
            };

            @Override public boolean commitText(CharSequence text, int cursor) {
                return tail.write(text, false);
            }
            @Override public boolean setComposingText(CharSequence text, int cursor) {
                return tail.write(text, true);
            }
            @Override public boolean finishComposingText() {
                tail.finish();
                return current();
            }
            @Override public boolean deleteSurroundingText(int before, int after) {
                return after == 0 && tail.delete(before);
            }
            @Override public boolean deleteSurroundingTextInCodePoints(int before, int after) {
                return deleteSurroundingText(before, after);
            }
            @Override public boolean performEditorAction(int action) {
                if (!current()) return false;
                boolean next = action == EditorInfo.IME_ACTION_NEXT && field == EMAIL;
                if (!next && action != EditorInfo.IME_ACTION_DONE) return false;
                if (!nativeKey(handle, next ? KeyEvent.KEYCODE_TAB : KeyEvent.KEYCODE_ENTER, 0, false))
                    return false;
                tail.finish();
                requestFrame();
                syncEditor(next);
                return true;
            }
            @Override public boolean sendKeyEvent(KeyEvent event) {
                if (!current()) return false;
                if (event.getAction() == KeyEvent.ACTION_UP) return true;
                if (event.getAction() != KeyEvent.ACTION_DOWN) return false;
                if (event.getKeyCode() == KeyEvent.KEYCODE_DEL) return deleteSurroundingText(1, 0);
                if (event.getKeyCode() == KeyEvent.KEYCODE_ENTER)
                    return performEditorAction(field == EMAIL ? EditorInfo.IME_ACTION_NEXT : EditorInfo.IME_ACTION_DONE);
                return GpuiActivity.this.dispatchKeyEvent(event);
            }
            @Override public void closeConnection() {
                if (editor == this) dropEditor();
                super.closeConnection();
            }
        }

        @Override public boolean onTouchEvent(MotionEvent e) {
            if (!ready) return false;
            int action = e.getActionMasked();
            if (action == MotionEvent.ACTION_DOWN) pointer = e.getPointerId(0);
            if (action == MotionEvent.ACTION_POINTER_DOWN) return true;
            if (action == MotionEvent.ACTION_POINTER_UP) {
                if (e.getPointerId(e.getActionIndex()) != pointer) return true;
                action = MotionEvent.ACTION_UP;
            }
            if (pointer == NONE) return true;
            int i = e.findPointerIndex(pointer);
            if (i < 0) action = MotionEvent.ACTION_CANCEL;
            boolean hit = nativeOnTouch(handle, action, i < 0 ? 0 : e.getX(i), i < 0 ? 0 : e.getY(i));
            if (account && hit && action == MotionEvent.ACTION_DOWN) {
                if (nativeField(handle) != 0) syncEditor(true);
                else dropEditor(); // Defer hiding until release so the button cannot move under a press.
            }
            if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) {
                pointer = NONE;
                if (account) syncEditor(false);
            }
            requestFrame();
            return true;
        }

        void notifyNode(int id, int type) {
            if (id == NONE || !manager.isEnabled() || getParent() == null) return;
            AccessibilityEvent event = AccessibilityEvent.obtain(type);
            event.setSource(this, id);
            event.setPackageName(getPackageName());
            event.setClassName(getClass().getName());
            event.setPassword(account && id == PASSWORD);
            getParent().requestSendAccessibilityEvent(this, event);
        }

        void treeChanged() {
            if (!manager.isEnabled()) return;
            if (focused != NONE && (!ready || nativeNode(handle, focused, new int[8]) == null)) {
                notifyNode(focused, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                focused = NONE;
            }
            if (hovered != NONE && (!ready || nativeNode(handle, hovered, new int[8]) == null)) hovered = NONE;
            sendAccessibilityEvent(AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED);
        }

        @Override public boolean dispatchHoverEvent(MotionEvent event) {
            if (!ready || !manager.isTouchExplorationEnabled()) return super.dispatchHoverEvent(event);
            int hit = NONE;
            if (event.getActionMasked() != MotionEvent.ACTION_HOVER_EXIT) {
                int[] b = new int[8];
                for (int id : nativeIds(handle)) {
                    if (nativeNode(handle, id, b) != null && event.getX() >= b[0] && event.getX() < b[2]
                            && event.getY() >= b[1] && event.getY() < b[3]) hit = id;
                }
            }
            if (hit != hovered) {
                notifyNode(hit, AccessibilityEvent.TYPE_VIEW_HOVER_ENTER);
                notifyNode(hovered, AccessibilityEvent.TYPE_VIEW_HOVER_EXIT);
                hovered = hit;
            }
            return true;
        }

        @Override public AccessibilityNodeProvider getAccessibilityNodeProvider() { return provider; }

        private final AccessibilityNodeProvider provider = new AccessibilityNodeProvider() {
            @Override public AccessibilityNodeInfo createAccessibilityNodeInfo(int id) {
                if (id == HOST_VIEW_ID) {
                    AccessibilityNodeInfo host = AccessibilityNodeInfo.obtain(Dashboard.this);
                    Dashboard.this.onInitializeAccessibilityNodeInfo(host);
                    if (ready) for (int child : nativeIds(handle)) host.addChild(Dashboard.this, child);
                    return host;
                }
                if (!ready) return null;
                int[] data = new int[8];
                String label = nativeNode(handle, id, data);
                if (label == null) return null;
                AccessibilityNodeInfo node = AccessibilityNodeInfo.obtain(Dashboard.this, id);
                node.setParent(Dashboard.this);
                node.setPackageName(getPackageName());
                int role = data[4];
                boolean field = role == TEXT_INPUT && (id == EMAIL || id == PASSWORD);
                node.setClassName(field ? "android.widget.EditText" : role == BUTTON ? "android.widget.Button" :
                    role == SWITCH ? "android.widget.Switch" : role == DIALOG ? "android.app.Dialog" : "android.widget.TextView");
                node.setContentDescription(label);
                node.setEnabled(data[5] == 0);
                node.setCheckable(role == SWITCH);
                node.setChecked(data[6] != 0);
                node.setFocused(data[7] != 0);
                node.setClickable(node.isEnabled() && (role == BUTTON || role == SWITCH || field));
                if (field) {
                    // Populate only the public label and validation message, never the field text.
                    node.setEditable(node.isEnabled());
                    node.setFocusable(node.isEnabled());
                    node.setPassword(id == PASSWORD);
                    node.setInputType(InputType.TYPE_CLASS_TEXT | (id == PASSWORD ?
                            InputType.TYPE_TEXT_VARIATION_PASSWORD : InputType.TYPE_TEXT_VARIATION_EMAIL_ADDRESS));
                    int errorId = id == EMAIL ? EMAIL_ERROR : PASSWORD_ERROR;
                    String error = nativeNode(handle, errorId, new int[8]);
                    if (error != null) {
                        node.setContentInvalid(true);
                        node.setError(error);
                    }
                    if (node.isEnabled() && !node.isFocused()) node.addAction(AccessibilityNodeInfo.ACTION_FOCUS);
                }
                if (node.isClickable()) node.addAction(AccessibilityNodeInfo.ACTION_CLICK);
                node.setAccessibilityFocused(id == focused);
                node.addAction(id == focused ? AccessibilityNodeInfo.ACTION_CLEAR_ACCESSIBILITY_FOCUS :
                    AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS);
                Rect bounds = new Rect(data[0], data[1], data[2], data[3]);
                node.setBoundsInParent(bounds);
                Rect visible = new Rect();
                node.setVisibleToUser(getLocalVisibleRect(visible) && bounds.intersect(visible));
                int[] xy = new int[2];
                getLocationOnScreen(xy);
                bounds.offset(xy[0], xy[1]);
                node.setBoundsInScreen(bounds);
                return node;
            }

            @Override public AccessibilityNodeInfo findFocus(int type) {
                if (type == AccessibilityNodeInfo.FOCUS_ACCESSIBILITY && focused != NONE)
                    return createAccessibilityNodeInfo(focused);
                if (type == AccessibilityNodeInfo.FOCUS_INPUT && ready) {
                    int[] data = new int[8];
                    for (int id : nativeIds(handle))
                        if (nativeNode(handle, id, data) != null && data[7] != 0) return createAccessibilityNodeInfo(id);
                }
                return null;
            }

            @Override public boolean performAction(int id, int action, Bundle args) {
                if (id == HOST_VIEW_ID) return Dashboard.this.performAccessibilityAction(action, args);
                int[] data = new int[8];
                if (!ready || nativeNode(handle, id, data) == null) return false;
                boolean focus = action == AccessibilityNodeInfo.ACTION_FOCUS && data[4] == TEXT_INPUT && data[7] == 0;
                if ((action == AccessibilityNodeInfo.ACTION_CLICK || focus) && data[5] == 0 && nativeClick(handle, id)) {
                    pointer = NONE;
                    if (account) syncEditor(data[4] == TEXT_INPUT);
                    requestFrame();
                    notifyNode(id, focus ? AccessibilityEvent.TYPE_VIEW_FOCUSED : AccessibilityEvent.TYPE_VIEW_CLICKED);
                    return true;
                }
                if (action == AccessibilityNodeInfo.ACTION_ACCESSIBILITY_FOCUS && id != focused) {
                    notifyNode(focused, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                    focused = id;
                    notifyNode(id, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUSED);
                    return true;
                }
                if (action == AccessibilityNodeInfo.ACTION_CLEAR_ACCESSIBILITY_FOCUS && focused == id) {
                    focused = NONE;
                    notifyNode(id, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                    return true;
                }
                return false;
            }
        };
    }
}
