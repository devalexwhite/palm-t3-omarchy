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
#define MAX_KCHUNKS 128
#define MAX_ICHUNKS 64

typedef struct {
  UInt32 addr;
  UInt32 len;
} Chunk;

ArmStack arm_stack[20] __attribute__((aligned(4)));
ArmGlobals arm_globals __attribute__((aligned(4)));
static Chunk kchunks[MAX_KCHUNKS] __attribute__((aligned(4)));
static Chunk ichunks[MAX_ICHUNKS] __attribute__((aligned(4)));
static void *dyn_ptrs[MAX_KCHUNKS + MAX_ICHUNKS];
static char cmdline[] __attribute__((aligned(4))) =
    "console=tty0 rdinit=/init loglevel=6";
static char errbuf[160];
static UInt8 scratch[4096];
static UInt16 dyn_count, ftr_count;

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

/* Allocate 32 KiB chunks from the T3's 12 MiB dynamic heap first (fast and
 * unaffected by storage heap fullness), falling back to storage-heap FtrPtrNew
 * and smaller 16/8 KiB chunks if needed. Validate exact size and CRC-32. */
static Boolean load(UInt16 volume, UInt16 id, Chunk *out, UInt32 max_chunks,
                    UInt32 *out_count) {
  const Payload *p = &files[id];
  FileRef file;
  Err err;
  UInt32 size = 0, got = 0, at = 0, crc = 0xffffffffUL, count = 0, j;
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
  while (at < size) {
    if (out) {
      void *ptr = NULL;
      Boolean from_dyn = false;
      UInt32 want = size - at, sub = 0;
      if (want > 32768UL)
        want = 32768UL;
      if (count >= max_chunks) {
        StrPrintF(errbuf, "Too many chunks for %s (%lu).", p->name, count);
        goto done;
      }
      while (1) {
        UInt32 alloc = (want + 3UL) & ~3UL;
        ptr = MemPtrNew(alloc);
        if (ptr) {
          from_dyn = true;
          dyn_ptrs[dyn_count++] = ptr;
          err = errNone;
          break;
        }
        FtrPtrFree(OWNER, ftr_count);
        err = FtrPtrNew(OWNER, ftr_count, alloc, &ptr);
        if (!err) {
          ftr_count++;
          break;
        }
        if (want > 8192UL) {
          want >>= 1;
          continue;
        }
        {
          UInt32 df = 0, dm = 0, sf = 0, sm = 0;
          MemHeapFreeBytes(0, &df, &dm);
          MemHeapFreeBytes(1, &sf, &sm);
          StrPrintF(errbuf,
                    "Out of RAM on %s (left %lu, dyn %lu/%lu, sto %lu/%lu, err 0x%x).",
                    p->name, size - at, df, dm, sf, sm, err);
        }
        goto done;
      }
      while (sub < want) {
        UInt32 step = want - sub > 4096UL ? 4096UL : want - sub;
        if (from_dyn)
          err = VFSFileRead(file, step, (UInt8 *)ptr + sub, &got);
        else
          err = VFSFileReadData(file, step, ptr, sub, &got);
        if (err || got != step) {
          StrPrintF(errbuf, "Read error on %s at %lu (err 0x%x).", p->name,
                    at + sub, err);
          goto done;
        }
        bytes = (UInt8 *)ptr + sub;
        for (j = 0; j < step; j++)
          crc = (crc >> 8) ^ crc_table[(crc ^ bytes[j]) & 255];
        sub += step;
        EvtResetAutoOffTimer();
      }
      out[count].addr = EndianFix32((UInt32)ptr);
      out[count].len = EndianFix32(want);
      count++;
      at += want;
    } else {
      UInt32 step = size - at > sizeof(scratch) ? sizeof(scratch) : size - at;
      err = VFSFileRead(file, step, scratch, &got);
      if (err || got != step) {
        StrPrintF(errbuf, "Read error on %s at %lu (err 0x%x).", p->name, at,
                  err);
        goto done;
      }
      for (j = 0; j < step; j++)
        crc = (crc >> 8) ^ crc_table[(crc ^ scratch[j]) & 255];
      at += step;
      if (!(at & 65535))
        EvtResetAutoOffTimer();
    }
  }
  if (~crc != p->crc) {
    StrPrintF(errbuf, "CRC mismatch on %s (got 0x%lx, want 0x%lx).", p->name,
              ~crc, p->crc);
    goto done;
  }
  if (out_count)
    *out_count = count;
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
  UInt16 volume = 0, i;
  UInt32 device = 0, cpu, ttb, kcount = 0, icount = 0;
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
  dyn_count = 0;
  ftr_count = 0;
  WinDrawChars("Checking SD card...", 19, 16, 70);
  if (!find_volume(&volume))
    goto done;
  if (!load(volume, 0, kchunks, MAX_KCHUNKS, &kcount) ||
      !load(volume, 1, ichunks, MAX_ICHUNKS, &icount) ||
      !load(volume, 2, NULL, 0, NULL) || !load(volume, 3, NULL, 0, NULL))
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
  push_uint32(arm_stack, icount);
  push_uint32(arm_stack, (UInt32)ichunks);
  push_uint32(arm_stack, kcount);
  push_uint32(arm_stack, (UInt32)kchunks);
  {
    UInt32 ret = call_arm(arm_stack, ARM_boot_linux);
    StrPrintF(errbuf, "ARM handoff failed (0x%lx). Reset the T3 before retrying.",
              ret);
    error = errbuf;
  }
done:
  for (i = 0; i < dyn_count; i++)
    MemPtrFree(dyn_ptrs[i]);
  for (i = 0; i < ftr_count; i++)
    FtrPtrFree(OWNER, i);
  FrmCustomAlert(1001, error, NULL, NULL);
  return 0;
}
