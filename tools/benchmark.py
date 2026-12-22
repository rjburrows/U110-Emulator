"""Run isolated U-110 processor workloads and write CSV to stdout."""
import argparse
import itertools
import subprocess
import sys

HEADER = ("instances,rate,frames,parts,channels,editor,blocks,cpu_pct_one_core,"
          "rss_delta_mib,median_us,p99_us,max_us,late_batches,deferred_blocks")


def cases(full, multi_only=False):
    if full:
        return itertools.product((1, 4, 8, 16), (44100, 48000, 96000), (32, 64, 128, 256, 512),
                                 (0, 1, 6), (2, 8), ("closed", "hidden", "open"))
    multi = [(n, 48000, 128, 6, 8, "closed") for n in (1, 4, 8, 16)]
    if multi_only:
        return multi
    return multi + [
        (1, 44100, 32, 0, 2, "closed"), (1, 96000, 64, 1, 2, "closed"),
        (1, 48000, 256, 1, 2, "hidden"), (1, 48000, 512, 1, 2, "open")]


def measure(executable, folder, case, blocks):
    command = [executable, "--benchmark", folder, *map(str, case), str(blocks)]
    result = subprocess.run(command, stdout=subprocess.PIPE, text=True, check=True)
    rows = [line[6:] for line in result.stdout.splitlines() if line.startswith("BENCH,")]
    expected = ",".join(command[3:]) + ","
    if len(rows) != 1 or not rows[0].startswith(expected):
        raise RuntimeError(f"Expected one matching benchmark result for {case}")
    return rows[0]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("shell_test")
    parser.add_argument("rom_folder")
    parser.add_argument("--compare", metavar="BASELINE", help="alternate baseline and candidate order by trial")
    group = parser.add_mutually_exclusive_group()
    group.add_argument("--multi-only", action="store_true", help="six-part playback with 1, 4, 8 and 16 processors")
    group.add_argument("--full", action="store_true", help="run all 1080 combinations")
    parser.add_argument("--blocks", type=int, default=1024)
    parser.add_argument("--repeat", type=int, default=1)
    parser.add_argument("--gate", action="store_true", help="fail if any median CPU rises over 10 percent")
    args = parser.parse_args()
    if args.gate and (not args.compare or not args.multi_only or args.repeat < 3 or args.blocks < 512):
        parser.error("--gate requires --compare, --multi-only, >=3 repeats and >=512 blocks")
    results = []
    if args.repeat < 1 or not 1 <= args.blocks <= 1000000:
        parser.error("repeat and blocks must be positive, with at most 1000000 blocks")
    print(("trial,build," if args.compare else "") + HEADER, flush=True)
    programs = [("candidate", args.shell_test)]
    if args.compare:
        programs.insert(0, ("baseline", args.compare))
    for trial in range(args.repeat):
        for case in cases(args.full, args.multi_only):
            for name, executable in programs:
                row = measure(executable, args.rom_folder, case, args.blocks)
                prefix = f"{trial+1},{name}," if args.compare else ""
                print(prefix + row, flush=True)
                if args.gate:
                    results.append(dict(zip(("trial,build," + HEADER).split(","), (prefix + row).split(","))))
        programs.reverse()
    if args.gate:
        from contextlib import redirect_stdout
        from performance_gate import evaluate
        with redirect_stdout(sys.stderr):
            if evaluate(results):
                sys.exit("Median CPU exceeded the 10% release threshold")


if __name__ == "__main__":
    main()
