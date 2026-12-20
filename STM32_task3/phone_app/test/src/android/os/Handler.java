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
