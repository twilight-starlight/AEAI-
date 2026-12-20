package android.view;
import android.content.Context;
import android.graphics.Canvas;
public class View {
    public View(Context c) {}
    protected void onSizeChanged(int w, int h, int ow, int oh) {}
    protected void onDraw(Canvas c) {}
    public void setKeepScreenOn(boolean b) {}
    public void invalidate() {}
    public boolean onTouchEvent(MotionEvent e) { return false; }
}
