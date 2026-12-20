package com.aaei.rc;

import android.content.Context;
import android.graphics.Canvas;
import android.graphics.Color;
import android.graphics.LinearGradient;
import android.graphics.Paint;
import android.graphics.Path;
import android.graphics.RectF;
import android.graphics.Shader;
import android.os.Handler;
import android.os.Looper;
import android.view.MotionEvent;
import android.view.View;

/**
 * 全部界面自绘，键位布局（横屏）：
 *
 *   ┌───────────────┬──────────────────┬───────────────┐
 *   │               │  ──●──── 限速 ──  │               │
 *   │   [ 前进 ]    │   速度 / 里程    │   [左] [右]   │
 *   │               │                  │               │
 *   │   [ 后退 ]    │                  │               │
 *   └───────────────┴──────────────────┴───────────────┘
 *
 * 左侧区域集中放"前进/后退"（上下两个大键），
 * 右侧区域集中放"左转/右转"（左右两个大键），
 * 正中间偏上是"最高速度"滑条（0~100），正中间显示速度（cm/s）和累计里程（m）。
 *
 * 油门由滑条决定：前进 = +滑条值、后退 = -滑条值（前进/后退都受限速约束），
 * 行驶中拖动滑条，油门目标立即变化，车端速度环会加速/减速到新的限速并匀速行驶。
 * 按住方向键时值变化立刻发送，之后每 300ms 心跳一次 "$M,油门,转向"，
 * 松手立刻发 "$M,0,0"，配合单片机 1500ms 超时，断连也不会跑飞。
 */
public class CarView extends View implements BtLink.Listener {

    private static final int FWD = 0, BACK = 1, TL = 2, TR = 3;

    private final BtLink bt;
    private final Handler h = new Handler(Looper.getMainLooper());

    private final Paint fill = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint stroke = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Paint text = new Paint(Paint.ANTI_ALIAS_FLAG);
    private final Path tri = new Path();
    private final RectF tmp = new RectF();

    private float w, hgt, cx, cy;
    private final RectF[] rect = {
            new RectF(), new RectF(), new RectF(), new RectF()
    };
    private final boolean[] pressed = new boolean[4];
    private float corner;          // 圆角半径

    private int throttle = 0;      // -100..100
    private int steer = 0;         // -100..100

    /** 限速滑条的值 0~100：前进/后退的最大油门（默认 100 = 满速） */
    private int maxSpeed = 100;
    /** 正在拖动滑条的那根手指的 id（-1 表示没有） */
    private int sliderPointer = -1;

    /** 滑条几何（onSizeChanged 里算）：位于屏幕中心偏上，夹在左右按键组之间 */
    private float sliderX0, sliderX1, sliderY, sliderR;
    private final RectF sliderArea = new RectF();

    private float speedCm = 0;     // 回传速度 cm/s
    private float speedShow = 0;   // 平滑后的显示值
    private float mileageCm = 0;   // 累计里程
    private long lastTick = 0;

    private String statusText = "正在连接...";
    private boolean connected = false;

    /** 按住不放时的周期刷新（300ms，车端 1500ms 超时才断流）
     *  心跳只启动一次：若每个触摸事件都 remove+post，手指轻微移动会让心跳永远等不到执行，
     *  车端 1.5s 收不到指令就会判定断流 —— 这正是"满速时突然顿一下"的元凶 */
    private boolean hbRunning = false;
    private final Runnable repeat = new Runnable() {
        @Override
        public void run() {
            if (anyPressed()) {
                send();
                h.postDelayed(this, 300);
            } else {
                hbRunning = false;
            }
        }
    };

    public CarView(Context c, BtLink link) {
        super(c);
        bt = link;
        setKeepScreenOn(true);
    }

