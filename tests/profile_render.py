"""Profile a Windows offline render with project-local scratch and logs.

Usage from project root
  python -B tests/profile_render.py examples/touch.mid .tmp/raw.wav .tmp/track [render options]

For a separate affinity comparison place --pin-lp INDEX before render options.
Only the child created for that measurement is pinned. The default is unrestricted.
The default is CPU-only. Pass --with-gpu first for the optional video counters.
Use --detailed before --pin-lp to select the build-hd directory.
The WAV is written by the ordinary piano.exe. Existing outputs are refused.
"""
import csv
import ctypes as c
from ctypes import wintypes as w
import json
import os
from pathlib import Path
import subprocess
import sys
import time

ROOT = Path(__file__).resolve().parents[1]
MIB = 1024**2
U64 = c.c_uint64
PTR = c.c_void_p
K = c.WinDLL("kernel32", use_last_error=True)
P = c.WinDLL("pdh")
PS = c.WinDLL("psapi")
K.OpenProcess.restype = PTR
K.CreateToolhelp32Snapshot.restype = PTR
K.OpenThread.restype = PTR
N = os.cpu_count() or 1


class Memory(c.Structure):
    _fields_ = [("length", w.DWORD), ("load", w.DWORD)] + [
        (f, U64) for f in ("total", "free", "swap", "available", "address", "unused", "extra")]


class WorkingSet(c.Structure):
    _fields_ = [("size", w.DWORD), ("faults", w.DWORD)] + [
        (f, c.c_size_t) for f in ("peak", "rss", "a", "b", "c", "d", "commit", "peakcommit", "private")]


class IO(c.Structure):
    _fields_ = [(f, U64) for f in ("nread", "nwrite", "nother", "read", "write", "other")]


class Thread(c.Structure):
    _fields_ = [(f, w.DWORD) for f in ("size", "unused", "tid", "pid", "base", "delta", "flags")]


class Counter(c.Structure):
    _fields_ = [("status", w.DWORD), ("value", c.c_double)]


class Item(c.Structure):
    _fields_ = [("name", c.c_wchar_p), ("data", Counter)]


def must(ok):
    if not ok:
        raise c.WinError(c.get_last_error())


def cpu(handle, thread=False):
    a, b, kernel, user = U64(), U64(), U64(), U64()
    fn = K.GetThreadTimes if thread else K.GetProcessTimes
    must(fn(handle, c.byref(a), c.byref(b), c.byref(kernel), c.byref(user)))
    return kernel.value/1e7, user.value/1e7, (b.value-a.value)/1e7


def thread_ids(pid):
    snap = PTR(K.CreateToolhelp32Snapshot(4, 0))
    if snap.value == PTR(-1).value:
        return []
    ids = []
    try:
        entry = Thread()
        entry.size = c.sizeof(entry)
        ok = K.Thread32First(snap, c.byref(entry))
        while ok:
            if entry.pid == pid:
                ids.append(entry.tid)
            entry.size = c.sizeof(entry)
            ok = K.Thread32Next(snap, c.byref(entry))
    finally:
        K.CloseHandle(snap)
    return ids


def process(handle):
    a, b, wall = cpu(handle)
    io = IO()
    must(K.GetProcessIoCounters(handle, c.byref(io)))
    return {"cpu_s": a+b, "kernel_s": a, "user_s": b, "read_bytes": io.read,
            "write_bytes": io.write, "wall_s": wall if wall>0 else None}


