"""
Radar Station V4 - USB laptop dashboard
Install: py -m pip install pyserial
Run:     py radar_dashboard.py
Select the Arduino COM port, then Connect.
Arduino serial speed: 115200 baud.
"""

import json
import threading
import time
import tkinter as tk
from tkinter import ttk, messagebox

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    raise SystemExit("Missing pyserial. Install it with: py -m pip install pyserial")


class RadarDashboard:
    def __init__(self, root):
        self.root = root
        self.root.title("Radar Station — Live Dashboard")
        self.root.geometry("1000x650")
        self.root.minsize(820, 560)
        self.ser = None
        self.reader_thread = None
        self.running = False
        self.latest_angle = 180
        self.latest_distance = None
        self.latest_zone = "WAITING"
        self.latest_shake = False
        self.latest_mpu = False
        self.points = []
        self.events = []
        self.last_packet = 0

        self._build_ui()
        self.refresh_ports()
        self.root.after(100, self.update_ui)
        self.root.protocol("WM_DELETE_WINDOW", self.close)

    def _build_ui(self):
        top = ttk.Frame(self.root, padding=10)
        top.pack(fill="x")
        ttk.Label(top, text="RADAR STATION", font=("Segoe UI", 18, "bold")).pack(side="left")
        self.port_var = tk.StringVar()
        self.port_box = ttk.Combobox(top, textvariable=self.port_var, width=16, state="readonly")
        self.port_box.pack(side="left", padx=(24, 6))
        ttk.Button(top, text="Refresh", command=self.refresh_ports).pack(side="left")
        self.connect_btn = ttk.Button(top, text="Connect", command=self.toggle_connection)
        self.connect_btn.pack(side="left", padx=6)
        self.connection_label = ttk.Label(top, text="Disconnected")
        self.connection_label.pack(side="right")

        body = ttk.Frame(self.root, padding=(10, 0, 10, 10))
        body.pack(fill="both", expand=True)
        left = ttk.Frame(body)
        left.pack(side="left", fill="both", expand=True)
        right = ttk.Frame(body, width=300)
        right.pack(side="right", fill="y", padx=(12, 0))

        self.radar = tk.Canvas(left, bg="#071522", highlightthickness=0, height=420)
        self.radar.pack(fill="both", expand=True)
        self.radar.bind("<Configure>", lambda _e: self.draw_radar())

        stats = ttk.LabelFrame(right, text="Live readings", padding=10)
        stats.pack(fill="x")
        self.distance_label = ttk.Label(stats, text="Distance: --", font=("Segoe UI", 16, "bold"))
        self.distance_label.pack(anchor="w", pady=3)
        self.angle_label = ttk.Label(stats, text="Angle: --")
        self.angle_label.pack(anchor="w")
        self.zone_label = ttk.Label(stats, text="Zone: WAITING")
        self.zone_label.pack(anchor="w")
        self.motion_label = ttk.Label(stats, text="Motion: --")
        self.motion_label.pack(anchor="w")
        self.mpu_label = ttk.Label(stats, text="MPU: --")
        self.mpu_label.pack(anchor="w")

        hist = ttk.LabelFrame(right, text="Recent distance history", padding=8)
        hist.pack(fill="both", expand=True, pady=(10, 0))
        self.history = tk.Canvas(hist, bg="#101b27", height=170, highlightthickness=0)
        self.history.pack(fill="both", expand=True)

        event_frame = ttk.LabelFrame(self.root, text="Events", padding=8)
        event_frame.pack(fill="x", padx=10, pady=(0, 10))
        self.event_text = tk.Text(event_frame, height=5, wrap="word", state="disabled")
        self.event_text.pack(fill="x")

        footer = ttk.Label(self.root, text="Keep Arduino Serial Monitor closed while this dashboard is connected.", padding=(10, 0, 10, 8))
        footer.pack(anchor="w")

    def refresh_ports(self):
        ports = [p.device for p in list_ports.comports()]
        self.port_box["values"] = ports
        if ports and self.port_var.get() not in ports:
            self.port_var.set(ports[0])

    def toggle_connection(self):
        if self.running:
            self.disconnect()
            return
        port = self.port_var.get().strip()
        if not port:
            messagebox.showwarning("Select a port", "Choose the Arduino COM port first.")
            return
        try:
            self.ser = serial.Serial(port, 115200, timeout=0.5)
            time.sleep(1.8)  # Uno may reset when serial opens
        except Exception as exc:
            messagebox.showerror("Connection failed", str(exc))
            self.ser = None
            return
        self.running = True
        self.connect_btn.configure(text="Disconnect")
        self.connection_label.configure(text=f"Connected: {port}")
        self.add_event(f"Connected to {port}")
        self.reader_thread = threading.Thread(target=self.read_serial, daemon=True)
        self.reader_thread.start()

    def disconnect(self):
        self.running = False
        if self.ser:
            try:
                self.ser.close()
            except Exception:
                pass
        self.ser = None
        self.connect_btn.configure(text="Connect")
        self.connection_label.configure(text="Disconnected")

    def read_serial(self):
        while self.running and self.ser:
            try:
                line = self.ser.readline().decode("utf-8", errors="ignore").strip()
                if not line:
                    continue
                try:
                    packet = json.loads(line)
                except json.JSONDecodeError:
                    continue
                self.handle_packet(packet)
            except Exception as exc:
                if self.running:
                    self.root.after(0, lambda e=str(exc): self.add_event(f"Serial error: {e}"))
                break

    def handle_packet(self, packet):
        kind = packet.get("type")
        if kind == "scan":
            self.latest_angle = int(packet.get("angle", 180))
            self.latest_distance = packet.get("distance")
            self.latest_zone = packet.get("zone", "UNKNOWN")
            self.latest_shake = bool(packet.get("shake", False))
            self.latest_mpu = bool(packet.get("mpu", False))
            self.last_packet = time.time()
            if self.latest_distance is not None:
                self.points.append(float(self.latest_distance))
                self.points = self.points[-60:]
        elif kind == "motion":
            event = packet.get("event", "MOTION")
            self.root.after(0, lambda e=event: self.add_event(f"⚠ {e} detected"))
        elif kind == "ready":
            self.root.after(0, lambda: self.add_event("Arduino reports system ready"))

    def add_event(self, message):
        stamp = time.strftime("%H:%M:%S")
        self.events.append(f"[{stamp}] {message}")
        self.events = self.events[-30:]
        self.event_text.configure(state="normal")
        self.event_text.delete("1.0", "end")
        self.event_text.insert("end", "\n".join(self.events[-8:]))
        self.event_text.configure(state="disabled")

    def update_ui(self):
        if self.running and self.last_packet and time.time() - self.last_packet > 3:
            self.connection_label.configure(text="Connected — no radar data")
        if self.latest_distance is None:
            self.distance_label.configure(text="Distance: NO ECHO")
        else:
            self.distance_label.configure(text=f"Distance: {self.latest_distance:.1f} cm")
        self.angle_label.configure(text=f"Angle: {self.latest_angle}°")
        self.zone_label.configure(text=f"Zone: {self.latest_zone}")
        self.motion_label.configure(text="Motion: SHAKE DETECTED" if self.latest_shake else "Motion: Stable")
        self.mpu_label.configure(text="MPU: OK" if self.latest_mpu else "MPU: NOT RESPONDING")
        self.draw_radar()
        self.draw_history()
        self.root.after(120, self.update_ui)

    def draw_radar(self):
        c = self.radar
        c.delete("all")
        w = max(c.winfo_width(), 300)
        h = max(c.winfo_height(), 260)
        cx, cy = w / 2, h - 28
        radius = min(w * 0.43, h * 0.86)
        c.create_text(14, 14, text="LIVE SWEEP", fill="#d7e7f5", anchor="nw", font=("Segoe UI", 10, "bold"))
        for frac in (0.25, 0.5, 0.75, 1.0):
            r = radius * frac
            c.create_arc(cx-r, cy-r, cx+r, cy+r, start=0, extent=180,
                         outline="#1e6b72", width=1, style="arc")
        c.create_line(cx-radius, cy, cx+radius, cy, fill="#1e6b72")
        for deg in (0, 30, 60, 90, 120, 150, 180):
            import math
            a = math.radians(deg)
            x = cx - radius * math.cos(a)
            y = cy - radius * math.sin(a)
            c.create_line(cx, cy, x, y, fill="#143d4c")
        import math
        a = math.radians(180 - self.latest_angle)
        sx = cx + radius * math.cos(a)
        sy = cy - radius * math.sin(a)
        c.create_line(cx, cy, sx, sy, fill="#5dffb0", width=3)
        c.create_oval(cx-4, cy-4, cx+4, cy+4, fill="#5dffb0", outline="")
        if self.latest_distance is not None:
            rr = radius * min(self.latest_distance, 200) / 200.0
            ox = cx + rr * math.cos(a)
            oy = cy - rr * math.sin(a)
            color = {"RED": "#ff4e58", "ORANGE": "#ffb347", "GREEN": "#56e39f"}.get(self.latest_zone, "#ffffff")
            c.create_oval(ox-6, oy-6, ox+6, oy+6, fill=color, outline="white")
        c.create_text(14, h-12, text="0 cm", fill="#8da8b9", anchor="sw")
        c.create_text(w-14, h-12, text="200 cm max", fill="#8da8b9", anchor="se")

    def draw_history(self):
        c = self.history
        c.delete("all")
        w = max(c.winfo_width(), 180)
        h = max(c.winfo_height(), 120)
        c.create_text(8, 8, text="cm (0–200)", fill="#d7e7f5", anchor="nw")
        c.create_line(8, h-18, w-8, h-18, fill="#526575")
        if len(self.points) < 2:
            c.create_text(w/2, h/2, text="Waiting for valid readings…", fill="#9eb2c2")
            return
        coords = []
        for i, value in enumerate(self.points):
            x = 8 + i * (w - 16) / max(1, len(self.points)-1)
            y = h - 18 - min(max(value, 0), 200) / 200 * (h - 42)
            coords.extend((x, y))
        c.create_line(*coords, fill="#57d6b5", width=2, smooth=True)

    def close(self):
        self.disconnect()
        self.root.destroy()


if __name__ == "__main__":
    root = tk.Tk()
    app = RadarDashboard(root)
    root.mainloop()
