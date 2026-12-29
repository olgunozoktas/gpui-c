package io.gpui.c;

import android.app.Activity;
import android.graphics.Rect;
import android.os.Bundle;
import android.view.Choreographer;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;
import android.view.View;
import android.view.accessibility.AccessibilityEvent;
import android.view.accessibility.AccessibilityManager;
import android.view.accessibility.AccessibilityNodeInfo;
import android.view.accessibility.AccessibilityNodeProvider;

public final class GpuiActivity extends Activity implements SurfaceHolder.Callback, Choreographer.FrameCallback {
    static { System.loadLibrary("gpui_android_app"); }

    private static final int EV_SUSPEND = 12, EV_RESUME = 13, EV_MEMORY_WARNING = 16;
    private static final int NEXT_FRAME = 1, TREE_CHANGED = 2;
    private static final int BUTTON = 2, SWITCH = 4, DIALOG = 11;
    private static final int NONE = Integer.MIN_VALUE;

    private static native long nativeCreate();
    private static native void nativeDestroy(long handle);
    private static native boolean nativeSurface(long handle, Surface surface, int width, int height, float density);
    private static native int nativeStepFrame(long handle, double nowSec);
    private static native void nativeOnLifecycle(long handle, int kind);
    private static native void nativeOnTouch(long handle, int action, float x, float y);
    private static native int[] nativeIds(long handle);
    private static native String nativeNode(long handle, int id, int[] data);
    private static native boolean nativeClick(long handle, int id);

    private long handle;
    private Dashboard view;
    private boolean resumed, attached, posted;

    @Override protected void onCreate(Bundle saved) {
        super.onCreate(saved);
        handle = nativeCreate();
        view = new Dashboard();
        view.getHolder().addCallback(this);
        setContentView(view);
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
        view.treeChanged();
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
        if ((result & TREE_CHANGED) != 0) view.treeChanged();
        if ((result & NEXT_FRAME) != 0) requestFrame();
    }

    private final class Dashboard extends SurfaceView {
        final AccessibilityManager manager = getSystemService(AccessibilityManager.class);
        int pointer = NONE, focused = NONE, hovered = NONE;

        Dashboard() {
            super(GpuiActivity.this);
            setImportantForAccessibility(View.IMPORTANT_FOR_ACCESSIBILITY_YES);
        }

        @Override public boolean onTouchEvent(MotionEvent e) {
            if (!attached || !resumed) return false;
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
            nativeOnTouch(handle, action, i < 0 ? 0 : e.getX(i), i < 0 ? 0 : e.getY(i));
            if (action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_CANCEL) pointer = NONE;
            requestFrame();
            return true;
        }

        void notifyNode(int id, int type) {
            if (id == NONE || !manager.isEnabled() || getParent() == null) return;
            AccessibilityEvent event = AccessibilityEvent.obtain(type);
            event.setSource(this, id);
            event.setPackageName(getPackageName());
            event.setClassName(getClass().getName());
            getParent().requestSendAccessibilityEvent(this, event);
        }

        void treeChanged() {
            if (!manager.isEnabled()) return;
            if (focused != NONE && nativeNode(handle, focused, new int[8]) == null) {
                notifyNode(focused, AccessibilityEvent.TYPE_VIEW_ACCESSIBILITY_FOCUS_CLEARED);
                focused = NONE;
            }
            if (hovered != NONE && nativeNode(handle, hovered, new int[8]) == null) hovered = NONE;
            sendAccessibilityEvent(AccessibilityEvent.TYPE_WINDOW_CONTENT_CHANGED);
        }

        @Override public boolean dispatchHoverEvent(MotionEvent event) {
            if (!attached || !manager.isTouchExplorationEnabled()) return super.dispatchHoverEvent(event);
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
                    if (attached) for (int child : nativeIds(handle)) host.addChild(Dashboard.this, child);
                    return host;
                }
                if (!attached) return null;
                int[] data = new int[8];
                String label = nativeNode(handle, id, data);
                if (label == null) return null;
                AccessibilityNodeInfo node = AccessibilityNodeInfo.obtain(Dashboard.this, id);
                node.setParent(Dashboard.this);
                node.setPackageName(getPackageName());
                int role = data[4];
                node.setClassName(role == BUTTON ? "android.widget.Button" : role == SWITCH ?
                    "android.widget.Switch" : role == DIALOG ? "android.app.Dialog" : "android.widget.TextView");
                node.setContentDescription(label);
                node.setEnabled(data[5] == 0);
                node.setCheckable(role == SWITCH);
                node.setChecked(data[6] != 0);
                node.setFocused(data[7] != 0);
                node.setClickable(node.isEnabled() && (role == BUTTON || role == SWITCH));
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
                if (type == AccessibilityNodeInfo.FOCUS_INPUT && attached) {
                    int[] data = new int[8];
                    for (int id : nativeIds(handle))
                        if (nativeNode(handle, id, data) != null && data[7] != 0) return createAccessibilityNodeInfo(id);
                }
                return null;
            }

            @Override public boolean performAction(int id, int action, Bundle args) {
                if (id == HOST_VIEW_ID) return Dashboard.this.performAccessibilityAction(action, args);
                if (!attached || !resumed || nativeNode(handle, id, new int[8]) == null) return false;
                if (action == AccessibilityNodeInfo.ACTION_CLICK && nativeClick(handle, id)) {
                    requestFrame();
                    notifyNode(id, AccessibilityEvent.TYPE_VIEW_CLICKED);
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
