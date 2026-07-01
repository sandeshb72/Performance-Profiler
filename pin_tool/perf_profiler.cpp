#include "pin.H"

#include <algorithm>
#include <stdio.h>
#include <fstream>
#include <iomanip>
#include <limits>
#include <map>
#include <set>
#include <sstream>
#include <string>
#include <vector>

using std::fixed;
using std::left;
using std::map;
using std::ofstream;
using std::ostringstream;
using std::pair;
using std::right;
using std::set;
using std::setprecision;
using std::setw;
using std::string;
using std::vector;

KNOB<string> KnobTextOutput(KNOB_MODE_WRITEONCE, "pintool", "o", "flat_profile.txt",
                            "text gprof-style flat profile output file");
KNOB<string> KnobCsvOutput(KNOB_MODE_WRITEONCE, "pintool", "csv", "function_profile.csv",
                           "CSV function profile output file");
KNOB<string> KnobTraceOutput(KNOB_MODE_WRITEONCE, "pintool", "trace", "bb_func_trace.csv",
                             "CSV function/basic-block trace output file");
KNOB<BOOL> KnobEmitTrace(KNOB_MODE_WRITEONCE, "pintool", "emit_trace", "1",
                         "write function and basic-block trace");
KNOB<UINT64> KnobTraceLimit(KNOB_MODE_WRITEONCE, "pintool", "trace_limit", "200000",
                            "maximum trace rows to write, 0 means unlimited");
KNOB<BOOL> KnobTraceBasicBlocks(KNOB_MODE_WRITEONCE, "pintool", "trace_bbl", "1",
                                "include basic block execution rows in trace");
KNOB<BOOL> KnobTraceFunctions(KNOB_MODE_WRITEONCE, "pintool", "trace_functions", "1",
                              "include function entry rows in trace");
KNOB<BOOL> KnobProfileSharedLibraries(KNOB_MODE_WRITEONCE, "pintool", "profile_shared_libs", "0",
                                      "profile shared libraries in addition to the main executable");
KNOB<BOOL> KnobShowZeroRows(KNOB_MODE_WRITEONCE, "pintool", "show_zero", "1",
                            "include discovered functions that never executed");

struct FunctionStats
{
    UINT32 id;
    string name;
    string image;
    ADDRINT startAddress;
    BOOL isMainExecutable;
    UINT64 staticInstructions;
    UINT64 uniqueBasicBlocks;
    UINT64 basicBlockExecutions;
    UINT64 calls;
    UINT64 dynamicInstructions;
};
//global variables
static PIN_LOCK globalLock;       //used to prevent data corruption and multithreading   
static vector<FunctionStats> functions;
static map<ADDRINT, UINT32> functionByStart;
static map<ADDRINT, UINT32> unknownFunctionByImageBase;
static set<ADDRINT> instrumentedRoutineStarts;
static set<pair<ADDRINT, UINT32> > seenBasicBlocks;

static ofstream traceFile;
static UINT64 traceRowsWritten = 0;
static UINT64 traceSequence = 0;
static BOOL traceTruncated = FALSE;
static UINT64 totalDynamicInstructions = 0;
static UINT64 totalBasicBlockExecutions = 0;

static string HexAddress(ADDRINT value)
{
    ostringstream out;
    out << "0x" << std::hex << value;
    return out.str();
}

static string BaseName(const string &path)
{
    const string::size_type slash = path.find_last_of("/\\");
    if (slash == string::npos)
    {
        return path;
    }
    return path.substr(slash + 1);
}

static string CsvEscape(const string &value)
{
    BOOL needsQuotes = FALSE;
    for (string::const_iterator it = value.begin(); it != value.end(); ++it)
    {
        if (*it == ',' || *it == '"' || *it == '\n' || *it == '\r')
        {
            needsQuotes = TRUE;
            break;
        }
    }

    if (!needsQuotes)
    {
        return value;
    }

    string escaped = "\"";
    for (string::const_iterator it = value.begin(); it != value.end(); ++it)
    {
        if (*it == '"')
        {
            escaped += "\"\"";
        }
        else
        {
            escaped += *it;
        }
    }
    escaped += "\"";
    return escaped;
}

