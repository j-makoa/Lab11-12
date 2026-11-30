
---

# Lab 12 – Multithreading

**Name:** Jim Luzano-Belfield
**Course:** CPE-2600 Systems Programming, Section 111
**Assignment:** Lab 12 – Multithreading

## Overview of the multithreaded implementation

`mandel` has a new `-t <num>` option that sets how many threads compute a single image, from 1 to 20 (the default is 1). Values outside that range print an error and exit. `mandelmovie` also accepts `-t` and passes it to every `mandel` child it starts, so `./mandelmovie -p 5 -t 4` runs up to 5 processes at once, each computing its frame with 4 threads. All of the Lab 11 features, including `-p`, still work the same way.

The threading happens in `compute_image()`. The rows of the image are split into `-t` horizontal bands of nearly equal height. When the height doesn't divide evenly, the first few bands get one extra row each. A pthread start routine only takes one `void *` argument, so each thread gets its own `thread_args_t` struct holding:
- a pointer to the shared image
- the Mandelbrot-space bounds
- the iteration limit
- the first and last row of its band

Each thread runs `compute_region()`, which is the original pixel loop restricted to that thread's rows. The main thread calls `pthread_join` on every worker before the image is saved, so the JPEG is only written once every band is finished.

No mutexes or other synchronization are needed. Every pixel depends only on its own coordinates, which makes the problem "embarrassingly parallel", and no two threads ever write to the same row of the image. Images rendered with 1, 2, 3, 7, and 20 threads came out byte-for-byte identical, and ThreadSanitizer reported no data races.

## Runtime results

Each cell is the wall-clock time, in seconds, to generate all 50 frames with that combination of threads per process (`-t`) and processes (`-p`). The times were measured with bash's `time` in a single session.

| Threads \ Processes | 1 | 2 | 5 | 10 | 20 |
|---|---|---|---|---|---|
| **1** | 54.2 | 30.7 | 16.1 | 10.6 | 9.6 |
| **2** | 36.4 | 19.9 | 11.6 | 9.5 | 9.6 |
| **5** | 19.3 | 12.4 | 9.6 | 9.4 | 9.7 |
| **10** | 13.5 | 9.8 | **9.3** | 9.5 | 9.3 |
| **20** | 11.1 | 9.8 | 9.5 | 9.4 | 9.3 |

![Runtime by processes and threads](runtime_graph_lab12.png)

The single-thread, single-process time here (54.2 s) is lower than the 1-process time in the Lab 11 table (78.9 s). The two tables were measured on different days, so the laptop's power and thermal state differed between them. Comparisons should be made within one table, not across the two.

## Discussion

### Which technique impacted runtime more?

**Multiprocessing had the bigger impact.** At every count, using processes alone beat using threads alone:

| Count | Processes only (1 thread) | Threads only (1 process) |
|---|---|---|
| 2 | 30.7 s (1.8× speedup) | 36.4 s (1.5×) |
| 5 | 16.1 s (3.4×) | 19.3 s (2.8×) |
| 10 | 10.6 s (5.1×) | 13.5 s (4.0×) |
| 20 | 9.6 s (5.6×) | 11.1 s (4.9×) |

The main reason is **load balancing**. Mandelbrot work is not spread evenly across an image. Points inside or near the set run all the way to the iteration limit, while points far outside escape after a few iterations. When one image is cut into fixed horizontal bands, a band that contains a lot of the set takes much longer than a band of mostly fast-escaping points. Threads that finish early just sit idle, and the image isn't done until the slowest band finishes. The 2-thread case shows this clearly: two threads should ideally halve the time to about 27 s, but it took 36.4 s because one half of the image had much more work than the other.

Multiprocessing balances itself. Each process renders a whole frame, and `mandelmovie` hands out the next frame as soon as any child finishes, so a core that gets a cheap frame immediately picks up another one. That keeps every core busy until the last few frames.

The second reason is the work that threads cannot split up. Inside each `mandel` run, filling the image, encoding and writing the JPEG, and starting the process all happen on one thread, no matter what `-t` is. Multiple processes overlap those serial steps across different frames, but multiple threads inside one process cannot.

### Was there a "sweet spot"?

**Yes.** The fastest run was **10 threads × 5 processes at 9.3 s**, about a 5.8× speedup over 54.2 s. In practice the sweet spot is a plateau, not one exact cell. Once the total number of threads running (threads × processes) reaches about 20 and at least 2 processes are used, every combination lands between 9.3 and 9.8 s, and the differences between those cells are within run-to-run noise. Examples:
- 2 threads × 10 processes: 9.5 s
- 5 threads × 5 processes: 9.6 s
- 10 threads × 20 processes: 9.3 s
- 20 threads × 20 processes: 9.3 s

That plateau sits at about the number of logical cores on the laptop. Like the Lab 11 results, which flattened between 10 and 20 processes, it shows the same limit. The work is entirely CPU-bound, so once every core is busy, adding threads or processes gives the operating system more work to switch between but no extra hardware to run it on. A few oversubscribed combinations, such as 5 threads × 20 processes (9.7 s), were even slightly slower than the best cells because of that extra scheduling and context-switching overhead.

Mixing the two techniques also helped balance the threads. With only 1 process, 20 threads still took 11.1 s because of the uneven bands. Adding just 2 processes brought it down to 9.8 s, since another frame could fill a core whenever a thread in the first frame ran out of work. The best results came from using enough processes to keep the cores fed with whole frames, plus enough threads to make each frame finish quickly. Past roughly one worker per logical core, adding more of either did not help.