    /* ==================== 尺寸与键位 ==================== */
    @Override
    protected void onSizeChanged(int nw, int nh, int ow, int oh) {
        super.onSizeChanged(nw, nh, ow, oh);
        w = nw;
        hgt = nh;
        cx = w / 2f;
        cy = hgt / 2f;
        corner = Math.min(w, hgt) * 0.045f;

        float gap = Math.min(w, hgt) * 0.035f;

        /* 左侧：前进 / 后退，上下排列 */
        float lw = Math.min(w * 0.25f, hgt * 0.55f);
        float lx = w * 0.05f;
        float bh = hgt * 0.32f;
        rect[FWD].set(lx, cy - gap / 2f - bh, lx + lw, cy - gap / 2f);
        rect[BACK].set(lx, cy + gap / 2f, lx + lw, cy + gap / 2f + bh);

        /* 右侧：左转 / 右转，左右排列 */
        float rw = Math.min(w * 0.155f, hgt * 0.34f);
        float ex = w * 0.95f;
        float ry0 = cy - hgt * 0.30f;
        float ry1 = cy + hgt * 0.30f;
        rect[TR].set(ex - rw, ry0, ex, ry1);
        rect[TL].set(ex - rw - gap - rw, ry0, ex - rw - gap, ry1);

        /* 中心偏上：限速滑条。在左右按键组之间的空档里居中——右侧按键组更宽，所以整体比屏幕中心略靠左；
           宽度也收一点，滑块拖到最右端(100)时不会顶到右转键 */
        float edge = hgt * 0.03f;
        float leftBound = lx + lw;                 // 左侧按键右缘
        float rightBound = ex - rw - gap - rw;     // 右侧按键组左缘
        float sliderCx = (leftBound + rightBound) / 2f;       // 空档中点（比屏幕中心靠左）
        float half = Math.min(sliderCx - leftBound, rightBound - sliderCx) - edge;
        float sw = Math.min(Math.min(w * 0.24f, hgt * 0.58f), 2f * half);
        if (sw < 0) sw = 0;
        sliderX0 = sliderCx - sw / 2f;
        sliderX1 = sliderCx + sw / 2f;
        sliderY = cy - hgt * 0.24f;                // 中心偏上（速度数字的上方）
        sliderR = hgt * 0.042f;                    // 滑块半径
        // 触摸热区：轨道左右各放宽一个滑块半径，但绝不伸进左右按键（含其 2% 放大热区）
        float hotL = Math.max(sliderX0 - sliderR, leftBound + hgt * 0.02f);
        float hotR = Math.min(sliderX1 + sliderR, rightBound - hgt * 0.02f);
        // 纵向：上到标题下沿、下到滑块下沿为止（留足余量，但不压到下面的速度数字）
        sliderArea.set(hotL, sliderY - hgt * 0.085f, hotR, sliderY + hgt * 0.06f);
    }

    /* ==================== 绘制 ==================== */
    @Override
    protected void onDraw(Canvas cv) {
        // 背景
        fill.setShader(new LinearGradient(0, 0, 0, hgt,
                Color.rgb(10, 14, 19), Color.rgb(20, 30, 40), Shader.TileMode.CLAMP));
        cv.drawRect(0, 0, w, hgt, fill);
        fill.setShader(null);

        drawButtons(cv);
        drawHud(cv);
        drawSlider(cv);
        drawStatus(cv);
    }