static BOOL IsImageIncluded(IMG img)
{
    if (!IMG_Valid(img))
    {
        return FALSE;
    }
    return KnobProfileSharedLibraries.Value() || IMG_IsMainExecutable(img);
}

static UINT32 RegisterFunction(ADDRINT startAddress, const string &name, const string &image, BOOL isMainExecutable)
{
    PIN_GetLock(&globalLock, 1);

    map<ADDRINT, UINT32>::const_iterator existing = functionByStart.find(startAddress);
    if (existing != functionByStart.end())
    {
        const UINT32 id = existing->second;
        PIN_ReleaseLock(&globalLock);
        return id;
    }

    FunctionStats stats;
    stats.id = static_cast<UINT32>(functions.size());
    stats.name = name;
    stats.image = image;
    stats.startAddress = startAddress;
    stats.isMainExecutable = isMainExecutable;
    stats.staticInstructions = 0;
    stats.uniqueBasicBlocks = 0;
    stats.basicBlockExecutions = 0;
    stats.calls = 0;
    stats.dynamicInstructions = 0;

    functions.push_back(stats);
    functionByStart[startAddress] = stats.id;

    PIN_ReleaseLock(&globalLock);
    return stats.id;
}

static UINT32 RegisterSyntheticFunction(ADDRINT displayAddress, const string &name, const string &image, BOOL isMainExecutable)
{
    PIN_GetLock(&globalLock, 1);

    FunctionStats stats;
    stats.id = static_cast<UINT32>(functions.size());
    stats.name = name;
    stats.image = image;
    stats.startAddress = displayAddress;
    stats.isMainExecutable = isMainExecutable;
    stats.staticInstructions = 0;
    stats.uniqueBasicBlocks = 0;
    stats.basicBlockExecutions = 0;
    stats.calls = 0;
    stats.dynamicInstructions = 0;

    functions.push_back(stats);

    PIN_ReleaseLock(&globalLock);
    return stats.id;
}

static UINT32 GetRoutineFunctionId(RTN rtn, IMG img)
{
    const ADDRINT start = RTN_Address(rtn);
    string name = RTN_Name(rtn);
    if (name.empty())
    {
        name = string("[anonymous@") + HexAddress(start) + "]";
    }
    else
    {
        name = PIN_UndecorateSymbolName(name, UNDECORATION_NAME_ONLY);
    }

    const string image = IMG_Valid(img) ? BaseName(IMG_Name(img)) : string("[unknown-image]");
    return RegisterFunction(start, name, image, IMG_Valid(img) ? IMG_IsMainExecutable(img) : FALSE);
}

static UINT32 GetUnknownFunctionId(ADDRINT address, IMG img)
{
    const ADDRINT imageBase = IMG_Valid(img) ? IMG_LowAddress(img) : (address & ~static_cast<ADDRINT>(0xfff));

    PIN_GetLock(&globalLock, 1);
    map<ADDRINT, UINT32>::const_iterator existing = unknownFunctionByImageBase.find(imageBase);
    if (existing != unknownFunctionByImageBase.end())
    {
        const UINT32 id = existing->second;
        PIN_ReleaseLock(&globalLock);
        return id;
    }
    PIN_ReleaseLock(&globalLock);

    const string image = IMG_Valid(img) ? BaseName(IMG_Name(img)) : string("[unknown-image]");
    const string name = string("[unknown function in ") + image + "]";
    const UINT32 id = RegisterSyntheticFunction(imageBase, name, image, IMG_Valid(img) ? IMG_IsMainExecutable(img) : FALSE);

    PIN_GetLock(&globalLock, 1);
    unknownFunctionByImageBase[imageBase] = id;
    PIN_ReleaseLock(&globalLock);

    return id;
}

static UINT32 FunctionIdForAddress(ADDRINT address, IMG img)
{
    RTN rtn = RTN_FindByAddress(address);
    if (RTN_Valid(rtn))
    {
        return GetRoutineFunctionId(rtn, img);
    }
    return GetUnknownFunctionId(address, img);
}

