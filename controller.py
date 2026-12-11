import socket
import time
from pynput import keyboard

# ESP32 AP Modu Varsayılan IP ve Port
ESP32_IP = "192.168.4.1"
ESP32_PORT = 4210

sock = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)

# Anlık basılı tutulan tuşlar
pressed_keys = set()
headlights_on = False
f_key_locked = False  # F tuşuna basılı tutunca sürekli aç/kapa yapmaması için
running = True


def on_press(key):
    global headlights_on, f_key_locked, running
    try:
        if key == keyboard.Key.space:
            pressed_keys.add("space")
        elif key == keyboard.Key.esc:
            running = False
            return False
        elif hasattr(key, "char") and key.char is not None:
            k = key.char.lower()
            pressed_keys.add(k)
            if k == "f" and not f_key_locked:
                headlights_on = not headlights_on
                f_key_locked = True
    except Exception:
        pass


def on_release(key):
    global f_key_locked
    try:
        if key == keyboard.Key.space:
            pressed_keys.discard("space")
        elif hasattr(key, "char") and key.char is not None:
            k = key.char.lower()
            pressed_keys.discard(k)
            if k == "f":
                f_key_locked = False
    except Exception:
        pass


def main():
    print("=========================================")
    print("   ESP32 Wi-Fi RC Arac Kontrol Paneli    ")
    print("=========================================")
    print("[W/A/S/D] : Surus     | [SPACE] : Fren")
    print("[F]       : Far Ac/Kapa")
    print("[G]       : Selektor (Basili Tut)")
    print("[H]       : Korna (Basili Tut)")
    print("[ESC]     : Cikis")
    print("=========================================")
    print(f"Hedef: {ESP32_IP}:{ESP32_PORT}\n")

    listener = keyboard.Listener(on_press=on_press, on_release=on_release)
    listener.start()

    try:
        while running:
            w = 1 if "w" in pressed_keys else 0
            s = 1 if "s" in pressed_keys else 0
            a = 1 if "a" in pressed_keys else 0
            d = 1 if "d" in pressed_keys else 0
            brk = 1 if "space" in pressed_keys else 0
            f = 1 if headlights_on else 0
            g = 1 if "g" in pressed_keys else 0
            h = 1 if "h" in pressed_keys else 0

            payload = f"{w},{s},{a},{d},{brk},{f},{g},{h}"
            sock.sendto(payload.encode("utf-8"), (ESP32_IP, ESP32_PORT))

            # Terminalde tek satırda canlı durum gösterimi
            print(
                f"\rKomut: {payload} | Far: {'ACIK ' if f else 'KAPALI'} | Fren: {'AKTIF' if brk else '---  '}",
                end="",
            )
            time.sleep(0.05)  # 20 Hz gönderim hızı

    except KeyboardInterrupt:
        pass
    finally:
        # Çıkarken araca güvenli durma paketi gönder
        sock.sendto(b"0,0,0,0,1,0,0,0", (ESP32_IP, ESP32_PORT))
        sock.close()
        print("\nBaglanti kapatildi, arac durduruldu.")


if __name__ == "__main__":
    main()