# -*- coding: utf-8 -*-
"""
智能小车地面站（Python + tkinter + pyserial）

功能：
  1. 串口连接小车（默认 9600），实时接收 $T 遥测帧
  2. 雷达式图形界面：显示小车位置、朝向、运动轨迹、目标点
  3. 鼠标点击画面任意位置 → 发送 $G,x,y，让小车前往该点
  4. 手动遥控面板 / 键盘 WASD 遥控
  5. 数据面板显示位置、姿态、速度、舵机角

运行：python ground_station.py   （需要先 pip install pyserial）
"""

import csv
import math
import os
import queue
import threading
import time
import tkinter as tk
from tkinter import ttk, messagebox

try:
    import serial
    from serial.tools import list_ports
except ImportError:                     # 没装 pyserial 时给出提示
    serial = None
    list_ports = None


# ============================ 通信线程 ============================
class CarLink:
    """负责串口打开/关闭、后台收数据、发送指令"""

    def __init__(self, rx_queue):
        self.ser = None
        self.rx_queue = rx_queue
        self.running = False
        self.thread = None

    def ports(self):
        if list_ports is None:
            return []
        return [p.device for p in list_ports.comports()]

    def open(self, port, baud=9600):
        if serial is None:
            raise RuntimeError("未安装 pyserial，请执行: pip install pyserial")
        self.ser = serial.Serial(port, baud, timeout=0.1)
        self.running = True
        self.thread = threading.Thread(target=self._reader, daemon=True)
        self.thread.start()

    def close(self):
        self.running = False
        if self.thread is not None:
            self.thread.join(timeout=1.0)
            self.thread = None
        if self.ser is not None:
            try:
                self.ser.close()
            finally:
                self.ser = None

    def _reader(self):
        """后台一直读串口，按行拆包丢进队列"""
        buf = b""
        while self.running and self.ser is not None:
            try:
                data = self.ser.read(64)
            except Exception:
                break
            if not data:
                continue
            buf += data
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                text = line.decode("ascii", errors="ignore").strip()
                if text:
                    self.rx_queue.put(text)

    def send(self, text):
        """向小车发一条命令，自动补换行"""
        if self.ser is None:
            return False
        try:
            self.ser.write((text + "\r\n").encode("ascii"))
            return True
        except Exception:
            return False


