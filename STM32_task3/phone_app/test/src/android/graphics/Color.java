package android.graphics;
public class Color {
    public static final int WHITE = 0xFFFFFFFF;
    public static int rgb(int r, int g, int b) {
        return 0xFF000000 | ((r & 0xFF) << 16) | ((g & 0xFF) << 8) | (b & 0xFF);
    }
}