class Counters:
    def __init__(self, with_gpu):
        self.q = PTR()
        if P.PdhOpenQueryW(None, 0, c.byref(self.q)):
            raise RuntimeError("PDH initialisation failed")
        self.counters = {}
        self.add("host_cpu_pct", r"\Processor(_Total)\% Processor Time")
        for i in range(N):
            self.add(f"lp{i}_pct", fr"\Processor({i})\% Processor Time")
        self.add("cpu_performance_pct", r"\Processor Information(_Total)\% Processor Performance")
        self.add("volume_read_Bps", fr"\LogicalDisk({ROOT.drive})\Disk Read Bytes/sec")
        self.add("volume_write_Bps", fr"\LogicalDisk({ROOT.drive})\Disk Write Bytes/sec")
        self.add("volume_idle_pct", fr"\LogicalDisk({ROOT.drive})\% Idle Time")
        self.nv = None
        if not with_gpu:
            P.PdhCollectQueryData(self.q)
            return
        self.add("gpu", r"\GPU Engine(*)\Utilization Percentage")
        try:
            driver = c.WinDLL("nvml.dll")
            self.device = PTR()
            if driver.nvmlInit_v2() == 0:
                if driver.nvmlDeviceGetHandleByIndex_v2(0, c.byref(self.device)) == 0:
                    self.nv = driver
                else:
                    driver.nvmlShutdown()
        except (OSError, AttributeError):
            pass
        P.PdhCollectQueryData(self.q)

    def add(self, name, path):
        h = PTR()
        if not P.PdhAddEnglishCounterW(self.q, path, 0, c.byref(h)):
            self.counters[name] = h

    def gpu(self, pid):
        if "gpu" not in self.counters:
            return None, None
        h = self.counters["gpu"]
        size, count = w.DWORD(), w.DWORD()
        P.PdhGetFormattedCounterArrayW(h, 0x200, c.byref(size), c.byref(count), None)
        if not size.value:
            return None, None
        buf = c.create_string_buffer(size.value)
        if P.PdhGetFormattedCounterArrayW(h, 0x200, c.byref(size), c.byref(count), buf):
            return None, None
        items = c.cast(buf, c.POINTER(Item))
        values = [items[i].data.value for i in range(count.value)
                  if items[i].data.status in (0, 1) and items[i].name.startswith(f"pid_{pid}_")]
        return len(values), max(values, default=0.)

    def take(self, pid):
        P.PdhCollectQueryData(self.q)
        row = {}
        for name, h in self.counters.items():
            if name == "gpu":
                continue
            x = Counter()
            ok = not P.PdhGetFormattedCounterValue(h, 0x8200, None, c.byref(x))
            row[name] = x.value if ok and x.status in (0, 1) else None
        if "gpu" in self.counters:
            row["pid_gpu_engines"], row["pid_gpu_max_pct"] = self.gpu(pid) if pid else (None, None)
        mem = Memory()
        mem.length = c.sizeof(mem)
        must(K.GlobalMemoryStatusEx(c.byref(mem)))
        row["ram_total_MiB"] = mem.total/MIB
        row["ram_used_MiB"] = (mem.total-mem.free)/MIB
        if self.nv:
            util = (c.c_uint*2)()
            vram = (U64*3)()
            power = c.c_uint()
            temp = c.c_uint()
            if not self.nv.nvmlDeviceGetUtilizationRates(self.device, c.byref(util)):
                row["gpu_pct"], row["gpu_mem_busy_pct"] = util
            if not self.nv.nvmlDeviceGetMemoryInfo(self.device, c.byref(vram)):
                row["vram_total_MiB"], row["vram_used_MiB"] = vram[0]/MIB, vram[2]/MIB
            if not self.nv.nvmlDeviceGetPowerUsage(self.device, c.byref(power)):
                row["gpu_W"] = power.value/1000
            if not self.nv.nvmlDeviceGetTemperature(self.device, 0, c.byref(temp)):
                row["gpu_C"] = temp.value
        return row

    def close(self):
        if self.nv:
            self.nv.nvmlShutdown()
        P.PdhCloseQuery(self.q)


