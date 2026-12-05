# Post-build step: merge bootloader + partition table + boot_app0 + app into a
# single image that flashes at offset 0x0. Lets people without a toolchain
# flash the board from a browser (Espressif's esptool-js web flasher).
Import("env")  # noqa: F821  (provided by PlatformIO/SCons)

APP_BIN = "$BUILD_DIR/${PROGNAME}.bin"
MERGED_BIN = "$BUILD_DIR/${PROGNAME}_merged.bin"
MCU = env.BoardConfig().get("build.mcu", "esp32s3")  # noqa: F821


def merge_bin(source, target, env):
    images = env.Flatten(env.get("FLASH_EXTRA_IMAGES", [])) + ["$ESP32_APP_OFFSET", APP_BIN]
    env.Execute(" ".join(['"$PYTHONEXE"', '"$OBJCOPY"', "--chip", MCU, "merge_bin", "-o", MERGED_BIN] + images))


env.AddPostAction(APP_BIN, merge_bin)  # noqa: F821
