package com.aaei.rc;

import android.Manifest;
import android.app.Activity;
import android.content.pm.PackageManager;
import android.os.Build;
import android.os.Bundle;
import android.view.Window;
import android.view.WindowManager;

/**
 * 小车遥控 App 入口
 * 横屏全屏，界面全部由 CarView 自绘：中间显示速度/里程，四周四个方向键
 */
public class MainActivity extends Activity {

    private BtLink bt;
    private CarView view;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);

        requestWindowFeature(Window.FEATURE_NO_TITLE);
        getWindow().addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON);   // 常亮
        getWindow().setFlags(WindowManager.LayoutParams.FLAG_FULLSCREEN,
                             WindowManager.LayoutParams.FLAG_FULLSCREEN);

        bt = new BtLink(this);
        view = new CarView(this, bt);
        bt.setListener(view);
        setContentView(view);

        // Android 12+ 连接蓝牙需要运行时权限
        if (Build.VERSION.SDK_INT >= 31 &&
            checkSelfPermission(Manifest.permission.BLUETOOTH_CONNECT) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(new String[]{
                    Manifest.permission.BLUETOOTH_CONNECT,
                    Manifest.permission.BLUETOOTH_SCAN}, 1);
        } else {
            bt.connectAsync();      // 直接连已配对的 HC-05
        }
    }

    @Override
    public void onRequestPermissionsResult(int code, String[] p, int[] r) {
        super.onRequestPermissionsResult(code, p, r);
        bt.connectAsync();
    }

    @Override
    protected void onDestroy() {
        if (bt != null) bt.close();
        super.onDestroy();
    }
}
