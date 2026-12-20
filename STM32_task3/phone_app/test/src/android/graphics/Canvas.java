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