static VOID SetStaticInstructionCount(UINT32 functionId, UINT64 count)
{
    PIN_GetLock(&globalLock, 1);
    if (functionId < functions.size())
    {
        functions[functionId].staticInstructions = count;
    }
    PIN_ReleaseLock(&globalLock);
}

static BOOL MarkRoutineEntryInstrumented(ADDRINT startAddress)
{
    PIN_GetLock(&globalLock, 1);
    const BOOL inserted = instrumentedRoutineStarts.insert(startAddress).second ? TRUE : FALSE;
    PIN_ReleaseLock(&globalLock);
    return inserted;
}

static VOID RegisterStaticBasicBlock(UINT32 functionId, ADDRINT address, UINT32 instructionCount)
{
    PIN_GetLock(&globalLock, 1);
    if (functionId < functions.size())
    {
        const pair<ADDRINT, UINT32> key(address, instructionCount);
        if (seenBasicBlocks.insert(key).second)
        {
            functions[functionId].uniqueBasicBlocks++;
        }
    }
    PIN_ReleaseLock(&globalLock);
}

static BOOL CanWriteTraceRow()
{
    if (!KnobEmitTrace.Value())
    {
        return FALSE;
    }

    const UINT64 limit = KnobTraceLimit.Value();
    if (limit != 0 && traceRowsWritten >= limit)
    {
        traceTruncated = TRUE;
        return FALSE;
    }

    return TRUE;
}

static VOID WriteTraceRow(const char *eventName, THREADID threadId, const FunctionStats &stats,
                          ADDRINT address, UINT32 instructionCount)
{
    if (!CanWriteTraceRow())
    {
        return;
    }

    traceFile << eventName << ','
              << traceSequence++ << ','
              << threadId << ','
              << stats.id << ','
              << CsvEscape(stats.name) << ','
              << CsvEscape(stats.image) << ','
              << HexAddress(address) << ','
              << instructionCount << ','
              << totalDynamicInstructions << '\n';
    traceRowsWritten++;
}

static VOID RecordFunctionEnter(UINT32 functionId, THREADID threadId, ADDRINT instructionPointer)
{
    PIN_GetLock(&globalLock, static_cast<INT32>(threadId) + 1);
    if (functionId < functions.size())
    {
        functions[functionId].calls++;
        if (KnobTraceFunctions.Value())
        {
            WriteTraceRow("FUNC_ENTER", threadId, functions[functionId], instructionPointer, 0);
        }
    }
    PIN_ReleaseLock(&globalLock);
}

static VOID RecordBasicBlock(UINT32 functionId, ADDRINT address, UINT32 instructionCount, THREADID threadId)
{
    PIN_GetLock(&globalLock, static_cast<INT32>(threadId) + 1);
    if (functionId < functions.size())
    {
        functions[functionId].basicBlockExecutions++;
        functions[functionId].dynamicInstructions += instructionCount;
        totalBasicBlockExecutions++;
        totalDynamicInstructions += instructionCount;

        if (KnobTraceBasicBlocks.Value())
        {
            WriteTraceRow("BBL", threadId, functions[functionId], address, instructionCount);
        }
    }
    PIN_ReleaseLock(&globalLock);
}

static VOID ImageLoad(IMG img, VOID *v)
{
    if (!IsImageIncluded(img))
    {
        return;
    }

    for (SEC sec = IMG_SecHead(img); SEC_Valid(sec); sec = SEC_Next(sec))
    {
        for (RTN rtn = SEC_RtnHead(sec); RTN_Valid(rtn); rtn = RTN_Next(rtn))
        {
            const ADDRINT start = RTN_Address(rtn);
            if (start == 0)
            {
                continue;
            }

            const UINT32 functionId = GetRoutineFunctionId(rtn, img);

            RTN_Open(rtn);

            UINT64 staticInstructionCount = 0;
            for (INS ins = RTN_InsHead(rtn); INS_Valid(ins); ins = INS_Next(ins))
            {
                staticInstructionCount++;
            }
            SetStaticInstructionCount(functionId, staticInstructionCount);

            if (MarkRoutineEntryInstrumented(start))
            {
                RTN_InsertCall(rtn, IPOINT_BEFORE, (AFUNPTR)RecordFunctionEnter,
                               IARG_UINT32, functionId,
                               IARG_THREAD_ID,
                               IARG_INST_PTR,
                               IARG_END);
            }

            RTN_Close(rtn);
        }
    }
}