# ============================ 主界面 ============================
class GroundStation:
    CANVAS_W = 760
    CANVAS_H = 560
    SCALE_DEFAULT = 3.0          # 1cm = 3像素
    RING_CM = 50                 # 网格环间距 50cm

    def __init__(self, root):
        self.root = root
        self.root.title("智能小车地面站 - STM32F103RCT6")
        self.root.geometry("1160x680")

        self.rx_queue = queue.Queue()
        self.link = CarLink(self.rx_queue)

        # 小车状态
        self.pos = [0.0, 0.0]        # 当前坐标 cm
        self.yaw = 0.0
        self.pitch = 0.0
        self.roll = 0.0
        self.speed = 0.0
        self.servo = 90.0
        self.mode = 0
        self.running = 0
        self.target = [0.0, 0.0]     # 目标点
        self.track = []              # 轨迹点列表
        self.scale = self.SCALE_DEFAULT

        # 自动日志（连接串口时新建 logs/gs_YYYYmmdd_HHMMSS.csv）
        self.log_f = None
        self.log_w = None
        self.log_path = None
        self.log_t0 = 0.0

        self._build_ui()
        self._refresh_ports()
        self.root.after(50, self._poll)

    # ---------------- 界面搭建 ----------------
    def _build_ui(self):
        left = ttk.Frame(self.root, padding=6)
        left.pack(side=tk.LEFT, fill=tk.BOTH, expand=True)

        # 顶部：串口连接栏
        bar = ttk.Frame(left)
        bar.pack(fill=tk.X, pady=(0, 6))

        ttk.Label(bar, text="串口:").pack(side=tk.LEFT)
        self.cmb_port = ttk.Combobox(bar, width=12, state="readonly")
        self.cmb_port.pack(side=tk.LEFT, padx=4)
        ttk.Button(bar, text="刷新", width=6, command=self._refresh_ports).pack(side=tk.LEFT)
        ttk.Label(bar, text="波特率:").pack(side=tk.LEFT, padx=(10, 2))
        self.cmb_baud = ttk.Combobox(bar, width=8, state="readonly",
                                     values=["9600", "115200", "57600", "38400"])
        self.cmb_baud.current(0)
        self.cmb_baud.pack(side=tk.LEFT)
        self.btn_conn = ttk.Button(bar, text="连接", width=8, command=self._toggle_conn)
        self.btn_conn.pack(side=tk.LEFT, padx=8)
        self.lbl_conn = ttk.Label(bar, text="未连接", foreground="red")
        self.lbl_conn.pack(side=tk.LEFT)

        # 中间：画布
        self.canvas = tk.Canvas(left, width=self.CANVAS_W, height=self.CANVAS_H,
                                bg="#050d12", highlightthickness=1,
                                highlightbackground="#224455")
        self.canvas.pack(pady=4)
        self.canvas.bind("<Button-1>", self._on_click)

        # 缩放
        sbar = ttk.Frame(left)
        sbar.pack(fill=tk.X)
        ttk.Label(sbar, text="缩放").pack(side=tk.LEFT)
        self.scale_var = tk.DoubleVar(value=self.SCALE_DEFAULT)
        ttk.Scale(sbar, from_=1.0, to=8.0, variable=self.scale_var,
                  command=self._on_scale).pack(side=tk.LEFT, fill=tk.X, expand=True, padx=6)
        ttk.Button(sbar, text="清空轨迹", command=self._clear_track).pack(side=tk.LEFT)

        # 右侧：数据 + 遥控
        right = ttk.Frame(self.root, padding=6)
        right.pack(side=tk.RIGHT, fill=tk.Y)

        box = ttk.LabelFrame(right, text="小车状态", padding=6)
        box.pack(fill=tk.X, pady=4)
        self.lbl_state = {}
        rows = [("mode", "模式"), ("run", "运行"), ("pos", "坐标(cm)"),
                ("yaw", "航向(°)"), ("pitch", "俯仰(°)"), ("roll", "横滚(°)"),
                ("speed", "速度(cm/s)"), ("servo", "舵机(°)"), ("target", "目标(cm)")]
        for i, (key, text) in enumerate(rows):
            ttk.Label(box, text=text, width=11).grid(row=i, column=0, sticky=tk.W)
            lbl = ttk.Label(box, text="-", foreground="#0066cc")
            lbl.grid(row=i, column=1, sticky=tk.W)
            self.lbl_state[key] = lbl

        ctl = ttk.LabelFrame(right, text="遥控 / 指令", padding=6)
        ctl.pack(fill=tk.X, pady=4)

        grid = ttk.Frame(ctl)
        grid.pack()
        ttk.Button(grid, text="前进 W", width=9,
                   command=lambda: self._send_remote(50, 0)).grid(row=0, column=1, pady=2)
        ttk.Button(grid, text="左转 A", width=9,
                   command=lambda: self._send_remote(40, -60)).grid(row=1, column=0, pady=2)
        ttk.Button(grid, text="停车 SPACE", width=9,
                   command=self._send_stop).grid(row=1, column=1, pady=2)
        ttk.Button(grid, text="右转 D", width=9,
                   command=lambda: self._send_remote(40, 60)).grid(row=1, column=2, pady=2)
        ttk.Button(grid, text="后退 S", width=9,
                   command=lambda: self._send_remote(-40, 0)).grid(row=2, column=1, pady=2)

        ttk.Label(ctl, text="油门 -100~100").pack(pady=(8, 0))
        self.thr_var = tk.IntVar(value=50)
        ttk.Scale(ctl, from_=-100, to=100, variable=self.thr_var,
                  orient=tk.HORIZONTAL, length=180).pack()
        ttk.Button(ctl, text="按油门直行(锁航向)",
                   command=lambda: self._send(f"$D,{self.thr_var.get()}")).pack(pady=2)

        ttk.Label(ctl, text="手动输入坐标 (cm)").pack(pady=(8, 2))
        row = ttk.Frame(ctl)
        row.pack()
        self.ent_x = ttk.Entry(row, width=7)
        self.ent_x.insert(0, "100")
        self.ent_x.pack(side=tk.LEFT)
        self.ent_y = ttk.Entry(row, width=7)
        self.ent_y.insert(0, "50")
        self.ent_y.pack(side=tk.LEFT, padx=4)
        ttk.Button(row, text="前往", width=6, command=self._send_goto_entry).pack(side=tk.LEFT)

        ttk.Button(ctl, text="停止并清空轨迹", command=self._send_stop).pack(pady=6)

        # 日志
        logf = ttk.LabelFrame(right, text="通信日志", padding=4)
        logf.pack(fill=tk.BOTH, expand=True, pady=4)
        self.txt_log = tk.Text(logf, width=34, height=8, state="disabled")
        self.txt_log.pack(fill=tk.BOTH, expand=True)

        # 键盘遥控
        self.root.bind("<KeyPress-w>", lambda e: self._send_remote(50, 0))
        self.root.bind("<KeyPress-s>", lambda e: self._send_remote(-40, 0))
        self.root.bind("<KeyPress-a>", lambda e: self._send_remote(40, -60))
        self.root.bind("<KeyPress-d>", lambda e: self._send_remote(40, 60))
        self.root.bind("<KeyPress-space>", lambda e: self._send_stop())

        self._draw()

    # ---------------- 串口 ----------------
    def _refresh_ports(self):
        if list_ports is None:
            self.cmb_port["values"] = []
            return
        ports = [p.device for p in list_ports.comports()]
        self.cmb_port["values"] = ports
        if ports and not self.cmb_port.get():
            self.cmb_port.current(0)

    def _open_log(self):
        """连接串口时新建一份 CSV 日志：每行一条 $T 遥测(10Hz)或一条发出的指令"""
        d = os.path.join(os.path.dirname(os.path.abspath(__file__)), "logs")
        os.makedirs(d, exist_ok=True)
        self.log_path = os.path.join(d, "gs_" + time.strftime("%Y%m%d_%H%M%S") + ".csv")
        self.log_f = open(self.log_path, "w", newline="", encoding="utf-8")
        self.log_w = csv.writer(self.log_f)
        self.log_w.writerow(["t", "kind", "mode", "run", "x", "y", "yaw", "pitch", "roll",
                             "speed", "servo", "tx", "ty", "text"])
        self.log_t0 = time.time()

    def _close_log(self):
        if self.log_f is not None:
            try:
                self.log_f.close()
            except Exception:
                pass
        self.log_f = None
        self.log_w = None

    def _log_row(self, row):
        if self.log_w is None:
            return
        try:
            self.log_w.writerow([f"{time.time() - self.log_t0:.3f}"] + row)
            self.log_f.flush()
        except Exception:
            pass

    def _toggle_conn(self):
        if self.link.ser is not None:
            self.link.close()
            self.lbl_conn.config(text="未连接", foreground="red")
            self.btn_conn.config(text="连接")
            self._log("已断开串口")
            self._close_log()
            return

        port = self.cmb_port.get()
        if not port:
            messagebox.showwarning("提示", "请选择串口")
            return
        try:
            self.link.open(port, int(self.cmb_baud.get()))
        except Exception as exc:
            messagebox.showerror("串口错误", str(exc))
            return
        self.lbl_conn.config(text=f"已连接 {port}", foreground="green")
        self.btn_conn.config(text="断开")
        self._log(f"打开串口 {port}")
        self._open_log()
        self._log("日志: " + self.log_path)

    def _log(self, text):
        self.txt_log.config(state="normal")
        self.txt_log.insert(tk.END, time.strftime("[%H:%M:%S] ") + text + "\n")
        self.txt_log.see(tk.END)
        self.txt_log.config(state="disabled")

    # ---------------- 发送 ----------------
    def _send(self, text):
        if self.link.send(text):
            self._log("发→ " + text)
            self._log_row(["C"] + [""] * 11 + [text])

    def _send_remote(self, thr, steer):
        self._send(f"$M,{thr},{steer}")

    def _send_stop(self):
        self._send("$S")

    def _send_goto_entry(self):
        try:
            x = float(self.ent_x.get())
            y = float(self.ent_y.get())
        except ValueError:
            messagebox.showwarning("提示", "坐标必须是数字")
            return
        self.target = [x, y]
        self.track.clear()
        self._send(f"$G,{x:.1f},{y:.1f}")

    # ---------------- 鼠标点击 -> 定点 ----------------
    def _on_click(self, event):
        cx, cy = self.CANVAS_W / 2, self.CANVAS_H / 2
        x = (event.x - cx) / self.scale
        y = (cy - event.y) / self.scale
        if not (-1000 < x < 1000 and -1000 < y < 1000):
            return
        self.target = [x, y]
        self.track.clear()
        self._send(f"$G,{x:.1f},{y:.1f}")
        self._log(f"点击目标 ({x:.0f}, {y:.0f}) cm")
        self._draw()

    def _on_scale(self, _value):
        self.scale = float(self.scale_var.get())
        self._draw()

    def _clear_track(self):
        self.track.clear()
        self._draw()

    # ---------------- 收数据 ----------------
    def _poll(self):
        dirty = False
        while True:
            try:
                line = self.rx_queue.get_nowait()
            except queue.Empty:
                break
            if self._parse(line):
                dirty = True
        if dirty:
            self._update_labels()
            self._draw()
        self.root.after(50, self._poll)

    def _parse(self, line):
        """解析 $T,mode,run,x,y,yaw,pitch,roll,speed,servo,tx,ty"""
        if not line.startswith("$T"):
            return False
        parts = line.split(",")
        if len(parts) < 12:
            return False
        try:
            vals = [float(v) for v in parts[1:12]]
        except ValueError:
            return False

        self.mode = int(vals[0])
        self.running = int(vals[1])
        self.pos = [vals[2], vals[3]]
        self.yaw = vals[4]
        self.pitch = vals[5]
        self.roll = vals[6]
        self.speed = vals[7]
        self.servo = vals[8]
        self.target = [vals[9], vals[10]]

        self._log_row(["T", self.mode, self.running, f"{self.pos[0]:.2f}", f"{self.pos[1]:.2f}",
                       f"{self.yaw:.2f}", f"{self.pitch:.2f}", f"{self.roll:.2f}",
                       f"{self.speed:.2f}", f"{self.servo:.1f}", f"{self.target[0]:.1f}",
                       f"{self.target[1]:.1f}", ""])

        if not self.track or math.hypot(self.pos[0] - self.track[-1][0],
                                        self.pos[1] - self.track[-1][1]) > 1.0:
            self.track.append(tuple(self.pos))
            if len(self.track) > 3000:
                self.track.pop(0)
        return True

    def _update_labels(self):
        mode_text = {0: "停止", 1: "遥控", 2: "定点"}.get(self.mode, "?")
        self.lbl_state["mode"].config(text=mode_text)
        self.lbl_state["run"].config(text="运行" if self.running else "停止")
        self.lbl_state["pos"].config(text=f"({self.pos[0]:.1f}, {self.pos[1]:.1f})")
        self.lbl_state["yaw"].config(text=f"{self.yaw:.1f}")
        self.lbl_state["pitch"].config(text=f"{self.pitch:.1f}")
        self.lbl_state["roll"].config(text=f"{self.roll:.1f}")
        self.lbl_state["speed"].config(text=f"{self.speed:.1f}")
        self.lbl_state["servo"].config(text=f"{self.servo:.1f}")
        self.lbl_state["target"].config(text=f"({self.target[0]:.0f}, {self.target[1]:.0f})")

    # ---------------- 绘图 ----------------
    def _to_screen(self, x, y):
        cx, cy = self.CANVAS_W / 2, self.CANVAS_H / 2
        return cx + x * self.scale, cy - y * self.scale

    def _draw(self):
        c = self.canvas
        c.delete("all")
        cx, cy = self.CANVAS_W / 2, self.CANVAS_H / 2

        # 网格圆环
        r = self.RING_CM
        while r * self.scale < max(self.CANVAS_W, self.CANVAS_H) * 0.75:
            px = r * self.scale
            c.create_oval(cx - px, cy - px, cx + px, cy + px, outline="#123344")
            c.create_text(cx + px + 4, cy - 6, text=f"{r}", fill="#2a6070", anchor="w")
            r += self.RING_CM

        # 十字轴
        c.create_line(0, cy, self.CANVAS_W, cy, fill="#1b4a5a")
        c.create_line(cx, 0, cx, self.CANVAS_H, fill="#1b4a5a")
        c.create_text(cx + 6, cy + 12, text="(0,0)", fill="#2a6070", anchor="nw")

        # 轨迹
        if len(self.track) > 1:
            pts = []
            for (tx, ty) in self.track:
                pts.extend(self._to_screen(tx, ty))
            c.create_line(*pts, fill="#39c5cc", width=2)

        # 目标点
        tx, ty = self._to_screen(self.target[0], self.target[1])
        c.create_oval(tx - 5, ty - 5, tx + 5, ty + 5, outline="#ff8844", width=2)
        c.create_line(tx - 9, ty, tx + 9, ty, fill="#ff8844")
        c.create_line(tx, ty - 9, tx, ty + 9, fill="#ff8844")

        # 小车本体（三角形，指向航向）
        px, py = self._to_screen(self.pos[0], self.pos[1])
        yaw = math.radians(self.yaw)
        size = 12
        p1 = (px + size * math.cos(yaw), py - size * math.sin(yaw))
        p2 = (px + size * 0.7 * math.cos(yaw + 2.5), py - size * 0.7 * math.sin(yaw + 2.5))
        p3 = (px + size * 0.7 * math.cos(yaw - 2.5), py - size * 0.7 * math.sin(yaw - 2.5))
        c.create_polygon(*p1, *p2, *p3, fill="#39c5cc", outline="#aef6ff")

        # 朝向延长线 30cm
        ex = px + 30 * self.scale * math.cos(yaw)
        ey = py - 30 * self.scale * math.sin(yaw)
        c.create_line(px, py, ex, ey, fill="#1f8a96", dash=(4, 3))

        c.create_text(10, 10, anchor="nw", fill="#7fd3db",
                      text=f"位置 ({self.pos[0]:.0f},{self.pos[1]:.0f})  "
                           f"航向 {self.yaw:.1f}°  速度 {self.speed:.1f}cm/s")


def main():
    root = tk.Tk()
    GroundStation(root)
    root.mainloop()


if __name__ == "__main__":
    main()
