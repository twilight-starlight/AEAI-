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
