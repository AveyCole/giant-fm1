#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
"""How hard the FM-1's audio works, over USB-MIDI (Niagara Drift's firmware, read-only).

  fm1_cpu.py [SECONDS]      poll for SECONDS (default 10), then print the load and the longest render
  fm1_cpu.py --cores        the second core (a build with OM_CPU2): whether it runs, its misreads, faults, bad
                            sums and echoes, how long its job takes and how long the first core waits, the supplies
  fm1_cpu.py --cores TEST   first start a test: soak (a 2 ms job each audio block, as the strings' share), off
                            (stop it), or one failure: misread, late, fault, nan (the strings' output spoiled); the
                            second core is retired till power-off and the audio plays on; then the report

The load is the share of each audio block's time spent rendering it (smoothed over ~16 blocks, to within 0.2 points);
the longest render is since the FM-1 started. The screen and the settings: the main loop turns the knobs and keys
into settings and draws the screen in the time the audio leaves, so a heavy sound makes them late, never skipped: its
frames a second, and the longest wait between two of its passes (how late a turn can reach the sound, plus one block). On a build with the second core, the load includes the first core's
waits for the strings' job; the wait is printed apart (its share, smoothed the same way), and the first core's own
work is the load less the wait. Late blocks are dropouts. Needs mido with python-rtmidi.
"""
import os
import sys
import time

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from fm1_install import PORT_RE, MidoBackend, pack7, pair_output, unpack7  # noqa: E402

QUERY = b"\xF0" + pack7(bytes([0x00, 0x59, 0x7E, 0, 0, 0, 0xFF])) + b"\xF7"


def parse(pkt):
    d = unpack7(pkt[1:-1])
    if len(d) != 39 or d[:3] != b"\x00\x59\x7E" or ~sum(d[6:38]) & 0xFF != d[38]:
        return None
    w = [int.from_bytes(d[6 + 4 * i:10 + 4 * i], "little") for i in range(8)]
    return dict(zip(["cpu_q8", "max_us", "budget_us", "late", "halves", "nested", "boots", "last_us"], w))


RAILS = "VDC14 {} ({:.2f} V), SYSVDD {} ({:.2f} V)"
GAVE_UP = {0: "no", 1: "it misread a job or its output failed the check", 2: "a job was late", 3: "barred (an earlier failure)", 4: "it faulted",
           5: "it didn't answer at its start"}


def rails(v):
    vdc, sys_ = v >> 8 & 7, v & 15
    return RAILS.format(vdc, 1.25 + 0.05 * vdc, sys_, 0.93 + 0.03 * sys_)


TESTS = {"off": 0, "soak": 1, "misread": 2, "late": 3, "fault": 4, "nan": 5}


def ask(link, cmd, body=b""):
    q = b"\xF0" + pack7(bytes([0x00, 0x59, cmd, len(body), 0, 0]) + body + bytes([~sum(body) & 0xFF])) + b"\xF7"
    for _ in range(3):                  # (the first query after the port opens is often lost)
        link.drain()
        link.send(q)
        t = time.monotonic() + 1.0
        while (left := t - time.monotonic()) > 0:
            p = link.read(left)
            d = p and unpack7(p[1:-1])
            if d and len(d) >= 7 and d[:3] == bytes([0x00, 0x59, cmd]) and ~sum(d[6:-1]) & 0xFF == d[-1]:
                return d[6:-1]
    return None


def cores(link, test=None):
    if test is not None:
        if ask(link, 0x79, bytes([TESTS[test]])) is None:
            sys.exit("fm1_cpu: no reply to the test (a build without the second core's tests)")
        if test in ("misread", "late", "fault", "nan"):
            time.sleep(0.5)             # (its one job, and the retirement)
    pages = []
    for cmd in (0x7B, 0x7A):
        q = b"\xF0" + pack7(bytes([0x00, 0x59, cmd, 0, 0, 0, 0xFF])) + b"\xF7"
        for _ in range(3):              # (the first query after the port opens is often lost)
            link.drain()
            link.send(q)
            t = time.monotonic() + 1.0
            while (left := t - time.monotonic()) > 0:
                p = link.read(left)
                d = p and unpack7(p[1:-1])
                if d and len(d) == 39 and d[:3] == bytes([0x00, 0x59, cmd]) and ~sum(d[6:38]) & 0xFF == d[38]:
                    pages.append([int.from_bytes(d[6 + 4 * i:10 + 4 * i], "little") for i in range(8)])
                    break
            if len(pages) == (cmd == 0x7B and 1 or 2):
                break
        else:
            sys.exit("fm1_cpu: no reply to --cores (a build without the second core's test)")
    (two, on, gave, jobs, rej, faults, bad, off_ms), (jmax, jlast, passes, wmax, stack, rboot, rnow, ms) = pages
    wmax, refused, echo, rboot = wmax & 0xFFFF, wmax >> 16, rboot >> 16, rboot & 0xFFFF
    print(f"up        {ms / 1000:.0f} s")
    print(f"second    {'started' if two else 'not started'}; {'running' if on else 'off'}; given up: "
          f"{GAVE_UP.get(gave, gave)}" + (f" at {off_ms / 1000:.1f} s" if off_ms else ""))
    print(f"jobs      {jobs} (misread {rej}, faults {faults}, bad table sums {bad} in {passes} passes, bad echoes "
          f"{echo}; flash calls refused while it worked {refused})")
    print(f"job       {jlast} us last, {jmax} us longest; the first core waited {wmax} us at most")
    st = ask(link, 0x76)                # the stacks (a build without it: CPU1's size unknown here)
    sw = [int.from_bytes(st[4 * i:4 * i + 4], "little") for i in range(8)] if st and len(st) == 32 else None
    print(f"stack     {stack} B used of {sw[4] if sw else '?'} (the second core's jobs)")
    if sw:
        print(f"stacks    CPU0 main {sw[0]:,} B used of {sw[1]:,}, interrupts {sw[2]:,} of {sw[3]:,} (since power-on)")
    print(f"supplies  boot {rails(rboot)}; now {rails(rnow)}")