static VOID TraceLoad(TRACE trace, VOID *v)
{
    for (BBL bbl = TRACE_BblHead(trace); BBL_Valid(bbl); bbl = BBL_Next(bbl))
    {
        const ADDRINT address = BBL_Address(bbl);
        IMG img = IMG_FindByAddress(address);

        if (!IsImageIncluded(img))
        {
            continue;
        }

        const UINT32 instructionCount = BBL_NumIns(bbl);
        const UINT32 functionId = FunctionIdForAddress(address, img);

        RegisterStaticBasicBlock(functionId, address, instructionCount);

        BBL_InsertCall(bbl, IPOINT_BEFORE, (AFUNPTR)RecordBasicBlock,
                       IARG_UINT32, functionId,
                       IARG_ADDRINT, address,
                       IARG_UINT32, instructionCount,
                       IARG_THREAD_ID,
                       IARG_END);
    }
}

static BOOL ShouldIncludeInReport(const FunctionStats &stats)
{
    return KnobShowZeroRows.Value() || stats.dynamicInstructions != 0 || stats.calls != 0;
}

static vector<FunctionStats> ReportRows()
{
    vector<FunctionStats> snapshot;

    PIN_GetLock(&globalLock, 1);
    snapshot = functions;
    PIN_ReleaseLock(&globalLock);

    vector<FunctionStats> rows;
    for (vector<FunctionStats>::const_iterator it = snapshot.begin(); it != snapshot.end(); ++it)
    {
        if (ShouldIncludeInReport(*it))
        {
            rows.push_back(*it);
        }
    }

    std::sort(rows.begin(), rows.end(), [](const FunctionStats &a, const FunctionStats &b) {
        if (a.dynamicInstructions != b.dynamicInstructions)
        {
            return a.dynamicInstructions > b.dynamicInstructions;
        }
        if (a.calls != b.calls)
        {
            return a.calls > b.calls;
        }
        return a.name < b.name;
    });

    return rows;
}

static VOID WriteTextReport(const vector<FunctionStats> &rows, UINT64 totalInstructions,
                            UINT64 bblExecutions, UINT64 traceRows, BOOL wasTraceTruncated)
{
    ofstream out(KnobTextOutput.Value().c_str());
    if (!out)
    {
        fprintf(stderr, "perf_profiler: could not open %s\n", KnobTextOutput.Value().c_str());
        return;
    }

    out << "Flat profile (instruction based)" << '\n';
    out << "Each unit is one dynamic instruction executed in instrumented code." << '\n';
    out << "Profile scope: "
        << (KnobProfileSharedLibraries.Value() ? "main executable and shared libraries" : "main executable only")
        << '\n';
    out << "Total dynamic instructions: " << totalInstructions << '\n';
    out << "Total basic block executions: " << bblExecutions << '\n';
    out << "Trace rows written: " << traceRows;
    if (wasTraceTruncated)
    {
        out << " (truncated by -trace_limit)";
    }
    out << "\n\n";

    out << right << setw(8) << "% inst"
        << setw(16) << "cum inst"
        << setw(16) << "self inst"
        << setw(12) << "calls"
        << setw(16) << "self/call"
        << setw(14) << "static inst"
        << setw(12) << "bbl exec"
        << setw(12) << "unique bbl"
        << "  function" << '\n';

    UINT64 cumulative = 0;
    for (vector<FunctionStats>::const_iterator it = rows.begin(); it != rows.end(); ++it)
    {
        cumulative += it->dynamicInstructions;
        const double percent = totalInstructions == 0 ? 0.0 :
            (static_cast<double>(it->dynamicInstructions) * 100.0 / static_cast<double>(totalInstructions));
        const double selfPerCall = it->calls == 0 ? 0.0 :
            (static_cast<double>(it->dynamicInstructions) / static_cast<double>(it->calls));

        out << right << setw(8) << fixed << setprecision(2) << percent
            << setw(16) << cumulative
            << setw(16) << it->dynamicInstructions
            << setw(12) << it->calls
            << setw(16) << fixed << setprecision(2) << selfPerCall
            << setw(14) << it->staticInstructions
            << setw(12) << it->basicBlockExecutions
            << setw(12) << it->uniqueBasicBlocks
            << "  " << it->name << " [" << it->image << "]"
            << '\n';
    }

    out << "\nStatic instruction count is the number of instructions found in the routine body." << '\n';
    out << "Dynamic instruction count is the number of executed instructions attributed through Pin basic blocks." << '\n';
}

