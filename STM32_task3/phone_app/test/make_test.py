# -*- coding: utf-8 -*-
# 生成 CarView 触摸逻辑的 JVM 桩测试（纯 android.* 桩 + 真实 CarView.java 源码）
import os

BASE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(BASE, "src")

files = {}

files["android/content/Context.java"] = """
package android.content;
public class Context {}
"""

files["android/graphics/Paint.java"] = """
package android.graphics;
public class Paint {
    public static final int ANTI_ALIAS_FLAG = 1;
    public enum Style { FILL, STROKE }
    public enum Align { LEFT, CENTER, RIGHT }
    public int color = 0xFF000000;
    public Paint() {}
    public Paint(int flags) {}
    public void setStyle(Style s) {}
    public void setColor(int c) { color = c; }
    public void setStrokeWidth(float w) {}
    public void setTextSize(float s) {}
    public void setTextAlign(Align a) {}
    public void setTypeface(Typeface t) {}
    public void setShader(Shader s) {}
    public float measureText(String s) { return s == null ? 0f : s.length() * 10f; }
}
"""

files["android/graphics/Typeface.java"] = """
package android.graphics;
public class Typeface {
    public static final Typeface DEFAULT = new Typeface();
    public static final Typeface DEFAULT_BOLD = new Typeface();
}
"""

files["android/graphics/Color.java"] = """
package android.graphics;
public class Color {
    public static final int WHITE = 0xFFFFFFFF;
    public static int rgb(int r, int g, int b) {
        return 0xFF000000 | ((r & 0xFF) << 16) | ((g & 0xFF) << 8) | (b & 0xFF);
    }
}
"""

files["android/graphics/Shader.java"] = """
package android.graphics;
public class Shader {
    public enum TileMode { CLAMP }
}
"""

files["android/graphics/LinearGradient.java"] = """
package android.graphics;
public class LinearGradient extends Shader {
    public LinearGradient(float x0, float y0, float x1, float y1, int c0, int c1, TileMode m) {}
}
"""

files["android/graphics/RectF.java"] = """
package android.graphics;
public class RectF {
    public float left, top, right, bottom;
    public RectF() {}
    public RectF(float l, float t, float r, float b) { left = l; top = t; right = r; bottom = b; }
    public void set(float l, float t, float r, float b) { left = l; top = t; right = r; bottom = b; }
    public void set(RectF o) { left = o.left; top = o.top; right = o.right; bottom = o.bottom; }
    public boolean contains(float x, float y) { return x >= left && x <= right && y >= top && y <= bottom; }
    public void inset(float dx, float dy) { left += dx; top += dy; right -= dx; bottom -= dy; }
    public float width() { return right - left; }
    public float height() { return bottom - top; }
    public float centerX() { return (left + right) / 2f; }
    public float centerY() { return (top + bottom) / 2f; }
}
"""

files["android/graphics/Path.java"] = """
package android.graphics;
public class Path {
    public void reset() {}
    public void moveTo(float x, float y) {}
    public void lineTo(float x, float y) {}
    public void close() {}
}
"""

files["android/graphics/Canvas.java"] = """
package android.graphics;
import java.util.ArrayList;
import java.util.List;
public class Canvas {
    /** 记录画过的圆：[cx, cy, r, color]，供测试检查滑块位置 */
    public static final List<float[]> circles = new ArrayList<float[]>();
    public void drawRect(float l, float t, float r, float b, Paint p) {}
    public void drawRoundRect(RectF r, float rx, float ry, Paint p) {}
    public void drawRoundRect(float l, float t, float r, float b, float rx, float ry, Paint p) {}
    public void drawPath(Path path, Paint p) {}
    public void drawText(String s, float x, float y, Paint p) {}
    public void drawCircle(float cx, float cy, float r, Paint p) {
        circles.add(new float[]{cx, cy, r, p.color});
    }
    public void drawLine(float x0, float y0, float x1, float y1, Paint p) {}
}
"""

files["android/os/Looper.java"] = """
package android.os;
public class Looper {
    private static final Looper MAIN = new Looper();
    public static Looper getMainLooper() { return MAIN; }
}
"""

