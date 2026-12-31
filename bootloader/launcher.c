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
static char errbuf[80];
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
  UInt32 size, got, at = 0, crc = 0xffffffffUL, n, j;
  UInt8 *bytes;
  Boolean ok = false;
  if (VFSFileOpen(volume, p->name, vfsModeRead, &file))
    return false;
  if (VFSFileSize(file, &size) || size != p->size)
    goto done;
  if (image && FtrPtrNew(OWNER, id, (size + 3) & ~3UL, image))
    goto done;
  while (at < size) {
    n = size - at > sizeof(scratch) ? sizeof(scratch) : size - at;
    if (image) {
      if (VFSFileReadData(file, n, *image, at, &got))
        goto done;
      bytes = (UInt8 *)*image + at;
    } else {
      if (VFSFileRead(file, n, scratch, &got))
        goto done;
      bytes = scratch;
    }
    if (got != n)
      goto done;
    for (j = 0; j < n; j++)
      crc = (crc >> 8) ^ crc_table[(crc ^ bytes[j]) & 255];
    at += n;
    if (!(at & 65535))
      EvtResetAutoOffTimer();
  }
  ok = (~crc == p->crc);
done:
  VFSFileClose(file);
  return ok;
}

UInt32 PilotMain(UInt16 launch, MemPtr param, UInt16 flags) {
  UInt16 volume;
  UInt32 iter = vfsIteratorStart, device = 0, cpu, ttb;
  void *kernel = NULL, *initrd = NULL;
  char *error = "Insert the matching PalmT3Omarchy SD folder. Check all files "
                "and free device memory.";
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
  if (VFSVolumeEnumerate(&volume, &iter))
    goto done;
  if (!load(volume, 0, &kernel) || !load(volume, 1, &initrd) ||
      !load(volume, 2, NULL) || !load(volume, 3, NULL))
    goto done;
  error = "Unexpected CPU or memory layout. Linux was not started.";
  cpu = get_cpu();
  ttb = get_ttb();
  if ((cpu & CPU_VENDOR_MASK) != CPUV_INTEL || ttb < 0xa0000000UL ||
      ttb > 0xa3ffc000UL)
    goto done;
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
