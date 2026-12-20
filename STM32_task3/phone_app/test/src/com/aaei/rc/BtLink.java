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