files["android/os/Handler.java"] = """
package android.os;
import java.util.ArrayList;
import java.util.List;
public class Handler {
    /** 虚拟时钟（ms），测试里手动推进 */
    public static long now = 0;
    private static final List<Object[]> Q = new ArrayList<Object[]>();
    public Handler(Looper l) {}
    public boolean postDelayed(Runnable r, long delay) {
        Q.add(new Object[]{r, now + delay});
        return true;
    }
    public void removeCallbacks(Runnable r) {
        for (int i = Q.size() - 1; i >= 0; i--) if (Q.get(i)[0] == r) Q.remove(i);
    }
    public static void reset() { Q.clear(); now = 0; }
    public static int pending() { return Q.size(); }
    /** 把到期的 Runnable 全部执行（按到期顺序） */
    public static void runDue() {
        boolean ran = true;
        while (ran) {
            ran = false;
            int best = -1;
            long bestAt = Long.MAX_VALUE;
            for (int i = 0; i < Q.size(); i++) {
                long at = (Long) Q.get(i)[1];
                if (at <= now && at < bestAt) { bestAt = at; best = i; }
            }
            if (best >= 0) {
                Runnable r = (Runnable) Q.get(best)[0];
                Q.remove(best);
                r.run();
                ran = true;
            }
        }
    }
}
"""

files["android/view/View.java"] = """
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
"""

files["android/view/MotionEvent.java"] = """
package android.view;
public class MotionEvent {
    public static final int ACTION_DOWN = 0, ACTION_UP = 1, ACTION_MOVE = 2, ACTION_CANCEL = 3;
    public static final int ACTION_POINTER_DOWN = 5, ACTION_POINTER_UP = 6;
    private final int action, actionIndex;
    private final int[] ids;
    private final float[] xs, ys;
    public MotionEvent(int action, int actionIndex, int[] ids, float[] xs, float[] ys) {
        this.action = action; this.actionIndex = actionIndex;
        this.ids = ids; this.xs = xs; this.ys = ys;
    }
    public int getActionMasked() { return action; }
    public int getActionIndex() { return actionIndex; }
    public int getPointerCount() { return ids.length; }
    public int getPointerId(int i) { return ids[i]; }
    public int findPointerIndex(int id) {
        for (int i = 0; i < ids.length; i++) if (ids[i] == id) return i;
        return -1;
    }
    public float getX(int i) { return xs[i]; }
    public float getY(int i) { return ys[i]; }
    public float getX() { return xs[0]; }
    public float getY() { return ys[0]; }
}
"""

files["com/aaei/rc/BtLink.java"] = """
package com.aaei.rc;
import java.util.ArrayList;
import java.util.List;
/** 测试桩：只记录 CarView 发出的指令，不碰蓝牙 */
public class BtLink {
    public interface Listener {
        void onStatus(String text, boolean connected);
        void onTelemetry(float speed, float servo, int mode, int running);
    }
    public final List<String> sent = new ArrayList<String>();
    public int closed = 0, connectedCount = 0;
    public void setListener(Listener l) {}
    public void send(String cmd) { sent.add(cmd); }
    public void close() { closed++; }
    public void connectAsync() { connectedCount++; }
}
"""