def main():
    if "--cores" in sys.argv[1:]:
        be = MidoBackend()
        ins = [n for n in be.input_names() if PORT_RE.search(n)]
        if not ins:
            sys.exit("fm1_cpu: no FM-1 MIDI port")
        link = be.open(ins[0], pair_output(ins[0], [n for n in be.output_names() if PORT_RE.search(n)]))
        try:
            i = sys.argv.index("--cores")
            test = sys.argv[i + 1] if len(sys.argv) > i + 1 else None
            if test is not None and test not in TESTS:
                sys.exit(f"fm1_cpu: --cores TEST is one of {', '.join(TESTS)}")
            cores(link, test)
        finally:
            link.close()
        return
    secs = float(sys.argv[1]) if len(sys.argv) > 1 else 10.0
    be = MidoBackend()
    ins = [n for n in be.input_names() if PORT_RE.search(n)]
    if not ins:
        sys.exit("fm1_cpu: no FM-1 MIDI port")
    out = pair_output(ins[0], [n for n in be.output_names() if PORT_RE.search(n)])
    link = be.open(ins[0], out)
    loads, waits, wmax, first, last = [], [], 0, None, None
    ui = []                             # the main loop (0x78; empty: a build without it)
    try:
        end = time.monotonic() + secs
        while time.monotonic() < end:
            link.drain()
            link.send(QUERY)
            t = time.monotonic() + 1.0
            while (left := t - time.monotonic()) > 0:
                p = link.read(left)
                r = p and parse(p)
                if r:
                    first = first or r
                    last = r
                    loads.append(r["cpu_q8"] * 100 / 256)
                    break
            if waits is not None:       # the wait for the second core (0x77; None: a build without it)
                w = ask(link, 0x77)
                if w and len(w) == 32:
                    q8, _, wmax = (int.from_bytes(w[4 * i:4 * i + 4], "little") for i in range(3))
                    waits.append(q8 * 100 / 256)
                elif not waits:
                    waits = None
            if ui is not None:
                u = ask(link, 0x78)
                if u and len(u) == 32:
                    ui.append([int.from_bytes(u[4 * i:4 * i + 4], "little") for i in range(8)])
                elif not ui:
                    ui = None
            time.sleep(0.25)
    finally:
        link.close()
    if not last:
        sys.exit("fm1_cpu: no reply (not Niagara Drift, or an older build)")
    b = last["budget_us"]
    print(f"load      {sum(loads) / len(loads):5.1f} % average, {min(loads):.1f} .. {max(loads):.1f} % "
          f"({len(loads)} readings over {secs:g} s)")
    if waits:
        w = sum(waits) / len(waits)
        print(f"waiting   {w:5.1f} % average for the second core ({min(waits):.1f} .. {max(waits):.1f} %; longest "
              f"wait {wmax} us, since start); the first core's own work {sum(loads) / len(loads) - w:.1f} %")
    print(f"longest   {last['max_us']} us of {b} us a block ({100 * last['max_us'] / b:.1f} %, since start)")
    print(f"late      {last['late'] - first['late']} blocks in these {secs:g} s ({last['late']} since start)")
    print(f"blocks    {last['halves'] - first['halves']} rendered; boots {last['boots']}")
    if ui and len(ui) > 1:
        (f0, p0, *_, ms0, _), (f1, p1, fmax, _, pmax, _, ms1, _) = ui[0], ui[-1]
        dt = (ms1 - ms0) / 1000 or 1
        fwin = max(u[3] for u in ui[1:])  # (each reading's window: since the one before it)
        pwin = max(u[5] for u in ui[1:])
        print(f"screen    {(f1 - f0) / dt:5.1f} frames/s (60 at most); longest gap {fwin} ms in these {secs:g} s "
              f"({fmax} ms since start)")
        print(f"settings  a turn or a key reaches the engine within {pwin / 1000:.1f} ms in these {secs:g} s "
              f"({pmax / 1000:.1f} ms since start), then its next block; {(p1 - p0) / dt:,.0f} passes/s")


if __name__ == "__main__":
    main()
