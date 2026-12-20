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