    private void drawButtons(Canvas cv) {
        for (int i = 0; i < 4; i++) {
            boolean on = pressed[i];
            RectF r = rect[i];

            // 底板
            fill.setStyle(Paint.Style.FILL);
            fill.setColor(on ? Color.rgb(47, 208, 122) : Color.rgb(26, 36, 48));
            cv.drawRoundRect(r, corner, corner, fill);

            // 描边
            stroke.setStyle(Paint.Style.STROKE);
            stroke.setStrokeWidth(Math.min(w, hgt) * 0.006f);
            stroke.setColor(on ? Color.rgb(120, 255, 190) : Color.rgb(52, 74, 96));
            cv.drawRoundRect(r, corner, corner, stroke);

            // 箭头
            float cxb = r.centerX();
            float cyb = r.centerY() - r.height() * 0.12f;
            float a = Math.min(r.width(), r.height()) * 0.16f;   // 箭头半高
            float b = a * 0.85f;                                  // 箭头半宽

            tri.reset();
            switch (i) {
                case FWD:
                    tri.moveTo(cxb, cyb - a);
                    tri.lineTo(cxb - b, cyb + a * 0.6f);
                    tri.lineTo(cxb + b, cyb + a * 0.6f);
                    break;
                case BACK:
                    tri.moveTo(cxb, cyb + a);
                    tri.lineTo(cxb - b, cyb - a * 0.6f);
                    tri.lineTo(cxb + b, cyb - a * 0.6f);
                    break;
                case TL:
                    tri.moveTo(cxb - a, cyb);
                    tri.lineTo(cxb + a * 0.6f, cyb - b);
                    tri.lineTo(cxb + a * 0.6f, cyb + b);
                    break;
                default:
                    tri.moveTo(cxb + a, cyb);
                    tri.lineTo(cxb - a * 0.6f, cyb - b);
                    tri.lineTo(cxb - a * 0.6f, cyb + b);
                    break;
            }
            tri.close();
            fill.setStyle(Paint.Style.FILL);
            fill.setColor(on ? Color.rgb(6, 30, 16) : Color.rgb(228, 240, 252));
            cv.drawPath(tri, fill);

            // 文字标签
            text.setTypeface(android.graphics.Typeface.DEFAULT);
            text.setTextAlign(Paint.Align.CENTER);
            text.setTextSize(hgt * 0.052f);
            text.setColor(on ? Color.rgb(6, 30, 16) : Color.rgb(150, 175, 200));
            cv.drawText(label(i), cxb, r.bottom - r.height() * 0.12f, text);
        }
    }

    private static String label(int i) {
        switch (i) {
            case FWD: return "前进";
            case BACK: return "后退";
            case TL: return "左转";
            default: return "右转";
        }
    }

    private void drawHud(Canvas cv) {
        // 速度（正中）
        text.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        text.setTextAlign(Paint.Align.CENTER);
        text.setTextSize(hgt * 0.28f);
        text.setColor(Color.WHITE);
        cv.drawText(String.format("%.0f", speedShow), cx, cy + hgt * 0.02f, text);

        text.setTypeface(android.graphics.Typeface.DEFAULT);
        text.setTextSize(hgt * 0.055f);
        text.setColor(Color.rgb(120, 170, 210));
        cv.drawText("cm/s", cx, cy + hgt * 0.085f, text);

        // 里程
        text.setTextSize(hgt * 0.075f);
        text.setColor(Color.rgb(205, 218, 232));
        cv.drawText(String.format("里程  %.2f m", mileageCm / 100f), cx, cy + hgt * 0.21f, text);

        // 油门 / 转向 状态条（放在正下方中间，不挡按键）
        float barW = Math.min(w * 0.20f, hgt * 0.42f);
        float barH = hgt * 0.016f;
        float x0 = cx - barW / 2f;
        float y0 = cy + hgt * 0.28f;

        fill.setColor(Color.rgb(38, 52, 66));
        cv.drawRoundRect(x0, y0, x0 + barW, y0 + barH, barH / 2, barH / 2, fill);
        fill.setColor(throttle >= 0 ? Color.rgb(47, 208, 122) : Color.rgb(232, 150, 60));
        cv.drawRoundRect(x0 + barW / 2f, y0,
                x0 + barW / 2f + barW / 2f * (throttle / 100f), y0 + barH, barH / 2, barH / 2, fill);

        float y1 = y0 + barH * 2.4f;
        fill.setColor(Color.rgb(38, 52, 66));
        cv.drawRoundRect(x0, y1, x0 + barW, y1 + barH, barH / 2, barH / 2, fill);
        fill.setColor(Color.rgb(90, 170, 240));
        cv.drawRoundRect(x0 + barW / 2f, y1,
                x0 + barW / 2f + barW / 2f * (steer / 100f), y1 + barH, barH / 2, barH / 2, fill);
    }

