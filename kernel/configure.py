from pathlib import Path
import re

base = Path("../../reference/palmdb.config").read_text()
cfg = {k: v for k, v in re.findall(r"^CONFIG_(\w+)=(.*)$", base, re.M) if v != "m"}
for key in "WATCHDOG TPS65010_PWRBTN PM DPM CPU_FREQ MTD SQUASHFS_LZMA SQUASHFS_LZMA_EMBEDDED PALMTT3_DISABLE_BORDER NET SOUND USB_ETH USB_FILE_STORAGE".split():
    cfg.pop(key, None)
for key in "SQUASHFS SERIAL_PXA_CONSOLE MMC_WBSD_PALMTT3 PALMTT3_BUTTONS SOC_TSC2101 TOUCHSCREEN_TSC2101 I2C I2C_ALGOPXA I2C_PXA TPS65010 POWER_SUPPLY USB_G_SERIAL NLS_CODEPAGE_437 NLS_ISO8859_1 NLS_UTF8 VFAT_FS MSDOS_PARTITION PROC_FS SYSFS TMPFS".split():
    cfg[key] = "y"
cfg.update(
    LOCALVERSION='"-tt3-palmarchy"',
    CMDLINE='"console=tty0 rdinit=/init"',
    FAT_DEFAULT_CODEPAGE="437",
    FAT_DEFAULT_IOCHARSET='"iso8859-1"',
)
Path(".config").write_text("".join("CONFIG_%s=%s\n" % x for x in cfg.items()))
with Path(".config").open("a") as f:
    for key in "USB_PXA2XX_SMALL VGA_CONSOLE LOGO LOCALVERSION_AUTO WATCHDOG TPS65010_PWRBTN PM NET MTD".split():
        f.write("# CONFIG_%s is not set\n" % key)
    f.write("CONFIG_SOC_TSC2101_MEAS=y\n")
