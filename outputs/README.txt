L6 HOMEWORK - Runtime Investigation and Tracing

Guarantee: the control thread must start processing an event within 10 ms
of the timer making it ready.

Same detector and workload in both runs, only the control priority differs:
  control priority 7 (original):   latency 40 ms, missed 15/15
  control priority 3 (corrected):  latency  0 ms, missed  0/15

(The real delay is 45 ms; the detector reads 40 ms because uptime advances
in 10 ms ticks on native_sim.)

Kernel Shell (kernel thread list):
  maintenance  priority 4
  control      priority 7  (3 after the fix)

CTF trace, seq=1, original priorities:
  0.750  control and maintenance become ready
  0.750  scheduler switches to maintenance
  0.750  maintenance busy-waits 45 ms, control waits
  0.795  maintenance blocks, scheduler switches to control

With priority 3, control is switched in at 0.750 and maintenance runs after it.

Root Cause:
The timer makes both threads ready at the same moment. Maintenance had the
higher priority, so it ran first and busy-waited 45 ms without blocking or
yielding. Control could not start until that ended.

Fix:
Raising control to priority 3 (above maintenance at 4) makes the scheduler
run control first. If maintenance is already running, control preempts it.
Start latency drops from 45 ms to 0 and there are no deadline misses.

Files:
  prio7/, prio3/   console.log (latency output and shell output),
                   ctf/ (raw trace), trace_decoded.txt, trace_seq1_excerpt.txt
