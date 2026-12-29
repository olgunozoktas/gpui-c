package io.gpui.c;

import android.app.Activity;
import android.os.Bundle;
import android.view.Choreographer;
import android.view.MotionEvent;
import android.view.Surface;
import android.view.SurfaceHolder;
import android.view.SurfaceView;

public final class GpuiActivity extends Activity implements SurfaceHolder.Callback, Choreographer.FrameCallback {
    static {
        System.loadLibrary("gpui_android_app");
    }

    private static final int EV_SUSPEND = 12;
    private static final int EV_RESUME = 13;
    private static final int EV_MEMORY_WARNING = 16;

    private boolean running = false;

    private native void nativeOnSurfaceCreated(Surface surface, int width, int height, float density);
    private native void nativeOnSurfaceDestroyed();
    private native boolean nativeStepFrame(double nowSec);
    private native void nativeOnLifecycle(int kind);
    private native void nativeOnTouch(int action, int pointerId, float x, float y);

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        SurfaceView view = new SurfaceView(this);
        view.getHolder().addCallback(this);
        view.setOnTouchListener((v, ev) -> {
            int idx = ev.getActionIndex();
            int pid = ev.getPointerId(idx);
            int act = ev.getActionMasked();
            int mapped = (act == MotionEvent.ACTION_DOWN || act == MotionEvent.ACTION_POINTER_DOWN) ? 0
                       : (act == MotionEvent.ACTION_UP || act == MotionEvent.ACTION_POINTER_UP) ? 1
                       : (act == MotionEvent.ACTION_MOVE) ? 2 : 3;
            nativeOnTouch(mapped, pid, ev.getX(idx), ev.getY(idx));
            if (running) {
                Choreographer.getInstance().postFrameCallback(this);
            }
            return true;
        });
        setContentView(view);
    }

    @Override
    public void surfaceCreated(SurfaceHolder holder) {
        android.graphics.Rect r = holder.getSurfaceFrame();
        nativeOnSurfaceCreated(holder.getSurface(), r.width(), r.height(), getResources().getDisplayMetrics().density);
        running = true;
        Choreographer.getInstance().postFrameCallback(this);
    }

    @Override
    public void surfaceChanged(SurfaceHolder holder, int format, int width, int height) {
        nativeOnSurfaceCreated(holder.getSurface(), width, height, getResources().getDisplayMetrics().density);
    }

    @Override
    public void surfaceDestroyed(SurfaceHolder holder) {
        running = false;
        nativeOnSurfaceDestroyed();
    }

    @Override
    protected void onPause() {
        super.onPause();
        running = false;
        nativeOnLifecycle(EV_SUSPEND);
    }

    @Override
    protected void onResume() {
        super.onResume();
        running = true;
        nativeOnLifecycle(EV_RESUME);
        Choreographer.getInstance().postFrameCallback(this);
    }

    @Override
    public void onLowMemory() {
        super.onLowMemory();
        nativeOnLifecycle(EV_MEMORY_WARNING);
    }

    @Override
    public void doFrame(long frameTimeNanos) {
        if (!running) { return; }
        boolean needsNext = nativeStepFrame(frameTimeNanos / 1_000_000_000.0);
        if (needsNext) {
            Choreographer.getInstance().postFrameCallback(this);
        }
    }
}
