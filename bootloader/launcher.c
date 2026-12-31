/* SPDX-License-Identifier: GPL-2.0-or-later
 * Palm OS front end for the Hack&Dev Cocoboot ARM handoff. */
#include <PalmOS.h>
#include <VFSMgr.h>
#include <PceNativeCall.h>
#include "cocoboot.h"
#include "mem.h"
#include "cpu.h"
#include "payload.h"

#define OWNER 'OmT3'
ArmStack arm_stack[20] __attribute__((aligned(4)));
ArmGlobals arm_globals __attribute__((aligned(4)));
static char cmdline[] __attribute__((aligned(4))) =
    "console=tty0 rdinit=/init loglevel=6";
static char errbuf[160];
static UInt8 scratch[4096];

void push_uint32(ArmStack *stack, UInt32 n) { stack[++stack[0]] = n; }

UInt32 call_arm(ArmStack *stack, UInt32 func) {
  MemHandle handle = DmGetResource('armc', 0);
  void *code;
  UInt32 result = 0;
  if (!handle)
    return 0;
  code = MemHandleLock(handle);
  if (code) {
    push_uint32(stack, func);
    push_uint32(stack, (UInt32)&arm_globals);
    result = PceNativeCall(code, stack);
    MemHandleUnlock(handle);
  }
  DmReleaseResource(handle);
  return result;
}

/* The same SD volume must contain the complete build. Validate CRCs against
 * the PRC's own resource list, before we hand any control to Linux. */
static Boolean load(UInt16 volume, UInt16 id, void **image) {
  const Payload *p = &files[id];
  FileRef file;
  Err err;
  UInt32 size = 0, got = 0, at = 0, crc = 0xffffffffUL, n, j;
  UInt8 *bytes;
  Boolean ok = false;
  err = VFSFileOpen(volume, p->name, vfsModeRead, &file);
  if (err) {
    StrPrintF(errbuf, "Missing %s (err 0x%x).", p->name, err);
    return false;
  }
  err = VFSFileSize(file, &size);
  if (err || size != p->size) {
    StrPrintF(errbuf, "Size mismatch on %s (got %lu, want %lu, err 0x%x).",
              p->name, size, p->size, err);
    goto done;
  }
  if (image) {
    FtrPtrFree(OWNER, id);
    err = FtrPtrNew(OWNER, id, (size + 3) & ~3UL, image);
    if (err) {
      StrPrintF(errbuf, "Out of RAM for %s (%lu B, err 0x%x).", p->name, size,
                err);
      goto done;
    }
  }
  while (at < size) {
    n = size - at > sizeof(scratch) ? sizeof(scratch) : size - at;
    if (image) {
      err = VFSFileReadData(file, n, *image, at, &got);
      bytes = (UInt8 *)*image + at;
    } else {
      err = VFSFileRead(file, n, scratch, &got);
      bytes = scratch;
    }
    if (err || got != n) {
      StrPrintF(errbuf, "Read error on %s at %lu (err 0x%x).", p->name, at,
                err);
      goto done;
    }
    for (j = 0; j < n; j++)
      crc = (crc >> 8) ^ crc_table[(crc ^ bytes[j]) & 255];
    at += n;
    if (!(at & 65535))
      EvtResetAutoOffTimer();
  }
  if (~crc != p->crc) {
    StrPrintF(errbuf, "CRC mismatch on %s (got 0x%lx, want 0x%lx).", p->name,
              ~crc, p->crc);
    goto done;
  }
  ok = true;
done:
  VFSFileClose(file);
  return ok;
}

static Boolean find_volume(UInt16 *out) {
  UInt32 iter = vfsIteratorStart;
  UInt16 vol = 0, vols = 0;
  Err err = errNone, last = errNone;
  while (!(err = VFSVolumeEnumerate(&vol, &iter))) {
    FileRef f;
    vols++;
    last = VFSFileOpen(vol, files[3].name, vfsModeRead, &f);
    if (!last) {
      VFSFileClose(f);
      *out = vol;
      return true;
    }
  }
  if (!vols)
    StrPrintF(errbuf,
              "No SD card mounted (VFS err 0x%x). Re-insert SD and retry.",
              err);
  else
    StrPrintF(errbuf, "Missing %s on SD (%u vol, err 0x%x).", files[3].name,
              vols, last);
  return false;
}

UInt32 PilotMain(UInt16 launch, MemPtr param, UInt16 flags) {
  UInt16 volume = 0;
  UInt32 device = 0, cpu, ttb;
  void *kernel = NULL, *initrd = NULL;
  char *error = errbuf;
  if (launch != sysAppLaunchCmdNormalLaunch)
    return 0;
  if (FtrGet(sysFtrCreator, sysFtrNumOEMDeviceID, &device) ||
      device != 'Arz1') {
    FrmCustomAlert(1001, "This build requires a Palm Tungsten T3.", NULL, NULL);
    return 0;
  }
  if (FrmAlert(1000) != 1)
    return 0;
  WinDrawChars("Checking SD card...", 19, 16, 70);
  if (!find_volume(&volume))
    goto done;
  if (!load(volume, 0, &kernel) || !load(volume, 1, &initrd) ||
      !load(volume, 2, NULL) || !load(volume, 3, NULL))
    goto done;
  cpu = get_cpu();
  ttb = get_ttb();
  if ((cpu & CPU_VENDOR_MASK) != CPUV_INTEL || ttb < 0xa0000000UL ||
      ttb > 0xa3ffc000UL) {
    StrPrintF(errbuf, "Unexpected CPU/TTB (0x%lx / 0x%lx).", cpu, ttb);
    goto done;
  }
  arm_globals.pttb = EndianFix32(ttb);
  arm_globals.vttb = EndianFix32(ttb - 0xa0000000UL);
  arm_globals.tt_offset = EndianFix32(0xa0000000UL);
  arm_globals.ram_base = EndianFix32(0xa0000000UL);
  arm_globals.ram_size = EndianFix32(0x04000000UL);
  arm_globals.mach_num = EndianFix32(829);
  arm_globals.cpu = EndianFix32(cpu);
  WinDrawChars("Starting Linux...", 17, 16, 87);
  push_uint32(arm_stack, (UInt32)cmdline);
  push_uint32(arm_stack, files[1].size);
  push_uint32(arm_stack, (UInt32)initrd);
  push_uint32(arm_stack, files[0].size);
  push_uint32(arm_stack, (UInt32)kernel);
  {
    UInt32 ret = call_arm(arm_stack, ARM_boot_linux);
    StrPrintF(errbuf, "ARM handoff failed (0x%lx). Reset the T3 before retrying.",
              ret);
    error = errbuf;
  }
done:
  if (kernel)
    FtrPtrFree(OWNER, 0);
  if (initrd)
    FtrPtrFree(OWNER, 1);
  FrmCustomAlert(1001, error, NULL, NULL);
  return 0;
}