static VOID WriteCsvReport(const vector<FunctionStats> &rows, UINT64 totalInstructions)
{
    ofstream out(KnobCsvOutput.Value().c_str());
    if (!out)
    {
        fprintf(stderr, "perf_profiler: could not open %s\n", KnobCsvOutput.Value().c_str());
        return;
    }

    out << "rank,function_id,function,image,address,is_main_executable,static_instructions,"
        << "unique_basic_blocks,basic_block_executions,calls,dynamic_instructions,"
        << "percent_of_total,self_instructions_per_call\n";

    UINT32 rank = 1;
    for (vector<FunctionStats>::const_iterator it = rows.begin(); it != rows.end(); ++it, ++rank)
    {
        const double percent = totalInstructions == 0 ? 0.0 :
            (static_cast<double>(it->dynamicInstructions) * 100.0 / static_cast<double>(totalInstructions));
        const double selfPerCall = it->calls == 0 ? 0.0 :
            (static_cast<double>(it->dynamicInstructions) / static_cast<double>(it->calls));

        out << rank << ','
            << it->id << ','
            << CsvEscape(it->name) << ','
            << CsvEscape(it->image) << ','
            << HexAddress(it->startAddress) << ','
            << (it->isMainExecutable ? 1 : 0) << ','
            << it->staticInstructions << ','
            << it->uniqueBasicBlocks << ','
            << it->basicBlockExecutions << ','
            << it->calls << ','
            << it->dynamicInstructions << ','
            << fixed << setprecision(4) << percent << ','
            << fixed << setprecision(4) << selfPerCall << '\n';
    }
}

static VOID Fini(INT32 code, VOID *v)
{
    PIN_GetLock(&globalLock, 1);
    const UINT64 totalInstructions = totalDynamicInstructions;
    const UINT64 bblExecutions = totalBasicBlockExecutions;
    const UINT64 traceRows = traceRowsWritten;
    const BOOL wasTraceTruncated = traceTruncated;
    PIN_ReleaseLock(&globalLock);

    if (traceFile.is_open())
    {
        traceFile.close();
    }

    const vector<FunctionStats> rows = ReportRows();
    WriteTextReport(rows, totalInstructions, bblExecutions, traceRows, wasTraceTruncated);
    WriteCsvReport(rows, totalInstructions);
}

static INT32 Usage()
{
    fprintf(stderr, "CS204 performance profiler\n");
    fprintf(stderr, "Counts function entries, basic block executions, and per-function instructions.\n");
    fprintf(stderr, "%s\n", KNOB_BASE::StringKnobSummary().c_str());
    return -1;
}

int main(int argc, char *argv[])
{
    PIN_InitSymbols();

    if (PIN_Init(argc, argv))
    {
        return Usage();
    }

    PIN_InitLock(&globalLock);

    if (KnobEmitTrace.Value())
    {
        traceFile.open(KnobTraceOutput.Value().c_str());
        if (!traceFile)
        {
            fprintf(stderr, "perf_profiler: could not open %s\n", KnobTraceOutput.Value().c_str());
            return 1;
        }
        traceFile << "event,sequence,thread_id,function_id,function,image,address,instructions,total_dynamic_instructions\n";
    }

    IMG_AddInstrumentFunction(ImageLoad, 0);
    TRACE_AddInstrumentFunction(TraceLoad, 0);
    PIN_AddFiniFunction(Fini, 0);

    PIN_StartProgram();
    return 0;
}
