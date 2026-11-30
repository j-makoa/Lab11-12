# plot_timing.py
# Name: Jim Luzano-Belfield
# Assignment: Lab 12 - Multithreading
# Section: CPE-2600-<SECTION>
#
# Plots timing.csv (threads,processes,seconds from run_timing.sh) into
# runtime_graph.png: runtime vs number of processes, one line per thread count.
# Usage: python3 plot_timing.py timing.csv runtime_graph.png
import csv, sys
import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt

rows = list(csv.DictReader(open(sys.argv[1])))
threads = sorted({int(r["threads"]) for r in rows})
procs = sorted({int(r["processes"]) for r in rows})
secs = {(int(r["threads"]), int(r["processes"])): float(r["seconds"]) for r in rows}

S = "#fcfcfb"; T1 = "#0b0b0b"; T2 = "#52514e"; G = "#e4e3df"
# thread counts are ordered, so use one blue ramp, light (few threads) to dark (many)
RAMP = ["#86b6ef", "#5598e7", "#2a78d6", "#1c5cab", "#104281", "#0d366b"]

plt.rcParams.update({"font.family": "DejaVu Sans", "font.size": 11})
fig, ax = plt.subplots(figsize=(8, 4.8), dpi=150)
fig.patch.set_facecolor(S); ax.set_facecolor(S)

top = max(secs.values())
for k, t in enumerate(threads):
    xs = [p for p in procs if (t, p) in secs]
    ys = [secs[(t, p)] for p in xs]
    ax.plot(xs, ys, color=RAMP[min(k, len(RAMP) - 1)], lw=2, marker="o", ms=7,
            mec=S, mew=2, zorder=3, label=f"{t} thread{'s' if t > 1 else ''}")

best = min(secs, key=secs.get)
ax.annotate(f"fastest: {secs[best]:.1f} s\n({best[0]} threads, {best[1]} processes)",
            (best[1], secs[best]), textcoords="offset points", xytext=(0, 28),
            ha="center", color=T1, fontsize=9.5,
            arrowprops=dict(arrowstyle="-", color=T2, lw=1))
ax.annotate(f"{secs[(threads[0], procs[0])]:.1f} s", (procs[0], secs[(threads[0], procs[0])]),
            textcoords="offset points", xytext=(10, 4), ha="left", color=T1, fontsize=10)

ax.set_xscale("log"); ax.set_xticks(procs); ax.set_xticklabels([str(p) for p in procs])
ax.minorticks_off(); ax.set_ylim(0, top * 1.12)
ax.set_xlabel("Number of child processes (-p)", color=T2)
ax.set_ylabel("Runtime for 50 frames (s)", color=T2)
ax.set_title("mandelmovie runtime by processes and threads per process",
             color=T1, loc="left", fontsize=13, pad=12)
ax.grid(axis="y", color=G, lw=1); ax.set_axisbelow(True)
for s in ("top", "right", "left"):
    ax.spines[s].set_visible(False)
ax.spines["bottom"].set_color(T2); ax.tick_params(colors=T2, length=0)
leg = ax.legend(frameon=False, loc="upper right", title="Threads per process (-t)",
                fontsize=9.5, title_fontsize=9.5)
for txt in leg.get_texts():
    txt.set_color(T2)
leg.get_title().set_color(T2)
fig.tight_layout(); fig.savefig(sys.argv[2], facecolor=S)
