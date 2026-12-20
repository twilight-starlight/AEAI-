# -*- coding: utf-8 -*-
"""生成 App 图标：深色圆角底 + 绿色遥控方向盘造型"""
from PIL import Image, ImageDraw

S = 432  # 288dp x1.5
img = Image.new("RGBA", (S, S), (0, 0, 0, 0))
d = ImageDraw.Draw(img)

# 圆角底板
d.rounded_rectangle([0, 0, S - 1, S - 1], radius=int(S * 0.22), fill=(18, 26, 34, 255))
# 高亮圆环
cx = cy = S / 2
r = S * 0.30
d.ellipse([cx - r, cy - r, cx + r, cy + r], outline=(47, 208, 122, 255), width=int(S * 0.045))
# 内点
d.ellipse([cx - S * 0.055, cy - S * 0.055, cx + S * 0.055, cy + S * 0.055], fill=(47, 208, 122, 255))
# 四个方向短箭头
w = int(S * 0.045)
for (dx, dy) in ((0, -1), (0, 1), (-1, 0), (1, 0)):
    x0 = cx + dx * S * 0.20
    y0 = cy + dy * S * 0.20
    d.line([x0 - dx * S * 0.02, y0 - dy * S * 0.02,
            x0 + dx * S * 0.075, y0 + dy * S * 0.075], fill=(230, 240, 252, 255), width=w)
    # 箭头尖
    tip = (x0 + dx * S * 0.095, y0 + dy * S * 0.095)
    px, py = -dy, dx
    d.polygon([tip,
               (tip[0] - dx * S * 0.045 + px * S * 0.035, tip[1] - dy * S * 0.045 + py * S * 0.035),
               (tip[0] - dx * S * 0.045 - px * S * 0.035, tip[1] - dy * S * 0.045 - py * S * 0.035)],
              fill=(230, 240, 252, 255))

img.save(r"E:\deepseek_work\android_build\app\res\drawable\ic_launcher.png")
print("icon ok")
