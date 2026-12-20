package com.aaei.rc;

import android.bluetooth.BluetoothAdapter;
import android.bluetooth.BluetoothDevice;
import android.bluetooth.BluetoothSocket;
import android.content.Context;
import android.os.Handler;
import android.os.Looper;

import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.Set;
import java.util.UUID;
import java.util.concurrent.LinkedBlockingQueue;

/**
 * 蓝牙串口(SPP)连接管理
 * 负责：查找已配对的 HC-05 → 建立连接 → 收发数据 → 解析回传帧
 *
 * 回传帧格式(与单片机 Protocol_BuildTelemetry 一致)：
 *   $T,mode,running,x,y,yaw,pitch,roll,speed,servo,targetX,targetY\r\n
 */
public class BtLink {

    /** 回调：状态变化 + 收到遥测 */
    public interface Listener {
        void onStatus(String text, boolean connected);
        void onTelemetry(float speed, float servo, int mode, int running);
    }

    /** 标准蓝牙串口服务 UUID */
    private static final UUID SPP_UUID =
            UUID.fromString("00001101-0000-1000-8000-00805F9B34FB");

    private final Context ctx;
    private final Handler ui = new Handler(Looper.getMainLooper());

    private BluetoothAdapter adapter;
    private BluetoothSocket socket;
    private volatile OutputStream out;
    private volatile boolean connected;
    private volatile boolean connecting;
    private Listener listener;

    /** 发送队列：UI 线程只入队，真正写串口交给后台线程，避免界面卡顿 */
    private final LinkedBlockingQueue<String> txq = new LinkedBlockingQueue<String>(16);

    public BtLink(Context c) {
        ctx = c;
        startWriter();
    }

    /** 后台写线程：从队列取命令写进蓝牙串口 */
    private void startWriter() {
        Thread t = new Thread(new Runnable() {
            @Override
            public void run() {
                while (true) {
                    String s;
                    try {
                        s = txq.take();
                    } catch (InterruptedException e) {
                        return;
                    }
                    OutputStream o = out;
                    if (o == null || !connected) continue;
                    try {
                        o.write(s.getBytes("US-ASCII"));
                        o.write('\r');
                        o.write('\n');
                        o.flush();
                    } catch (IOException e) {
                        /* 断线时静默丢弃，重连后继续用新 socket */
                    }
                }
            }
        }, "bt-writer");
        t.setDaemon(true);
        t.start();
    }

    public void setListener(Listener l) {
        listener = l;
    }

    public boolean isConnected() {
        return connected;
    }

    /** 后台线程连接已配对的蓝牙模块 */
    public void connectAsync() {
        if (connecting || connected) return;

        adapter = BluetoothAdapter.getDefaultAdapter();
        if (adapter == null) {
            status("本机不支持蓝牙", false);
            return;
        }
        if (!adapter.isEnabled()) {
            status("请先打开手机蓝牙", false);
            return;
        }

        connecting = true;
        status("正在连接...", false);

        new Thread(new Runnable() {
            @Override
            public void run() {
                doConnect();
            }
        }, "bt-connect").start();
    }

    private void doConnect() {
        try {
            BluetoothDevice target = pickDevice();
            if (target == null) {
                connecting = false;
                status("没有已配对设备\n请先在系统蓝牙里配对 HC-05", false);
                return;
            }

            adapter.cancelDiscovery();
            socket = target.createInsecureRfcommSocketToServiceRecord(SPP_UUID);
            socket.connect();
            out = socket.getOutputStream();

            connected = true;
            connecting = false;
            status("已连接 " + safeName(target), true);

            readLoop(socket.getInputStream());      // 阻塞在这里读数据
        } catch (Exception e) {
            connecting = false;
            status("连接失败：" + e.getMessage(), false);
            close();
        }
    }

    /** 优先选名字里带 HC/BT/CAR 的设备，否则取第一个已配对设备 */
    private BluetoothDevice pickDevice() {
        try {
            Set<BluetoothDevice> bonded = adapter.getBondedDevices();
            if (bonded == null || bonded.isEmpty()) return null;

            BluetoothDevice first = null;
            for (BluetoothDevice d : bonded) {
                if (first == null) first = d;
                String n = safeName(d).toUpperCase();
                if (n.contains("HC") || n.contains("BT") || n.contains("CAR") || n.contains("车")) {
                    return d;
                }
            }
            return first;
        } catch (SecurityException e) {
            return null;
        }
    }

    private static String safeName(BluetoothDevice d) {
        try {
            String n = d.getName();
            return n == null ? d.getAddress() : n;
        } catch (SecurityException e) {
            return d.getAddress();
        }
    }

    /** 读线程：按行拆分，解析 $T 遥测帧 */
    private void readLoop(InputStream in) {
        byte[] buf = new byte[256];
        StringBuilder line = new StringBuilder();

        try {
            int n;
            while ((n = in.read(buf)) > 0) {
                for (int i = 0; i < n; i++) {
                    char c = (char) (buf[i] & 0xFF);
                    if (c == '\n' || c == '\r') {
                        if (line.length() > 0) {
                            parse(line.toString());
                            line.setLength(0);
                        }
                    } else {
                        if (line.length() < 120) line.append(c);
                        else line.setLength(0);
                    }
                }
            }
        } catch (IOException ignored) {
        } finally {
            connected = false;
            status("连接已断开（点击顶部重连）", false);
        }
    }

    /** 解析一帧：$T,mode,running,x,y,yaw,pitch,roll,speed,servo,tx,ty */
    private void parse(String s) {
        if (!s.startsWith("$T,")) return;

        String[] f = s.split(",");
        if (f.length < 10) return;

        try {
            int mode = (int) Float.parseFloat(f[1].trim());
            int running = (int) Float.parseFloat(f[2].trim());
            float speed = Float.parseFloat(f[8].trim());
            float servo = Float.parseFloat(f[9].trim());

            final float fs = speed, fv = servo;
            final int fm = mode, fr = running;
            ui.post(new Runnable() {
                @Override
                public void run() {
                    if (listener != null) listener.onTelemetry(fs, fv, fm, fr);
                }
            });
        } catch (NumberFormatException ignored) {
        }
    }

    /** 发送一行命令：只保留最新一帧。
     *  链路慢时旧命令会积压，等通道恢复后一股脑发出，车会在"过一会儿"后执行早已过时的动作，
     *  所以这里每次只留最新状态，过期的直接丢掉 */
    public void send(String cmd) {
        if (!connected || out == null) return;
        txq.clear();
        txq.offer(cmd);
    }

    private void status(final String text, final boolean ok) {
        ui.post(new Runnable() {
            @Override
            public void run() {
                if (listener != null) listener.onStatus(text, ok);
            }
        });
    }

    public void close() {
        connected = false;
        connecting = false;
        txq.clear();
        try {
            if (out != null) out.close();
        } catch (IOException ignored) {
        }
        try {
            if (socket != null) socket.close();
        } catch (IOException ignored) {
        }
        out = null;
        socket = null;
    }
}