files["com/aaei/rc/TestCarView.java"] = r'''
package com.aaei.rc;

import android.graphics.Canvas;
import android.os.Handler;
import android.view.MotionEvent;
import java.util.List;

/** 用桩 Android 运行时驱动真实的 CarView，验证限速滑条与方向键的触摸逻辑 */
public class TestCarView {
    static BtLink bt;
    static CarView v;
    static int pass = 0, fail = 0;

    static void check(String name, boolean ok, String detail) {
        if (ok) { pass++; System.out.println("PASS  " + name); }
        else { fail++; System.out.println("FAIL  " + name + "  " + detail); }
    }
    static void expectLast(String name, String want) {
        String got = bt.sent.isEmpty() ? "<none>" : bt.sent.get(bt.sent.size() - 1);
        check(name, want.equals(got), "want=" + want + " got=" + got);
    }
    static void expectNoNew(String name, int mark) {
        check(name, bt.sent.size() == mark, "sent=" + bt.sent.subList(mark, bt.sent.size()));
    }
    static int mark() { return bt.sent.size(); }

    static MotionEvent down(int id, float x, float y) {
        return new MotionEvent(MotionEvent.ACTION_DOWN, 0, new int[]{id}, new float[]{x}, new float[]{y});
    }
    static MotionEvent move(int id, float x, float y) {
        return new MotionEvent(MotionEvent.ACTION_MOVE, 0, new int[]{id}, new float[]{x}, new float[]{y});
    }
    static MotionEvent up(int id, float x, float y) {
        return new MotionEvent(MotionEvent.ACTION_UP, 0, new int[]{id}, new float[]{x}, new float[]{y});
    }
    static MotionEvent pDown(int idx, int[] ids, float[] xs, float[] ys) {
        return new MotionEvent(MotionEvent.ACTION_POINTER_DOWN, idx, ids, xs, ys);
    }
    static MotionEvent pUp(int idx, int[] ids, float[] xs, float[] ys) {
        return new MotionEvent(MotionEvent.ACTION_POINTER_UP, idx, ids, xs, ys);
    }
    static MotionEvent move2(int[] ids, float[] xs, float[] ys) {
        return new MotionEvent(MotionEvent.ACTION_MOVE, 0, ids, xs, ys);
    }

    static float thumbX() {
        float best = -1;
        for (float[] c : Canvas.circles) if (c[2] > 30f) best = c[0];
        return best;
    }

    static float field(String name) throws Exception {
        java.lang.reflect.Field f = CarView.class.getDeclaredField(name);
        f.setAccessible(true);
        return f.getFloat(v);
    }

    public static void main(String[] args) throws Exception {
        bt = new BtLink();
        v = new CarView(null, bt);
        v.onSizeChanged(1920, 1080, 0, 0);
        float sx0 = field("sliderX0"), sx1 = field("sliderX1"), sy = field("sliderY");
        float sxm = (sx0 + sx1) / 2f;                   // 滑条中点 -> 50
        float sx25 = sx0 + 0.25f * (sx1 - sx0);         // 25% 处
        System.out.println("sliderX0=" + sx0 + " sliderX1=" + sx1 + " sliderY=" + sy);

        // 0. 绘制
        try { v.onDraw(new Canvas()); check("onDraw() 不抛异常", true, ""); }
        catch (Throwable t) { check("onDraw() 不抛异常", false, t.toString()); }
        float tx = thumbX();
        check("初始滑块 thumb 在轨道右端(默认100)", Math.abs(tx - sx1) < 2f, "thumbX=" + tx);

        // 1. 默认滑条=100：按前进/后退都发 ±100
        v.onTouchEvent(down(0, 336, 350));  // 前进键中心
        expectLast("默认滑条100 -> 前进 $M,100,0", "$M,100,0");
        v.onTouchEvent(up(0, 336, 350));
        expectLast("松开前进 -> $M,0,0", "$M,0,0");
        v.onTouchEvent(down(0, 336, 731));  // 后退键中心
        expectLast("默认滑条100 -> 后退 $M,-100,0", "$M,-100,0");
        v.onTouchEvent(up(0, 336, 731));
        int m = mark();

        // 2. 只点滑条中点(50)：改值但不发指令，也不误触按键
        v.onTouchEvent(down(0, sxm, sy));
        v.onTouchEvent(up(0, sxm, sy));
        expectNoNew("只点滑条(中点)不发送任何指令", m);
        Canvas.circles.clear();
        v.onDraw(new Canvas());
        tx = thumbX();
        check("点滑条中点后 thumb 居中", Math.abs(tx - sxm) < 2f, "thumbX=" + tx);

        // 3. 滑条=50：前进 50、后退 -50
        v.onTouchEvent(down(0, 336, 350));
        expectLast("滑条50 -> 前进 $M,50,0", "$M,50,0");
        v.onTouchEvent(up(0, 336, 350));
        v.onTouchEvent(down(0, 336, 731));
        expectLast("滑条50 -> 后退 $M,-50,0", "$M,-50,0");
        v.onTouchEvent(up(0, 336, 731));

        // 4. 多指：按住前进的同时拖动滑条 50 -> 25 -> 100
        Handler.reset();
        v.onTouchEvent(down(0, 336, 350));
        expectLast("按住前进(滑条50) -> $M,50,0", "$M,50,0");
        int m2 = mark();
        int[] ids = {0, 1}; float[] xs = {336f, sxm}; float[] ys = {350f, sy};
        v.onTouchEvent(pDown(1, ids, xs, ys));                 // 第二指按在滑条中点(值不变)
        expectNoNew("第二指按滑条(值不变)不发送", m2);
        xs = new float[]{336f, sx25};
        v.onTouchEvent(move2(ids, xs, ys));                    // 滑条 -> 25
        expectLast("行驶中拖滑条 50->25 -> $M,25,0", "$M,25,0");
        int m3 = mark();
        v.onTouchEvent(move2(ids, new float[]{336f, sx25}, ys));
        expectNoNew("手指没动不重复发送", m3);
        v.onTouchEvent(pUp(1, ids, xs, ys));                   // 滑条手指抬起
        expectNoNew("滑条手指抬起不发送", m3);
        v.onTouchEvent(up(0, 336, 350));
        expectLast("松开前进 -> $M,0,0", "$M,0,0");

        // 5. 滑条=25 时按后退 -> -25；再把滑条拖到 100 -> -100
        v.onTouchEvent(down(0, 336, 731));
        expectLast("滑条25 -> 后退 $M,-25,0", "$M,-25,0");
        ids = new int[]{0, 1}; xs = new float[]{336f, sx1 + 20f}; ys = new float[]{731f, sy};
        v.onTouchEvent(pDown(1, ids, xs, ys));                 // 第二指按在滑条右端 -> 100
        expectLast("后退中拖滑条 25->100 -> $M,-100,0", "$M,-100,0");
        v.onTouchEvent(pUp(1, ids, xs, ys));
        v.onTouchEvent(up(0, 336, 731));
        expectLast("松开后退 -> $M,0,0", "$M,0,0");

        // 6. 方向键 + 滑条组合
        v.onTouchEvent(down(0, 1340, 540));                    // 左转
        expectLast("按左转 -> $M,0,-100", "$M,0,-100");
        ids = new int[]{0, 1}; xs = new float[]{1340f, 336f}; ys = new float[]{540f, 350f};
        v.onTouchEvent(pDown(1, ids, xs, ys));                 // 再按前进
        expectLast("左转+前进 -> $M,100,-100", "$M,100,-100");
        xs = new float[]{1100f, 336f}; ys = new float[]{100f, 350f};
        v.onTouchEvent(move2(ids, xs, ys));                    // 左转手指滑出按键
        expectLast("左转手指滑出 -> $M,100,0", "$M,100,0");
        v.onTouchEvent(pUp(1, ids, xs, ys));                   // 前进手指抬起
        expectLast("方向键全松 -> $M,0,0", "$M,0,0");
        v.onTouchEvent(pUp(0, ids, xs, ys));

        // 7. 滑条拖到最左 -> 0：按前进不应发非零油门
        v.onTouchEvent(down(0, sx0 - 20f, sy));
        v.onTouchEvent(up(0, sx0 - 20f, sy));
        int m4 = mark();
        v.onTouchEvent(down(0, 336, 350));
        expectNoNew("滑条=0 时按前进不发送非零油门", m4);
        v.onTouchEvent(up(0, 336, 350));

        // 8. 速度数字区域(滑条下方)不应被当成滑条
        v.onTouchEvent(down(0, sxm, sy));                       // 先设成 50
        v.onTouchEvent(up(0, sxm, sy));
        v.onTouchEvent(down(0, sxm, sy + 150f));                // 点/拖速度数字区
        v.onTouchEvent(move(0, sxm + 140f, sy + 150f));
        v.onTouchEvent(up(0, sxm + 140f, sy + 150f));
        v.onTouchEvent(down(0, 336, 350));
        expectLast("点速度数字区不改滑条(仍50) -> $M,50,0", "$M,50,0");
        v.onTouchEvent(up(0, 336, 350));

        // 9. 心跳：按住时每 300ms 补发一次（断流保护仍在）
        Handler.reset();
        v.onTouchEvent(down(0, 336, 350));
        int m5 = mark();
        Handler.now = 300; Handler.runDue();
        check("按住 300ms 后心跳补发一次", bt.sent.size() == m5 + 1, "sent=" + bt.sent);
        Handler.now = 600; Handler.runDue();
        check("按住 600ms 后心跳再补发一次", bt.sent.size() == m5 + 2, "sent=" + bt.sent);
        v.onTouchEvent(up(0, 336, 350));
        int m6 = mark();
        Handler.now = 900; Handler.runDue();
        expectNoNew("松手后心跳停止", m6);

        // 10. 点左上角状态区 = 重连，且不影响滑条/油门
        int closed0 = bt.closed, conn0 = bt.connectedCount;
        v.onTouchEvent(down(0, 100, 50));
        v.onTouchEvent(up(0, 100, 50));
        check("左上角点击触发重连", bt.closed == closed0 + 1 && bt.connectedCount == conn0 + 1,
              "closed=" + bt.closed + " conn=" + bt.connectedCount);

        // 11. 几何：滑条热区不与四个方向键的热区重叠（用反射读私有字段）
        try {
            java.lang.reflect.Field fr = CarView.class.getDeclaredField("rect");
            fr.setAccessible(true);
            Object[] rs = (Object[]) fr.get(v);
            java.lang.reflect.Field fs = CarView.class.getDeclaredField("sliderArea");
            fs.setAccessible(true);
            Object sa = fs.get(v);
            // 桩 RectF 提供 public 字段 left/top/right/bottom
            java.lang.reflect.Field fl = sa.getClass().getField("left");
            java.lang.reflect.Field ft = sa.getClass().getField("top");
            java.lang.reflect.Field ff = sa.getClass().getField("right");
            java.lang.reflect.Field fb = sa.getClass().getField("bottom");
            float sl = fl.getFloat(sa), st = ft.getFloat(sa), sr = ff.getFloat(sa), sb = fb.getFloat(sa);
            System.out.println("sliderArea = [" + sl + ", " + st + ", " + sr + ", " + sb + "]");
            float tol = Math.min(1920, 1080) * 0.02f;
            boolean overlap = false;
            for (Object o : rs) {
                java.lang.reflect.Field f1 = o.getClass().getField("left");
                java.lang.reflect.Field f2 = o.getClass().getField("top");
                java.lang.reflect.Field f3 = o.getClass().getField("right");
                java.lang.reflect.Field f4 = o.getClass().getField("bottom");
                float l = f1.getFloat(o) - tol, t = f2.getFloat(o) - tol;
                float r = f3.getFloat(o) + tol, b = f4.getFloat(o) + tol;
                if (sl < r && sr > l && st < b && sb > t) overlap = true;
            }
            check("滑条热区与 4 个方向键热区不重叠", !overlap, "sliderArea=" + sl + "," + st + "," + sr + "," + sb);
            check("滑条热区在中心偏上(y<中心)", (st + sb) / 2f < 1080 / 2f, "yc=" + (st + sb) / 2f);
            check("滑条轨道在左右按键之间", sl > 96 + 480 && sr < 1526.6f, "x=[" + sl + "," + sr + "]");
            // 位置：整体比屏幕中心靠左（空档居中）；thumb 在最右端也不侵入左转键热区
            java.lang.reflect.Field g1 = rs[2].getClass().getField("left");
            float tlLeft = g1.getFloat(rs[2]);
            float thumbRight = sx1 + field("sliderR");
            check("滑条整体比屏幕中心靠左", sxm < 960f - 20f, "sxm=" + sxm);
            check("thumb 在最右端(100)不侵入左转键热区", thumbRight <= tlLeft - tol + 0.01f,
                  "thumbRight=" + thumbRight + " tlHotLeft=" + (tlLeft - tol));
        } catch (Throwable t) {
            check("几何反射检查", false, t.toString());
        }

        System.out.println();
        System.out.println("==== " + pass + " passed, " + fail + " failed ====");
        if (fail > 0) System.exit(1);
    }
}
'''

for rel, content in files.items():
    p = os.path.join(ROOT, rel.replace("/", os.sep))
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, "w", encoding="utf-8", newline="\n") as f:
        f.write(content.lstrip("\n"))

# 把真实 CarView.java 复制到测试源码树（只复制，不改动原件）
src = os.path.join(BASE, "..", "src", "com", "aaei", "rc", "CarView.java")
dst = os.path.join(ROOT, "com", "aaei", "rc", "CarView.java")
with open(src, "r", encoding="utf-8") as f:
    code = f.read()
with open(dst, "w", encoding="utf-8", newline="\n") as f:
    f.write(code)

print("generated", len(files) + 1, "files ->", ROOT)
