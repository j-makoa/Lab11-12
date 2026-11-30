# Lab 11 – Multiprocessing

**Name:** Jim Luzano-Belfield
**Course:** CPE-2600 Systems Programming, Section 111
**Assignment:** Lab 11 – Multiprocessing

## Overview

`mandelmovie` generates the frames of a movie that zooms into the Mandelbrot set. It does not compute any pixels itself. For every frame it forks a child process, and the child uses `execl` to replace itself with the provided `mandel` program, passing it the center point, scale, image size, iteration limit, and an output file name (`mandel0.jpg` … `mandel49.jpg`).

The number of children that may run at the same time is set with `-p`. The parent keeps a count of running children. Before forking a new one, if the count has reached the limit, the parent calls `wait()` to block until any child finishes, then starts the next frame in its place. After the last frame has been started, the parent waits for every remaining child before it exits. Each child is independent once forked, so no pipes or shared memory are needed.

The zoom is geometric: each frame's scale is the previous one multiplied by a constant factor, so the movie flies in at a steady visual speed from a scale of 4 (the whole set) down to 0.00005. The default target is Seahorse Valley, at (-0.7436438870371587, 0.13182590420531198).

### Changes to the provided `mandel` program

- `iteration_to_color()` now uses a smooth cosine color palette instead of gray, and points inside the set are drawn black.
- The `getopt` return value is stored in an `int` instead of a `char`. With a `char`, the `-1` end-of-options value can be misread on platforms where `char` is unsigned.
- The help text lists the correct default output file (`mandel.jpg`).

## Building and running

```bash
sudo apt install libjpeg-dev ffmpeg
make                       # builds mandel and mandelmovie
./mandelmovie -p 5         # 50 frames using up to 5 child processes
make movie                 # stitches mandel0.jpg..mandel49.jpg into mandel.mpg
```

### `mandelmovie` options

| Option | Meaning | Default |
|---|---|---|
| `-p <procs>` | Child processes running at once | 1 |
| `-n <frames>` | Number of frames | 50 |
| `-x <coord>` | X coordinate of zoom target | -0.7436438870 |
| `-y <coord>` | Y coordinate of zoom target | 0.1318259042 |
| `-s <scale>` | Starting scale | 4 |
| `-e <scale>` | Ending scale | 0.00005 |
| `-W <pixels>` | Width and height of each frame | 800 |
| `-m <max>` | Max iterations per point | 1000 |
| `-h` | Help | |

Any process count from 1 up to the number of frames works. A larger value is reduced to the number of frames.

The movie is played at 10 frames per second, so 50 frames make a 5-second movie (`mandel.mpg` in this repo).

## Runtime results

Runtimes were measured with bash's `time` command, using the `real` (wall-clock) time. `mandelmovie` was run once for each process count, generating all 50 frames each time.

| Child processes | Real time (s) | User time (s) | Speedup vs 1 |
|---|---|---|---|
| 1 | 78.9 | 78.6 | 1.0× |
| 2 | 36.8 | 72.9 | 2.1× |
| 5 | 17.1 | 83.9 | 4.6× |
| 10 | 9.1 | 86.3 | 8.7× |
| 20 | 8.0 | 99.4 | 9.9× |
| 50 | 8.5 | 104.4 | 9.3× |

![Runtime vs number of processes](runtime_graph.png)

## Discussion

Using more processes made the program much faster at first. One process took 78.9 s, and every step up to 10 processes cut the runtime nearly in proportion: 2 processes ran about 2.1× faster, 5 ran 4.6× faster, and 10 ran 8.7× faster, finishing in 9.1 s. Going from 10 to 20 processes, though, only saved about one more second (9.1 s to 8.0 s), and 50 processes (one per frame) was actually slightly *slower* than 20, at 8.5 s. The curve flattens out and then starts to tick back up.

Rendering a frame is purely CPU-bound work, with almost no time spent waiting on files or the network. Each running child keeps one CPU core busy, so as long as there are idle cores, each added process adds another core's worth of work, and the runtime drops in proportion. Once the number of processes passes the number of cores the machine can actually run at once, the extra processes have nowhere new to run. The operating system just takes turns running them on the cores it already has, so the runtime stops improving.

The `user` time shows the same thing from another angle. It is the total CPU time added up across all processes, and the total work (50 frames) never changes. From 1 to 10 processes, it stays fairly steady at roughly 73–86 s. At 20 processes it jumps to 99 s, and at 50 it reaches 104 s, even though the wall-clock time barely improved or got worse. That means each process was getting less work done per second of CPU time. This is what happens when processes are competing for the same physical hardware: with hyperthreading, two logical cores share one physical core and slow each other down, and extra context switching adds a little more overhead. The `sys` time also rose steadily, from 0.27 s with 1 process to 0.87 s with 20 and 1.38 s with 50, which fits the extra work the kernel does creating, scheduling, and switching between more processes.

So using more processes does **not** always speed things up. The speedup is close to linear until the process count reaches the number of available cores, and beyond that it levels off. Past that point, extra processes cost more CPU time and kernel overhead than they save, which is why 50 processes ran slower than 20.

One more detail affects how well the work spreads out. Frames are not equal in cost: the deeper frames near the end of the zoom contain more of the detailed boundary of the set, so they need more iterations per pixel and take longer. Because the parent hands out a new frame as soon as any child finishes, a core that finished a cheap frame immediately picks up the next one. This keeps all the cores busy, which is why the speedup stays so close to linear up to 10 processes.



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
