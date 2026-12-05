#!/usr/bin/env python3
"""Generates the bundled per-game key-mapping profiles (profiles/*.json).

Positions are normalised (0..1) for a 19.5:9 iPhone in the game's default HUD
layout and are starting points: every player's HUD differs, so the editor's
"Lấy khung hình" + drag is how they are fine-tuned. Key conventions follow
what Android emulators (BlueStacks) ship: WASD move, mouse aims with F1 as the
shooting-mode key, LMB fire, RMB scope, Space jump, C crouch, Z prone, R reload,
F interact, G grenade, H heal, 1-3 weapons, Tab bag, M map, Alt free look;
MOBA: WASD or right-click move, Q/E/R skills aimed with the mouse, Space attack,
B recall, H heal, F/D summoner spells.
"""
import json
import os
import sys

NOTE = "Vị trí mặc định ước lượng theo giao diện gốc của game: bấm \"Lấy khung hình\" rồi kéo các nút cho khớp."


def tap(label, key, x, y, mode=None, exit_shooting=False):
    m = {"type": "tap", "label": label, "key": key, "x": x, "y": y}
    if mode:
        m["mode"] = mode
    if exit_shooting:
        m["exitShooting"] = True
    return m


def shoot(label, key, x, y):
    """Only in shooting mode (mouse locked), like BlueStacks' fire / scope buttons."""
    return tap(label, key, x, y, mode="shooting")


def menu(label, key, x, y):
    """Opens a menu: also leaves shooting mode so the cursor is free."""
    return tap(label, key, x, y, exit_shooting=True)


def repeat(label, key, x, y, interval=90):
    return {"type": "repeat", "label": label, "key": key, "x": x, "y": y, "intervalMs": interval}


def joy(x, y, r=0.12, keys=("W", "S", "A", "D"), label="Di chuyển"):
    up, down, left, right = keys
    return {"type": "joystick", "label": label, "up": up, "down": down, "left": left, "right": right,
            "x": x, "y": y, "radius": r}


def look(x, y, r=0.18, sens=1.0, sens_y=1.0, label="Ngắm / camera"):
    return {"type": "mouselook", "label": label, "x": x, "y": y, "radius": r, "sensitivity": sens,
            "sensitivityY": sens_y}


def turn(x, y, r=0.18, sens=1.0, sens_y=1.0, key="Mouse2", label="Xoay camera (giữ chuột phải)"):
    """Hold a key (right mouse) and move the mouse to turn the camera, outside shooting mode."""
    return {"type": "mouselook", "label": label, "holdKey": key, "mode": "cursor", "x": x, "y": y, "radius": r,
            "sensitivity": sens, "sensitivityY": sens_y}


def freelook(key, x, y, r=0.12, label="Nhìn tự do"):
    return {"type": "freelook", "label": label, "key": key, "x": x, "y": y, "radius": r, "sensitivity": 1.0}


def skill(label, key, x, y, r=0.11, ox=0.5, oy=0.55):
    return {"type": "skill", "label": label, "key": key, "x": x, "y": y, "radius": r, "ox": ox, "oy": oy}


def moveto(x, y, r=0.12, key="Mouse2", ox=0.5, oy=0.55, label="Chạy theo chuột"):
    return {"type": "moveto", "label": label, "key": key, "x": x, "y": y, "radius": r, "ox": ox, "oy": oy}


def swipe(label, key, x, y, x2, y2, ms=90):
    return {"type": "swipe", "label": label, "key": key, "x": x, "y": y, "x2": x2, "y2": y2, "durationMs": ms}


def zoom(x=0.5, y=0.5, r=0.15):
    return {"type": "zoom", "label": "Zoom", "key": "WheelUp", "key2": "WheelDown", "x": x, "y": y, "radius": r}


def macro(label, key, steps):
    return {"type": "macro", "label": label, "key": key,
            "steps": [{"x": x, "y": y, "holdMs": h, "delayMs": d} for (x, y, h, d) in steps]}


