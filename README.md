# CS204 Performance Profiler

This project is an Intel Pin based performance profiler for native C/C++ programs.

It generates:

- a basic block execution trace
- a function entry trace
- static instruction counts for each discovered function
- dynamic instruction counts per function
- a simple gprof-style flat profile where "cost" is measured in executed instructions

The Pin API and build skeleton follow the normal Pin tool workflow. The profiling logic, trace format, counters, sorting, and report generation are written from scratch for this project.

## Requirements

- Intel Pin 3.x or 4.x
- GCC/G++ on Linux, or a Pin-supported Windows build environment
- a native C/C++ executable to profile

For the clearest function-level output, compile test programs with symbols and limited optimization:

```bash
-g -O0 -fno-inline -fno-omit-frame-pointer
```

Optimized binaries still work, but inlined functions may not appear as separate runtime functions because Pin instruments the generated executable, not the original source text.

## Build The Pin Tool

From this project root:

```bash
make -C pin_tool PIN_ROOT=/path/to/pin obj-intel64/perf_profiler.so
```

On Windows, Pin's make infrastructure normally produces:

```text
pin_tool/obj-intel64/perf_profiler.dll
```

## Run On An Existing Executable

Linux:

```bash
bash scripts/profile_executable.sh ./path/to/program arg1 arg2
```

PowerShell:

```powershell
.\scripts\profile_executable.ps1 -Executable .\path\to\program.exe -PinRoot C:\path\to\pin -- arg1 arg2
```

## Compile And Profile A C/C++ Source File

Linux:

```bash
bash scripts/profile_source.sh examples/sample.c 10
bash scripts/profile_source.sh examples/sample.cpp 12
```

PowerShell:

```powershell
.\scripts\profile_source.ps1 -Source .\examples\sample.c -PinRoot C:\path\to\pin -- 10
.\scripts\profile_source.ps1 -Source .\examples\sample.cpp -PinRoot C:\path\to\pin -- 12
```

The scripts compile the source into `build/profiler/`, build the Pin tool, and place profiler outputs in `output/`.

## Direct Pin Command

```bash
/path/to/pin/pin \
  -t pin_tool/obj-intel64/perf_profiler.so \
  -o output/flat_profile.txt \
  -csv output/function_profile.csv \
  -trace output/bb_func_trace.csv \
  -trace_limit 200000 \
  -- ./build/profiler/sample_c 10
```

## Output Files

`output/flat_profile.txt`

Gprof-style text report sorted by dynamic instruction count. The main columns are:

- `% inst`: percent of all profiled dynamic instructions
- `cum inst`: cumulative dynamic instructions while walking the sorted table
- `self inst`: dynamic instructions attributed to the function
- `calls`: number of observed function entries
- `self/call`: dynamic instructions divided by calls
- `static inst`: number of static instructions in the function body
- `bbl exec`: dynamic basic block executions
- `unique bbl`: unique Pin basic blocks seen for the function

`output/function_profile.csv`

Machine-readable function metrics.

`output/bb_func_trace.csv`

Ordered function-entry and basic-block trace. Each row records the event type, event sequence, thread id, function id, function name, image, address, and instruction count.

## Useful Tool Knobs

Pass these after `-t <tool>` and before `-- <program>`:

```text
-o <file>                  text flat profile path
-csv <file>                CSV profile path
-trace <file>              trace CSV path
-emit_trace 0|1            enable trace file generation
-trace_limit <n>           max trace rows, 0 means unlimited
-trace_bbl 0|1             include basic block rows in trace
-trace_functions 0|1       include function entry rows in trace
-profile_shared_libs 0|1   profile shared libraries too
-show_zero 0|1             include never-executed discovered functions in reports
```

By default, the profiler focuses on the main executable so the report is readable for coursework tests. Use `-profile_shared_libs 1` when you also want library functions.

## Notes

- Pin must run the compiled executable. A raw `.c` or `.cpp` file is first compiled by the helper script.
- Function names require symbols. If a binary is stripped, the profiler still records executed instructions but may group them under an unknown function bucket.
- Pin's dynamic basic blocks are discovered at runtime and may differ from textbook compiler basic blocks.