def profile(source, dest, log, options):
    os.chdir(ROOT)
    csv_path, meta_path = Path(log+".csv"), Path(log+".json")
    if any(p.exists() for p in (dest,csv_path,meta_path)):
        raise FileExistsError("Choose new filenames for the WAV and logs")
    if not source.is_file():
        raise FileNotFoundError(source)
    scratch = ROOT/".tmp"
    scratch.mkdir(exist_ok=True)
    for name in ("TEMP","TMP","TMPDIR"):
        os.environ[name] = str(scratch)
    os.environ["XDG_CACHE_HOME"] = str(ROOT/".cache")
    with_gpu = options[:1] == ["--with-gpu"]
    if with_gpu:
        options = options[1:]
    detailed = options[:1] == ["--detailed"]
    if detailed:
        options = options[1:]
    pin = None
    if options[:1] == ["--pin-lp"]:
        pin = int(options[1])
        if not 0 <= pin < min(N,8*c.sizeof(PTR)):
            raise ValueError("Invalid logical processor")
        options = options[2:]
    command = ["build-hd/piano.exe" if detailed else "build/piano.exe", "render", str(source), str(dest), *options]
    counters = Counters(with_gpu)
    handle = None
    observed = {}

    def thread_times():
        times = {}
        for tid, h in observed.items():
            kernel,user,_ = cpu(h,True)
            times[tid] = kernel+user
        return times

    clock = time.perf_counter
    observer_start = time.process_time()
    start = clock()
    try:
        with csv_path.open("x", encoding="utf-8", newline="") as out:
            writer = None

            def emit(phase, t, row):
                nonlocal writer
                entry = {"phase": phase, "seconds": round(t,4), **row}
                if writer is None:
                    extra = ["pid_cpu_s","pid_core_pct","pid_cpu_pct","pid_threads",
                             "pid_read_bytes","pid_write_bytes","pid_rss_MiB",
                             "pid_peak_rss_MiB","pid_private_MiB","pid_page_faults",
                             "busiest_thread_s","frames_done_s"]
                    fields = list(entry) + extra
                    for name in ("gpu_pct","gpu_mem_busy_pct","vram_total_MiB","vram_used_MiB","gpu_W","gpu_C"):
                        if with_gpu and name not in fields:
                            fields.append(name)
                    writer = csv.DictWriter(out, fieldnames=fields)
                    writer.writeheader()
                writer.writerow({k:round(v,6) if isinstance(v,float) else v for k,v in entry.items()})
                out.flush()

            for i in range(6):
                time.sleep(max(0,start+i+1-clock()))
                emit("idle", clock()-start, counters.take(None))
            print("Baseline complete",flush=True)
            begin = clock()
            child = subprocess.Popen(command, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
            handle = PTR(K.OpenProcess(0x410 if pin is None else 0x610, False, child.pid))
            must(handle)
            if pin is not None:
                must(K.SetProcessAffinityMask(handle, c.c_size_t(1 << pin)))
            print("Rendering",source,"PID",child.pid,flush=True)
            previous = seconds = 0.
            next_sample = begin+1
            peak = 0
            samples = 0
            while True:
                try:
                    child.wait(timeout=max(0.,next_sample-clock()))
                    break
                except subprocess.TimeoutExpired:
                    pass
                moment = clock()-begin
                status = process(handle)
                row = counters.take(child.pid)
                ids = thread_ids(child.pid)
                for tid in ids:
                    if tid not in observed:
                        h = PTR(K.OpenThread(0x0800, False, tid))
                        if h:
                            observed[tid] = h
                times = thread_times()
                if times:
                    row["busiest_thread_s"] = max(times.values())
                mem = WorkingSet()
                mem.size = c.sizeof(mem)
                if PS.GetProcessMemoryInfo(handle, c.byref(mem), mem.size):
                    row.update(pid_rss_MiB=mem.rss/MIB, pid_peak_rss_MiB=mem.peak/MIB,
                               pid_private_MiB=mem.private/MIB, pid_page_faults=mem.faults)
                    peak = max(peak,mem.peak)
                ct = status["cpu_s"]
                used = 100*(ct-seconds)/(moment-previous)
                row.update(pid_cpu_s=ct,pid_core_pct=used,pid_cpu_pct=used/N,
                           pid_threads=len(ids),pid_read_bytes=status["read_bytes"],
                           pid_write_bytes=status["write_bytes"])
                # Use the WAV header rather than filesystem metadata cached during a write.
                if dest.exists():
                    with dest.open("rb") as wav:
                        wav.seek(28)
                        bps = int.from_bytes(wav.read(4),"little")
                        if bps:
                            row["frames_done_s"] = max(0,wav.seek(0,2)-44)/bps
                emit("render",moment,row)
                seconds,previous = ct,moment
                samples += 1
                next_sample += 1
                if next_sample<clock():
                    next_sample = clock()+1
            status = process(handle)
            output = child.stdout.read().strip()
            child.stdout.close()
            status.update(command=command, pid=child.pid, logical_processors=N,
                          samples=samples,pin_lp=pin,with_gpu=with_gpu, peak_rss_bytes=peak, renderer=output,
                          result=child.returncode, sampler_cpu_s=time.process_time()-observer_start)
            times = thread_times()
            if times:
                status["thread_cpu_s"] = times
                status["busiest_thread_s"] = max(times.values())
            meta_path.write_text(json.dumps(status,indent=2),encoding="utf-8")
            print(json.dumps(status,indent=2))
            if child.returncode:
                raise RuntimeError(output)
    finally:
        for h in observed.values():
            K.CloseHandle(h)
        if handle:
            K.CloseHandle(handle)
        counters.close()


if __name__ == "__main__":
    if len(sys.argv)<4:
        sys.exit(__doc__)
    profile(Path(sys.argv[1]), Path(sys.argv[2]), sys.argv[3], sys.argv[4:])