    /** 限速滑条：标题 + 数值 + 轨道 + 刻度 + 滑块（位于中心偏上） */
    private void drawSlider(Canvas cv) {
        float labelY = sliderY - hgt * 0.095f;
        String tip = "最高速度";
        String val = String.valueOf(maxSpeed);

        // 标题和数值拼在一起居中：灰字"最高速度" + 绿字数值
        text.setTypeface(android.graphics.Typeface.DEFAULT);
        text.setTextSize(hgt * 0.046f);
        text.setTextAlign(Paint.Align.LEFT);
        float wTip = text.measureText(tip + " ");
        text.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        float wVal = text.measureText(val);
        float sx = (sliderX0 + sliderX1) / 2f - (wTip + wVal) / 2f;   // 标题跟滑条一起居中（不再按屏幕中心）

        text.setTypeface(android.graphics.Typeface.DEFAULT);
        text.setColor(Color.rgb(150, 175, 200));
        cv.drawText(tip, sx, labelY, text);

        text.setTypeface(android.graphics.Typeface.DEFAULT_BOLD);
        text.setColor(Color.rgb(47, 208, 122));
        cv.drawText(val, sx + wTip, labelY, text);

        // 轨道
        float th = hgt * 0.030f;
        float rr = th / 2f;
        fill.setStyle(Paint.Style.FILL);
        fill.setColor(Color.rgb(38, 52, 66));
        cv.drawRoundRect(sliderX0, sliderY - rr, sliderX1, sliderY + rr, rr, rr, fill);

        // 已选中的部分（绿）
        float tx = sliderX0 + (sliderX1 - sliderX0) * maxSpeed / 100f;
        if (tx > sliderX0 + rr) {
            fill.setColor(Color.rgb(47, 208, 122));
            cv.drawRoundRect(sliderX0, sliderY - rr, tx, sliderY + rr, rr, rr, fill);
        }

        // 刻度线（每 10 一格，0/50/100 长一些）
        stroke.setStyle(Paint.Style.STROKE);
        stroke.setStrokeWidth(Math.max(2f, hgt * 0.004f));
        stroke.setColor(Color.rgb(58, 80, 102));
        for (int k = 0; k <= 10; k++) {
            float x = sliderX0 + (sliderX1 - sliderX0) * k / 10f;
            float len = (k % 5 == 0) ? hgt * 0.018f : hgt * 0.010f;
            cv.drawLine(x, sliderY + rr + hgt * 0.010f, x, sliderY + rr + hgt * 0.010f + len, stroke);
        }

        // 滑块
        fill.setStyle(Paint.Style.FILL);
        fill.setColor(Color.rgb(240, 248, 255));
        cv.drawCircle(tx, sliderY, sliderR, fill);
        fill.setColor(Color.rgb(47, 208, 122));
        cv.drawCircle(tx, sliderY, sliderR * 0.52f, fill);
    }

    private void drawStatus(Canvas cv) {
        text.setTypeface(android.graphics.Typeface.DEFAULT);
        text.setTextAlign(Paint.Align.LEFT);
        text.setTextSize(hgt * 0.045f);

        fill.setColor(connected ? Color.rgb(47, 208, 122) : Color.rgb(232, 90, 90));
        cv.drawCircle(w * 0.03f, hgt * 0.055f, hgt * 0.011f, fill);

        text.setColor(connected ? Color.rgb(160, 235, 200) : Color.rgb(235, 170, 170));
        cv.drawText(statusText, w * 0.045f, hgt * 0.072f, text);

        text.setTextAlign(Paint.Align.RIGHT);
        text.setColor(Color.rgb(110, 130, 150));
        cv.drawText("AEAI  CAR v5", w * 0.97f, hgt * 0.072f, text);
    }

