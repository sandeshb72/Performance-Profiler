# CS204 Project Report: Performance Profiler

## Objective

The goal is to build a performance profiler using Intel Pin dynamic binary instrumentation. The profiler records basic block and function traces, counts instructions per function, and produces a simple flat profile similar to `gprof`.

## What The Tool Measures

The tool measures instruction cost instead of time. Every time a Pin basic block executes, the profiler adds the number of instructions in that block to the owning function. At program end, functions are sorted by dynamic instruction count to produce the flat profile.

The profiler reports both:

- static instructions: instructions present in the function body according to Pin routine instrumentation
- dynamic instructions: instructions actually executed at runtime

## Instrumentation Design

The tool uses two Pin instrumentation levels:

- image/routine instrumentation to discover functions, count static instructions, and insert function-entry callbacks
- trace/basic-block instrumentation to count executed basic blocks and dynamic instructions

For each function, the profiler stores:

- function id
- function name
- image name
- routine start address
- static instruction count
- function entry count
- unique Pin basic blocks seen
- dynamic basic block executions
- dynamic instruction count

## Report Generation

At process exit, the profiler writes:

- `flat_profile.txt`: human-readable gprof-style flat profile
- `function_profile.csv`: sortable CSV table with all function metrics
- `bb_func_trace.csv`: ordered trace of function entries and basic block executions

The flat profile uses executed instruction count as the cost metric. This makes it deterministic and suitable for comparing algorithmic behavior across test inputs.

## Correctness Scope

The tool works for native C/C++ executables supported by Intel Pin. It does not parse C/C++ source directly; helper scripts compile source files first and then profile the generated executable.

For clean function names and accurate per-function boundaries, test code should be compiled with:

```bash
-g -O0 -fno-inline -fno-omit-frame-pointer
```

Optimized binaries can still be profiled, but inlining and compiler transformations may merge or remove function boundaries. This is a property of binary instrumentation and also affects traditional profilers.

## From-Scratch Work

The project uses Intel Pin's public APIs and normal tool build structure. The profiler-specific parts are implemented from scratch:

- function metadata table
- basic block and function trace writer
- per-function static and dynamic instruction counters
- gprof-style sorting and percentage calculations
- CSV and text report format
- runner scripts and examples

