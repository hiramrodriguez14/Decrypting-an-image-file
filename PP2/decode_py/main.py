import os
import signal
import sys
import threading
import time

WEIGHT = 100
HEIGHT = 100
PIXELS = WEIGHT * HEIGHT
TEST_KEYS = [88, 222, 5, 934]
INPUT_CANDIDATES = [
    "encrypt.bin",
    "build/encrypt.bin",
    "../test/encrypt.bin",
    "../decode_py/encrypt.bin",
    "../decode_c/build/encrypt.bin",
    "PP2/test/encrypt.bin",
    "PP2/decode_py/encrypt.bin",
]
OUTPUT_DIR = "outputs"

counter = 0
thread_list = []
progress = [0 for _ in TEST_KEYS]
completed = [False for _ in TEST_KEYS]
INPUT_FILE = ""


def locate_input_file() -> str:
    for candidate in INPUT_CANDIDATES:
        if os.path.isfile(candidate):
            return candidate
    raise FileNotFoundError("Unable to locate encrypt.bin")


def decode_image(key_index: int) -> None:
    key_value = TEST_KEYS[key_index]
    xor_key = key_value & 0xFF
    ppm_path = os.path.join(OUTPUT_DIR, f"output_{key_value}.ppm")
    txt_path = os.path.join(OUTPUT_DIR, f"output_{key_value}.txt")

    try:
        with open(INPUT_FILE, "rb") as encrypted, \
                open(ppm_path, "wb") as ppm_file, \
                open(txt_path, "w", encoding="utf-8") as txt_file:
            ppm_file.write(f"P6\n{WEIGHT} {HEIGHT}\n255\n".encode("ascii"))

            for pixel in range(PIXELS):
                chunk = encrypted.read(3)
                if len(chunk) < 3:
                    break

                decoded = bytes(component ^ xor_key for component in chunk)
                ppm_file.write(decoded)
                txt_file.write(f"{decoded[0]} {decoded[1]} {decoded[2]}\n")

                progress[key_index] = pixel + 1
                time.sleep(0.0002)
    except OSError as exc:
        print(f"[Thread {key_index}] I/O error: {exc}", file=sys.stderr)
    finally:
        completed[key_index] = True


def try_test(signum, frame) -> None:
    del signum, frame
    global counter
    counter += 1
    elapsed_ms = 100 if counter == 1 else 100 + (counter - 1) * 200

    print(f"\n[Timer {elapsed_ms} ms]")
    for idx, key in enumerate(TEST_KEYS):
        pixels = progress[idx]
        percent = (pixels * 100.0) / PIXELS
        status = "DONE" if completed[idx] else "RUN"
        print(f"Thread {idx} (key {key}): {pixels}/{PIXELS} pixels ({percent:.2f}%) {status}")
    sys.stdout.flush()


def main() -> None:
    global INPUT_FILE
    try:
        INPUT_FILE = locate_input_file()
    except FileNotFoundError as exc:
        print(exc, file=sys.stderr)
        sys.exit(1)

    os.makedirs(OUTPUT_DIR, exist_ok=True)
    signal.signal(signal.SIGALRM, try_test)

    for idx in range(len(TEST_KEYS)):
        worker = threading.Thread(target=decode_image, args=(idx,), name=f"decoder-{idx}")
        thread_list.append(worker)
        worker.start()

    signal.setitimer(signal.ITIMER_REAL, 0.1, 0.2)

    for worker in thread_list:
        worker.join()

    signal.setitimer(signal.ITIMER_REAL, 0, 0)
    print("\nDone!")


if __name__ == "__main__":
    main()