    /* ==================== 触摸 ==================== */
    @Override
    public boolean onTouchEvent(MotionEvent e) {
        int action = e.getActionMasked();
        int idx = e.getActionIndex();

        // 点左上角状态区 = 重连
        if (action == MotionEvent.ACTION_DOWN) {
            if (e.getY() < hgt * 0.11f && e.getX() < w * 0.45f) {
                bt.close();
                bt.connectAsync();
                return true;
            }
        }

        /* ---------- 限速滑条：按手指 id 跟踪，和方向键互不干扰 ---------- */
        if (action == MotionEvent.ACTION_DOWN || action == MotionEvent.ACTION_POINTER_DOWN) {
            // 还没人拖滑条时，落在滑条热区里的这根手指接管滑条
            if (sliderPointer < 0 && sliderArea.contains(e.getX(idx), e.getY(idx))) {
                sliderPointer = e.getPointerId(idx);
            }
        }
        if (sliderPointer >= 0) {
            if (action == MotionEvent.ACTION_MOVE || action == MotionEvent.ACTION_DOWN
                    || action == MotionEvent.ACTION_POINTER_DOWN) {
                int si = e.findPointerIndex(sliderPointer);
                if (si >= 0) setSliderByX(e.getX(si));      // 手指 x 决定 0~100
            } else if (action == MotionEvent.ACTION_CANCEL
                    || ((action == MotionEvent.ACTION_UP || action == MotionEvent.ACTION_POINTER_UP)
                        && e.getPointerId(idx) == sliderPointer)) {
                sliderPointer = -1;                         // 手指抬起：滑条松手
            }
        }

        int skip = (action == MotionEvent.ACTION_POINTER_UP) ? idx : -1;

        boolean any = false;
        for (int i = 0; i < 4; i++) pressed[i] = false;

        if (action != MotionEvent.ACTION_UP && action != MotionEvent.ACTION_CANCEL) {
            for (int i = 0; i < e.getPointerCount(); i++) {
                if (i == skip) continue;
                if (e.getPointerId(i) == sliderPointer) continue;      // 拖滑条的手指不算按键
                int b = hit(e.getX(i), e.getY(i));
                if (b >= 0) {
                    pressed[b] = true;
                    any = true;
                }
            }
        }

        int oldThr = throttle, oldSteer = steer;
        // 油门大小 = 滑条值：前进 +maxSpeed、后退 -maxSpeed（两个方向都不超过滑条限速）
        int drive = (pressed[FWD] ? 1 : 0) - (pressed[BACK] ? 1 : 0);
        throttle = drive * maxSpeed;
        steer = (pressed[TL] ? -100 : 0) + (pressed[TR] ? 100 : 0);

        if (any) {
            if (throttle != oldThr || steer != oldSteer) send();   // 值变了立刻发，响应最快
            if (!hbRunning) {                                      // 心跳只启动一次，不被 MOVE 事件推迟
                hbRunning = true;
                h.postDelayed(repeat, 300);
            }
        } else if (oldThr != 0 || oldSteer != 0) {
            hbRunning = false;
            h.removeCallbacks(repeat);
            send();                                                // 松手：油门转向归零
        }
        invalidate();
        return true;
    }

    /** 手指 x 坐标 → 限速值 0~100（超出轨道两端自动夹紧） */
    private void setSliderByX(float x) {
        if (sliderX1 <= sliderX0) return;
        float t = (x - sliderX0) / (sliderX1 - sliderX0);
        int v = Math.round(t * 100f);
        if (v < 0) v = 0;
        if (v > 100) v = 100;
        maxSpeed = v;
    }

    /** 命中检测：略微放大按键区域，方便手指按到边缘 */
    private int hit(float x, float y) {
        float tol = Math.min(w, hgt) * 0.02f;
        for (int i = 0; i < 4; i++) {
            tmp.set(rect[i]);
            tmp.inset(-tol, -tol);
            if (tmp.contains(x, y)) return i;
        }
        return -1;
    }

    private boolean anyPressed() {
        return pressed[FWD] || pressed[BACK] || pressed[TL] || pressed[TR];
    }

    /** 发送一帧遥控指令 */
    private void send() {
        bt.send("$M," + throttle + "," + steer);
    }

    /* ==================== 蓝牙回调 ==================== */
    @Override
    public void onStatus(String text, boolean ok) {
        statusText = text;
        connected = ok;
        invalidate();
    }

    @Override
    public void onTelemetry(float sp, float servo, int mode, int running) {
        long now = System.currentTimeMillis();
        if (lastTick != 0) {
            float dt = (now - lastTick) / 1000f;
            if (dt > 0 && dt < 1f) mileageCm += Math.abs(speedShow) * dt;
        }
        lastTick = now;

        speedCm = sp;
        speedShow = speedShow * 0.5f + speedCm * 0.5f;    // 回传 4Hz，取一半做平滑，响应快又不抖
        invalidate();
    }
}