def profile(name, app, mappings, landscape=True, lock_key=None):
    p = {"format": "pcm-keymap/1", "name": name, "app": app + " — " + NOTE, "landscape": landscape}
    if lock_key:
        p["lockKey"] = lock_key
    p["mappings"] = mappings
    return p


PROFILES = [
    profile("PUBG Mobile", "PUBG Mobile", [
        joy(0.17, 0.70, 0.13),
        swipe("Khóa chạy nhanh", "LeftShift", 0.17, 0.70, 0.17, 0.36, 220),
        look(0.62, 0.42, 0.18),
        turn(0.62, 0.42, 0.18),
        shoot("Bắn", "Mouse1", 0.86, 0.58),
        shoot("Ngắm scope", "Mouse2", 0.92, 0.42),
        tap("Nhảy", "Space", 0.93, 0.72),
        tap("Ngồi", "C", 0.86, 0.90),
        tap("Nằm", "Z", 0.95, 0.90),
        tap("Nạp đạn", "R", 0.77, 0.88),
        tap("Nghiêng trái", "Q", 0.08, 0.38),
        tap("Nghiêng phải", "E", 0.15, 0.38),
        freelook("LeftAlt", 0.78, 0.25),
        tap("Nhặt / mở cửa", "F", 0.64, 0.50),
        tap("Súng 1", "1", 0.42, 0.89),
        tap("Súng 2", "2", 0.53, 0.89),
        tap("Lựu đạn", "G", 0.69, 0.89),
        tap("Hồi máu", "H", 0.36, 0.89),
        menu("Ba lô", "Tab", 0.28, 0.93),
        menu("Bản đồ", "M", 0.92, 0.14),
    ], lock_key="F1"),
    profile("Free Fire", "Free Fire / Free Fire MAX", [
        joy(0.15, 0.68, 0.12),
        look(0.62, 0.40, 0.18),
        turn(0.62, 0.40, 0.18),
        shoot("Bắn", "Mouse1", 0.86, 0.62),
        shoot("Ngắm scope", "Mouse2", 0.93, 0.48),
        tap("Nhảy", "Space", 0.93, 0.74),
        tap("Ngồi", "C", 0.87, 0.88),
        tap("Nằm", "Z", 0.95, 0.86),
        tap("Nạp đạn", "R", 0.79, 0.85),
        tap("Keo tường", "Q", 0.79, 0.68),
        tap("Hồi máu", "H", 0.58, 0.88),
        tap("Lựu đạn", "G", 0.70, 0.88),
        tap("Súng 1", "1", 0.40, 0.91),
        tap("Súng 2", "2", 0.49, 0.91),
        tap("Nhặt đồ", "F", 0.66, 0.52),
        menu("Ba lô", "Tab", 0.30, 0.07),
        menu("Bản đồ", "M", 0.92, 0.13),
    ], lock_key="F1"),
    profile("Call of Duty Mobile", "Call of Duty: Mobile", [
        joy(0.15, 0.70, 0.13),
        look(0.62, 0.42, 0.18),
        turn(0.62, 0.42, 0.18),
        shoot("Bắn", "Mouse1", 0.86, 0.60),
        shoot("Ngắm (ADS)", "Mouse2", 0.94, 0.50),
        tap("Nhảy", "Space", 0.93, 0.74),
        tap("Ngồi / trượt", "C", 0.89, 0.90),
        tap("Nạp đạn", "R", 0.78, 0.86),
        tap("Lựu đạn", "G", 0.71, 0.78),
        tap("Chiến thuật", "T", 0.71, 0.66),
        tap("Đổi súng", "1", 0.53, 0.88),
        tap("Kỹ năng", "E", 0.40, 0.88),
        menu("Bản đồ", "M", 0.10, 0.18),
    ], lock_key="F1"),
    profile("Minecraft", "Minecraft (Bedrock) — đặt Cài đặt > Cảm ứng > sơ đồ điều khiển \"Joystick\"", [
        joy(0.15, 0.72, 0.12),
        tap("Nhảy", "Space", 0.90, 0.76),
        tap("Ngồi (sneak)", "LeftShift", 0.90, 0.58),
        look(0.66, 0.40, 0.20),
        turn(0.66, 0.40, 0.20),
        shoot("Đào / đánh (giữ)", "Mouse1", 0.50, 0.50),
        shoot("Đặt / dùng", "Mouse2", 0.50, 0.50),
        *[tap("Ô " + str(k), str(k), round(0.5 + (k - 5) * 0.046, 3), 0.94) for k in range(1, 10)],
        menu("Túi đồ", "E", 0.73, 0.94),
        menu("Trò chuyện", "T", 0.44, 0.05),
        menu("Tạm dừng", "Escape", 0.50, 0.05),
    ], lock_key="F1"),
    profile("Roblox", "Roblox", [
        joy(0.15, 0.72, 0.12),
        tap("Nhảy", "Space", 0.89, 0.76),
        look(0.62, 0.40, 0.20),
        turn(0.62, 0.40, 0.20),
        zoom(),
        menu("Menu", "Escape", 0.03, 0.06),
        menu("Trò chuyện", "Slash", 0.08, 0.06),
    ], lock_key="F1"),
    profile("Genshin Impact", "Genshin Impact", [
        joy(0.15, 0.72, 0.12),
        look(0.62, 0.40, 0.20),
        turn(0.62, 0.40, 0.20),
        shoot("Đánh thường", "Mouse1", 0.89, 0.80),
        tap("Kỹ năng nguyên tố", "E", 0.80, 0.87),
        tap("Nộ (Burst)", "Q", 0.72, 0.80),
        tap("Nhảy", "Space", 0.93, 0.64),
        tap("Chạy nước rút", "LeftShift", 0.97, 0.86),
        tap("Nhân vật 1", "1", 0.93, 0.24),
        tap("Nhân vật 2", "2", 0.93, 0.33),
        tap("Nhân vật 3", "3", 0.93, 0.42),
        tap("Nhân vật 4", "4", 0.93, 0.51),
        tap("Nhặt / tương tác", "F", 0.68, 0.55),
        menu("Bản đồ", "M", 0.10, 0.15),
        menu("Túi đồ", "B", 0.80, 0.06),
        menu("Menu Paimon", "Escape", 0.04, 0.06),
    ], lock_key="F1"),
    profile("Lien Quan Mobile", "Liên Quân Mobile (Arena of Valor)", [
        joy(0.17, 0.72, 0.13),
        moveto(0.17, 0.72, 0.13),
        tap("Đánh thường", "Space", 0.89, 0.81),
        skill("Chiêu 1", "Q", 0.77, 0.88),
        skill("Chiêu 2", "E", 0.79, 0.68),
        skill("Chiêu cuối", "R", 0.88, 0.57),
        tap("Về thành", "B", 0.52, 0.90),
        tap("Hồi máu", "H", 0.58, 0.90),
        tap("Bổ trợ", "F", 0.64, 0.90),
        tap("Mua đồ 1", "1", 0.07, 0.43),
        tap("Mua đồ 2", "2", 0.07, 0.53),
    ]),
    profile("Mobile Legends", "Mobile Legends: Bang Bang", [
        joy(0.16, 0.72, 0.13),
        moveto(0.16, 0.72, 0.13),
        tap("Đánh thường", "Space", 0.90, 0.80),
        skill("Chiêu 1", "Q", 0.78, 0.88),
        skill("Chiêu 2", "E", 0.81, 0.67),
        skill("Chiêu cuối", "R", 0.92, 0.57),
        tap("Về thành", "B", 0.53, 0.91),
        tap("Hồi phục", "H", 0.60, 0.91),
        tap("Phép bổ trợ", "F", 0.67, 0.91),
        tap("Mua đồ", "1", 0.06, 0.45),
    ]),
    profile("Toc Chien - Wild Rift", "Liên Minh Huyền Thoại: Tốc Chiến (Wild Rift) — di chuyển bằng chuột phải như LMHT PC, hoặc phím mũi tên", [
        moveto(0.16, 0.72, 0.13),
        joy(0.16, 0.72, 0.13, keys=("Up", "Down", "Left", "Right")),
        tap("Đánh thường", "Space", 0.90, 0.80),
        skill("Q", "Q", 0.77, 0.88),
        skill("W", "W", 0.79, 0.69),
        skill("E", "E", 0.86, 0.59),
        skill("R (chiêu cuối)", "R", 0.95, 0.54),
        tap("Phép D", "D", 0.64, 0.89),
        tap("Phép F", "F", 0.70, 0.89),
        tap("Về thành", "B", 0.53, 0.90),
        tap("Trang bị kích hoạt", "4", 0.58, 0.89),
    ]),
    profile("Brawl Stars", "Brawl Stars — click chuột trái để bắn về phía con trỏ", [
        joy(0.15, 0.72, 0.13),
        skill("Tấn công", "Mouse1", 0.82, 0.72, 0.12),
        skill("Tuyệt chiêu", "E", 0.72, 0.82, 0.12),
        tap("Tiện ích (gadget)", "F", 0.63, 0.88),
        tap("Hypercharge", "Q", 0.70, 0.64),
    ]),
    profile("Clash Royale", "Clash Royale — bấm phím chọn bài rồi click chuột vào sân để thả", [
        tap("Bài 1", "1", 0.35, 0.89),
        tap("Bài 2", "2", 0.51, 0.89),
        tap("Bài 3", "3", 0.67, 0.89),
        tap("Bài 4", "4", 0.84, 0.89),
        tap("Biểu cảm", "E", 0.08, 0.80),
    ], landscape=False),
    profile("Subway Surfers", "Subway Surfers", [
        swipe("Sang trái", "Left", 0.50, 0.60, 0.20, 0.60),
        swipe("Sang phải", "Right", 0.50, 0.60, 0.80, 0.60),
        swipe("Nhảy", "Up", 0.50, 0.60, 0.50, 0.35),
        swipe("Lăn", "Down", 0.50, 0.60, 0.50, 0.85),
        swipe("Sang trái", "A", 0.50, 0.60, 0.20, 0.60),
        swipe("Sang phải", "D", 0.50, 0.60, 0.80, 0.60),
        swipe("Nhảy", "W", 0.50, 0.60, 0.50, 0.35),
        swipe("Lăn", "S", 0.50, 0.60, 0.50, 0.85),
        macro("Ván trượt (chạm đúp)", "Space", [(0.5, 0.5, 30, 60), (0.5, 0.5, 30, 0)]),
        tap("Tạm dừng", "Escape", 0.08, 0.05),
    ], landscape=False),
    profile("Temple Run 2", "Temple Run 2 (nghiêng máy không giả lập được)", [
        swipe("Rẽ trái", "Left", 0.50, 0.60, 0.20, 0.60),
        swipe("Rẽ phải", "Right", 0.50, 0.60, 0.80, 0.60),
        swipe("Nhảy", "Up", 0.50, 0.60, 0.50, 0.35),
        swipe("Trượt", "Down", 0.50, 0.60, 0.50, 0.85),
        swipe("Rẽ trái", "A", 0.50, 0.60, 0.20, 0.60),
        swipe("Rẽ phải", "D", 0.50, 0.60, 0.80, 0.60),
        swipe("Nhảy", "W", 0.50, 0.60, 0.50, 0.35),
        swipe("Trượt", "S", 0.50, 0.60, 0.50, 0.85),
        macro("Năng lực (chạm đúp)", "Space", [(0.5, 0.5, 30, 60), (0.5, 0.5, 30, 0)]),
    ], landscape=False),
    profile("Among Us", "Among Us (điều khiển Joystick)", [
        joy(0.13, 0.75, 0.13),
        tap("Dùng", "E", 0.90, 0.85),
        tap("Báo cáo", "R", 0.90, 0.63),
        tap("Giết", "Q", 0.76, 0.85),
        tap("Phá hoại", "F", 0.76, 0.63),
        tap("Bản đồ", "Tab", 0.93, 0.13),
        tap("Trò chuyện", "C", 0.83, 0.06),
        tap("Cài đặt", "Escape", 0.97, 0.06),
    ]),
    profile("FC Mobile", "EA SPORTS FC Mobile — phím kiểu FIFA PC: mũi tên di chuyển, S chuyền, W chọc khe, D sút, A tạt, E chạy", [
        joy(0.14, 0.72, 0.12, keys=("Up", "Down", "Left", "Right")),
        tap("Sút", "D", 0.92, 0.72),
        tap("Chuyền", "S", 0.82, 0.86),
        tap("Chọc khe", "W", 0.81, 0.62),
        tap("Tạt / lốp", "A", 0.92, 0.50),
        tap("Chạy nhanh", "E", 0.70, 0.88),
        tap("Đổi người", "Q", 0.82, 0.86),
        tap("Tạm dừng", "Escape", 0.50, 0.05),
    ]),
    profile("Geometry Dash", "Geometry Dash — giữ phím để nhảy liên tục", [
        tap("Nhảy", "Space", 0.50, 0.60),
        tap("Nhảy", "Up", 0.50, 0.60),
        tap("Nhảy", "W", 0.50, 0.60),
        tap("Tạm dừng", "Escape", 0.95, 0.06),
    ]),
    profile("FPS mau", "Mẫu chung cho game bắn súng (chỉnh lại theo game)", [
        joy(0.15, 0.70, 0.11),
        look(0.66, 0.42, 0.16),
        turn(0.66, 0.42, 0.16),
        shoot("Bắn", "Mouse1", 0.86, 0.62),
        shoot("Ngắm", "Mouse2", 0.93, 0.45),
        tap("Nhảy", "Space", 0.92, 0.80),
        tap("Ngồi", "C", 0.82, 0.88),
        tap("Nạp đạn", "R", 0.74, 0.90),
        freelook("LeftAlt", 0.78, 0.25),
        repeat("Nhặt đồ", "F", 0.60, 0.55, 120),
    ], lock_key="F1"),
    profile("MOBA mau", "Mẫu chung cho game MOBA ngang (chỉnh lại theo game)", [
        joy(0.16, 0.72, 0.12),
        moveto(0.16, 0.72, 0.12),
        tap("Đánh thường", "Space", 0.88, 0.80),
        skill("Chiêu 1", "Q", 0.74, 0.86),
        skill("Chiêu 2", "E", 0.77, 0.68),
        skill("Chiêu 3", "R", 0.86, 0.58),
        tap("Bổ trợ", "F", 0.64, 0.90),
        tap("Về nhà", "B", 0.52, 0.92),
        tap("Bản đồ", "Tab", 0.08, 0.12),
    ]),
]


def main(out_dir):
    for p in PROFILES:
        # "FPS mau"/"MOBA mau" keep their generic note.
        if p["name"].endswith(" mau"):
            p["app"] = p["app"].split(" — ")[0]
        keys = []
        for m in p["mappings"]:
            for k in ("key", "key2", "holdKey", "up", "down", "left", "right"):
                if k in m:
                    keys.append(m[k])
            for c in ("x", "y", "x2", "y2", "ox", "oy"):
                if c in m:
                    assert 0.0 <= m[c] <= 1.0, (p["name"], m)
        path = os.path.join(out_dir, p["name"] + ".json")
        with open(path, "w", encoding="utf-8") as f:
            json.dump(p, f, ensure_ascii=False, indent=2)
            f.write("\n")
        print(f"{p['name']}: {len(p['mappings'])} controls")


if __name__ == "__main__":
    main(sys.argv[1])
