/*
 * syntax.c - Syntax highlighting for fenced code blocks, one line at a time
 *
 * One table-driven lexer covers every language: a language is a set of
 * word lists, a comment style and flags. Diff is a line-oriented mode
 * beside it. A few common languages only (C, C++, Objective-C, Swift, Go,
 * Python, JavaScript, TypeScript, shell, JSON, diff): the binary stays
 * under 128 KB.
 *
 * Compatible with: Mac OS X 10.0+ (C89)
 */

#include "compat.h"
#include "syntax.h"
#include "term.h"

#include <string.h>

/* Colours by role (8-colour terminals) */
#define K_KEYWORD   C_BLUE
#define K_TYPE      C_CYAN
#define K_STRING    C_GREEN
#define K_NUMBER    C_YELLOW
#define K_COMMENT   C_DIM
#define K_PREPROC   C_YELLOW
#define K_CONSTANT  C_MAGENTA
#define K_VARIABLE  C_CYAN

/* Lexer states carried between lines */
#define ST_NORMAL   0
#define ST_BLOCK    1       /* block comment */
#define ST_STR      2       /* string */
#define ST_PRE      3       /* preprocessor line continued with \ */

/* Language flags */
#define F_SQ      0x0001    /* 'single-quoted strings' */
#define F_BQ      0x0002    /* `backquoted strings` (may span lines) */
#define F_TRIPLE  0x0004    /* """triple-quoted""" strings (span lines) */
#define F_CHAR    0x0008    /* 'x' character literals */
#define F_PRE     0x0010    /* # preprocessor lines */
#define F_CCMT    0x0020    /* // line and slash-star block comments */
#define F_VARS    0x0040    /* $var ${var} $(var); # comments start a word */
#define F_CAPS    0x0080    /* CamelCase is a type, ALL_CAPS a constant */
#define F_NEST    0x0100    /* block comments nest */
#define F_HASH    0x0200    /* # line comments */
#define F_MLSTR   0x0400    /* "ordinary strings" may span lines */
#define F_KEYSTR  0x1000    /* "key": strings in the keyword colour */
#define F_DIFF    0x4000    /* unified diff */

/* ------------------------------------------------------------------ */
/* Word lists                                                          */
/* ------------------------------------------------------------------ */

/*
 * The word lists, readable. They are not compiled: scripts/packwords.py
 * packs them into PK below (run it after changing a list). Each list is
 * words grouped by length, as in "\2" "do" "if" "\3" "for".
 */
#if 0
#define W_C_KW \
    "\2" "do" "if" \
    "\3" "for" "int" \
    "\4" "auto" "case" "char" "else" "enum" "goto" "long" "void" \
    "\5" "break" "const" "float" "short" "union" "while" "_Bool" \
    "\6" "double" "extern" "inline" "return" "signed" "sizeof" "static" "struct" \
        "switch" \
    "\7" "default" "typedef" \
    "\10" "continue" "register" "restrict" "unsigned" "volatile" \
    "\16" "_Static_assert"
#define W_C_TY \
    "\4" "FILE" "bool" \
    "\5" "off_t" "pid_t" \
    "\6" "size_t" "int8_t" "time_t" \
    "\7" "ssize_t" "int16_t" "int32_t" "int64_t" "uint8_t" "va_list" "wchar_t" \
    "\10" "intptr_t" "uint16_t" "uint32_t" "uint64_t" \
    "\11" "ptrdiff_t" "uintptr_t"
#define W_C_CN \
    "\3" "EOF" \
    "\4" "NULL" "true" \
    "\5" "false" "stdin" "errno" \
    "\6" "stdout" "stderr"
#define W_CPP_KW \
    "\2" "or" \
    "\3" "and" "asm" "new" "not" "try" "xor" \
    "\4" "bool" "this" \
    "\5" "catch" "class" "final" "throw" "using" \
    "\6" "delete" "export" "friend" "public" "typeid" \
    "\7" "alignas" "alignof" "concept" "mutable" "private" "virtual" \
    "\10" "co_await" "co_yield" "decltype" "explicit" "noexcept" "operator" \
        "override" "requires" "template" "typename" \
    "\11" "co_return" "consteval" "constexpr" "constinit" "namespace" "protected" \
    "\12" "const_cast" \
    "\13" "static_cast" \
    "\14" "dynamic_cast" "thread_local" \
    "\15" "static_assert" \
    "\20" "reinterpret_cast"
#define W_CPP_TY \
    "\3" "std" "map" "set" "cin" \
    "\4" "list" "pair" "cout" "cerr" "endl" \
    "\5" "array" "deque" "tuple" "mutex" \
    "\6" "size_t" "int8_t" "string" "vector" "thread" \
    "\7" "int16_t" "int32_t" "int64_t" "uint8_t" "wchar_t" "variant" "ostream" \
        "istream" \
    "\10" "uint16_t" "uint32_t" "uint64_t" "optional" "weak_ptr" "function" \
    "\12" "shared_ptr" "unique_ptr" \
    "\13" "string_view" \
    "\15" "unordered_map" "unordered_set"
#define W_CPP_CN \
    "\4" "NULL" "true" \
    "\5" "false" \
    "\7" "nullptr"
#define W_OBJC_KW \
    "\2" "id" \
    "\4" "@end" "@try" "self" "weak" "copy" \
    "\5" "super" \
    "\6" "@class" "@catch" "@throw" "atomic" "strong" "retain" "assign" \
    "\7" "@public" "@encode" "@import" \
    "\10" "@private" "@dynamic" "@finally" "readonly" \
    "\11" "@protocol" "@property" "@selector" "@optional" "@required" "nonatomic" \
        "readwrite" \
    "\12" "@interface" "@protected" \
    "\13" "@synthesize" \
    "\14" "instancetype" \
    "\15" "@synchronized" \
    "\17" "@implementation" \
    "\20" "@autoreleasepool"
#define W_OBJC_CN \
    "\2" "NO" \
    "\3" "nil" "Nil" "YES" \
    "\4" "NULL" "true" \
    "\5" "false"
#define W_SWIFT_KW \
    "\2" "do" "if" "in" "as" "is" \
    "\3" "let" "var" "for" "try" "any" \
    "\4" "enum" "func" "init" "open" "case" "else" "self" "Self" "some" "lazy" \
        "weak" \
    "\5" "class" "inout" "break" "defer" "guard" "where" "while" "catch" "super" \
        "throw" "async" "await" "actor" "final" \
    "\6" "deinit" "import" "public" "static" "struct" "repeat" "return" "switch" \
        "throws" \
    "\7" "private" "default" "unowned" \
    "\10" "internal" "operator" "protocol" "rethrows" "continue" "mutating" \
        "override" "required" \
    "\11" "extension" "subscript" "typealias" \
    "\13" "fileprivate" "fallthrough" "convenience" \
    "\16" "associatedtype"
#define W_NIL_CN \
    "\3" "nil" \
    "\4" "true" \
    "\5" "false"
#define W_GO_KW \
    "\2" "go" "if" \
    "\3" "for" "map" "var" \
    "\4" "case" "chan" "else" "func" "goto" "type" \
    "\5" "break" "const" "defer" "range" \
    "\6" "import" "return" "select" "struct" "switch" \
    "\7" "default" "package" \
    "\10" "continue" \
    "\11" "interface" \
    "\13" "fallthrough"
#define W_GO_TY \
    "\3" "int" "any" "cap" "len" "new" \
    "\4" "bool" "byte" "int8" "rune" "uint" "copy" "make" \
    "\5" "error" "int16" "int32" "int64" "uint8" "close" "panic" "print" \
    "\6" "string" "uint16" "uint32" "uint64" "append" "delete" \
    "\7" "float32" "float64" "uintptr" "println" "recover" \
    "\11" "complex64" \
    "\12" "complex128"
#define W_GO_CN \
    "\3" "nil" \
    "\4" "true" "iota" \
    "\5" "false"
#define W_JS_KW \
    "\2" "do" "if" "in" "of" \
    "\3" "for" "get" "let" "new" "set" "try" "var" \
    "\4" "case" "else" "from" "this" "void" "with" \
    "\5" "async" "await" "break" "catch" "class" "const" "super" "throw" "while" \
        "yield" \
    "\6" "delete" "export" "import" "return" "static" "switch" "typeof" \
    "\7" "default" "extends" "finally" \
    "\10" "continue" "debugger" "function" \
    "\12" "instanceof"
#define W_JS_CN \
    "\3" "NaN" \
    "\4" "true" "null" \
    "\5" "false" \
    "\10" "Infinity" \
    "\11" "undefined"
#define W_TS_KW \
    "\2" "as" "is" \
    "\4" "enum" "type" \
    "\5" "infer" "keyof" "never" \
    "\6" "module" "public" "unique" \
    "\7" "asserts" "declare" "private" \
    "\10" "abstract" "override" "readonly" \
    "\11" "interface" "namespace" "protected" "satisfies" \
    "\12" "implements"
#define W_TS_TY \
    "\3" "any" \
    "\6" "number" "string" "symbol" "object" "bigint" \
    "\7" "boolean" "unknown"
#define W_PY_KW \
    "\2" "as" "if" "in" "is" "or" \
    "\3" "and" "def" "del" "for" "not" "try" \
    "\4" "elif" "else" "from" "case" "pass" "with" \
    "\5" "async" "await" "break" "class" "match" "raise" "while" "yield" \
    "\6" "assert" "except" "global" "import" "lambda" "return" \
    "\7" "finally" \
    "\10" "continue" "nonlocal"
#define W_PY_TY \
    "\2" "id" \
    "\3" "abs" "all" "any" "chr" "dir" "int" "len" "map" "max" "min" "ord" "set" \
        "str" "sum" "zip" "cls" \
    "\4" "bool" "dict" "hash" "iter" "list" "next" "open" "repr" "type" "vars" \
        "self" \
    "\5" "bytes" "float" "input" "print" "range" "round" "slice" "super" "tuple" \
    "\6" "filter" "format" "object" "sorted" \
    "\7" "getattr" "hasattr" "setattr" \
    "\10" "callable" "reversed" "property" \
    "\11" "enumerate" \
    "\12" "isinstance" "issubclass" \
    "\13" "classmethod" \
    "\14" "staticmethod"
#define W_PY_CN \
    "\4" "True" "None" \
    "\5" "False" \
    "\10" "Ellipsis" "__name__" "__file__" \
    "\16" "NotImplemented"
#define W_SH_KW \
    "\2" "if" "fi" "do" "in" \
    "\3" "for" "set" \
    "\4" "then" "else" "elif" "case" "esac" "done" "time" "exit" "trap" "eval" \
        "exec" \
    "\5" "while" "until" "break" "local" "unset" "shift" "alias" \
    "\6" "select" "return" "export" "source" \
    "\7" "declare" "typeset" \
    "\10" "function" "continue" "readonly"
#define W_SH_TY \
    "\2" "cd" "ls" "rm" "cp" "mv" "tr" "wc" \
    "\3" "pwd" "cat" "sed" "awk" "git" "ssh" "tar" "cut" \
    "\4" "echo" "read" "test" "kill" "wait" "grep" "find" "sudo" "make" "curl" \
        "sort" "head" "tail" \
    "\5" "mkdir" "chmod" "chown" "xargs" \
    "\6" "printf"
#define W_TF_CN \
    "\4" "true" \
    "\5" "false"
#define W_TFN_CN \
    "\4" "true" "null" \
    "\5" "false"
#define N_0 \
    "\1" "c" "h"
#define N_1 \
    "\2" "cc" "hh" "cu" \
    "\3" "cpp" "c++" "cxx" "hpp" "hxx" \
    "\4" "cuda"
#define N_2 \
    "\1" "m" \
    "\2" "mm" \
    "\4" "objc" \
    "\5" "obj-c" \
    "\6" "objc++" \
    "\12" "objectivec" \
    "\13" "objective-c"
#define N_3 \
    "\5" "swift"
#define N_4 \
    "\2" "go" \
    "\6" "golang"
#define N_5 \
    "\2" "js" \
    "\3" "jsx" "mjs" "cjs" \
    "\4" "node" \
    "\12" "javascript"
#define N_6 \
    "\2" "ts" \
    "\3" "tsx" "mts" "cts" \
    "\12" "typescript"
#define N_7 \
    "\2" "py" \
    "\3" "py3" "pyi" \
    "\6" "python" \
    "\7" "python3"
#define N_8 \
    "\2" "sh" \
    "\3" "zsh" "ksh" "csh" \
    "\4" "bash" "tcsh" \
    "\5" "shell" \
    "\7" "console" "command" \
    "\10" "terminal" \
    "\14" "shellsession"
#define N_9 \
    "\4" "json" \
    "\5" "jsonc" "json5" "jsonl" \
    "\6" "ndjson"
#define N_10 \
    "\4" "diff" \
    "\5" "patch" "udiff"
#endif

/*
 * Packed: 5-bit symbols, low bits first. 1-26 a-z, 27 '_', 30 '@', 28 and
 * 29 escape the next symbol to A-Z and 0-9, 31 to '+' (1) or '-' (2); 0
 * ends a word, and an empty word the list. A list is named by the index
 * of its first symbol, so the language table holds no pointers.
 */
/* Generated from the lists above (5-bit symbols; see in_list). */
#define P_C_KW 1
#define P_C_TY 239
#define P_C_CN 413
#define P_CPP_KW 467
#define P_CPP_TY 848
#define P_CPP_CN 1143
#define P_OBJC_KW 1172
#define P_OBJC_CN 1480
#define P_SWIFT_KW 1522
#define P_NIL_CN 1938
#define P_GO_KW 1954
#define P_GO_TY 2109
#define P_GO_CN 2339
#define P_JS_KW 2360
#define P_JS_CN 2602
#define P_TS_KW 2645
#define P_TS_TY 2803
#define P_PY_KW 2859
#define P_PY_TY 3045
#define P_PY_CN 3358
#define P_SH_KW 3423
#define P_SH_TY 3612
#define P_TF_CN 3762
#define P_TFN_CN 3774
#define P_N_0 3791
#define P_N_1 3796
#define P_N_2 3833
#define P_N_3 3884
#define P_N_4 3891
#define P_N_5 3902
#define P_N_6 3934
#define P_N_7 3961
#define P_N_8 3990
#define P_N_9 4060
#define P_N_10 4092
static const unsigned char PK[] = {
    128,60,144,12,48,79,130,228,40,8,149,62,48,194,44,96,160,32,65,97,179,128,226,106,3,
    231,209,7,216,115,7,216,151,8,16,178,132,5,198,115,147,2,195,94,160,96,162,39,41,
    168,46,61,7,46,74,172,128,205,197,123,12,144,87,5,43,160,96,90,164,3,201,177,228,10,
    144,133,86,233,192,76,199,21,2,102,210,229,25,48,105,160,105,128,73,101,29,20,204,
    155,232,64,128,20,19,42,163,128,102,88,72,49,96,60,71,147,171,5,200,114,210,164,69,
    2,89,38,149,105,80,80,221,76,199,21,2,236,99,129,38,86,192,230,147,6,154,198,14,115,
    22,73,1,224,134,39,206,120,1,226,61,6,158,49,155,2,152,200,166,96,38,93,54,5,201,
    209,158,54,5,52,181,178,41,152,51,233,178,41,72,142,118,209,207,166,32,57,218,73,31,
    155,130,228,104,63,189,108,10,106,114,180,167,77,129,13,155,165,73,193,29,40,200,77,
    65,114,20,82,185,41,168,201,209,46,250,217,20,212,228,104,39,125,108,10,106,114,180,
    159,94,54,5,144,74,146,140,217,20,212,228,40,164,114,83,0,120,225,143,27,192,29,175,
    156,113,6,168,172,5,152,192,102,1,147,146,228,64,145,210,61,48,41,121,149,130,73,73,
    145,18,128,39,65,112,4,132,217,128,43,23,184,71,1,149,25,224,39,129,120,143,1,138,
    210,4,35,208,129,192,96,97,78,96,146,11,12,80,36,223,5,117,38,119,0,41,172,208,2,10,
    134,79,82,96,100,42,142,0,88,5,75,3,208,12,75,34,32,176,116,92,152,32,176,116,220,
    51,96,60,55,10,164,160,85,26,4,43,0,202,100,3,45,192,38,73,107,96,96,188,29,110,72,
    20,140,183,115,42,140,0,82,6,163,25,22,80,48,100,105,36,10,220,43,120,20,72,193,131,
    69,6,250,36,120,182,72,153,72,1,178,196,154,100,153,128,150,6,89,160,5,208,12,139,
    11,173,128,241,182,44,180,74,7,198,115,147,22,27,24,24,207,77,90,48,148,96,60,55,
    105,114,137,2,23,90,153,48,140,2,160,124,180,12,90,8,24,207,77,186,71,152,20,76,26,
    104,26,123,132,73,1,201,46,180,52,246,8,147,2,138,100,9,100,179,55,2,3,147,6,154,
    198,14,115,22,73,129,44,201,209,34,161,44,116,143,48,41,0,147,18,208,2,4,179,80,48,
    146,3,44,77,10,96,72,18,140,87,41,24,69,74,80,28,97,32,72,25,50,32,37,214,2,104,133,
    172,128,86,105,193,96,38,93,54,5,201,209,158,54,5,147,202,228,14,176,101,208,39,1,
    69,178,4,2,146,163,93,244,179,41,72,142,118,210,199,166,32,57,218,79,47,155,130,154,
    28,237,105,83,112,7,10,114,83,96,131,76,193,81,240,38,149,37,52,144,38,149,37,52,80,
    147,163,93,244,179,41,168,201,209,78,250,216,20,212,228,104,63,189,108,10,30,164,
    233,185,192,192,45,97,109,72,37,48,213,13,154,158,3,19,5,89,200,134,84,130,234,82,
    172,101,67,42,193,164,50,185,179,109,42,23,84,247,36,41,178,144,221,2,4,213,61,73,
    138,44,100,207,66,1,224,142,87,206,56,3,84,214,2,76,96,179,0,87,25,131,84,2,144,8,
    240,197,17,224,169,204,96,22,102,192,45,97,129,241,96,6,179,194,34,129,31,44,204,9,
    252,8,116,32,224,41,146,239,130,64,95,75,3,76,42,159,59,64,22,26,146,3,97,206,116,
    28,240,176,10,150,6,240,197,141,71,10,240,169,193,39,41,240,80,38,27,104,1,158,100,
    23,90,26,192,155,228,2,99,25,200,18,200,115,44,3,15,229,163,111,60,6,60,148,15,22,
    73,51,240,179,176,50,232,147,192,63,72,211,115,129,1,47,75,172,73,22,2,220,115,129,
    190,150,6,144,37,144,43,19,45,192,39,71,139,52,97,20,224,161,124,180,12,90,8,240,51,
    59,138,202,76,186,128,228,38,13,110,20,154,97,1,126,102,55,144,124,46,233,66,128,79,
    13,178,210,138,163,129,166,231,128,15,149,62,89,88,9,179,192,247,24,0,220,241,7,92,
    98,128,187,196,0,207,188,240,9,184,227,149,51,206,0,149,181,0,19,216,44,0,144,7,146,
    1,201,129,48,65,154,128,21,10,108,144,192,60,9,168,204,32,184,12,138,171,13,152,234,
    6,72,46,81,240,96,113,96,132,89,64,97,179,128,89,152,1,124,22,102,192,124,173,0,22,
    116,6,183,132,5,6,11,115,130,228,94,165,64,200,18,22,32,197,20,9,78,13,146,128,139,
    138,44,224,162,196,10,24,129,14,4,102,133,69,2,138,228,187,32,204,236,6,8,55,36,10,
    194,160,79,2,147,92,96,128,148,228,18,5,169,193,39,41,128,85,176,52,192,164,129,166,
    1,38,149,117,80,32,11,44,129,2,89,104,149,14,204,155,232,64,128,34,249,238,4,80,38,
    27,104,1,164,152,80,25,5,213,189,235,10,1,201,209,34,93,96,224,193,34,3,125,18,64,
    249,232,27,143,1,89,40,146,239,78,48,158,163,201,213,2,90,165,129,38,119,192,179,69,
    202,68,10,144,37,214,36,11,1,5,211,226,102,122,14,204,42,230,144,9,82,64,51,44,129,
    165,48,129,73,172,64,153,108,160,5,152,192,24,69,242,213,131,192,120,206,22,151,138,
    27,5,132,57,223,72,129,22,66,51,44,0,184,196,0,149,181,0,19,216,44,0,156,7,146,1,
    230,73,208,2,4,54,72,48,194,44,96,160,224,64,97,179,0,83,221,0,231,209,7,104,134,5,
    8,89,194,2,227,185,73,1,41,166,72,32,131,59,5,164,6,159,164,64,22,90,165,3,179,176,
    50,40,152,84,214,65,193,188,137,14,4,72,49,161,50,10,96,24,43,156,2,198,115,52,185,
    90,64,114,180,72,19,70,1,38,48,70,145,124,245,32,0,146,163,32,184,12,70,128,128,21,
    7,92,185,64,188,199,128,200,180,128,228,104,79,64,86,87,64,77,142,130,241,96,6,45,
    172,2,138,148,79,130,228,104,23,253,128,228,104,39,125,128,228,104,63,189,128,154,
    28,237,9,12,246,102,1,48,184,52,0,148,201,81,48,169,76,238,128,154,28,237,162,31,80,
    147,163,157,244,1,106,114,180,159,94,64,128,176,56,2,72,97,133,22,96,216,11,180,147,
    62,128,97,47,208,126,122,1,53,57,10,169,4,80,38,71,153,3,178,140,103,139,4,227,53,
    200,10,238,167,23,48,94,131,172,224,46,250,232,9,0,151,24,160,178,22,144,30,13,192,
    4,54,11,0,228,129,100,64,114,224,25,96,158,4,167,80,192,10,5,174,92,48,11,5,84,102,
    96,131,4,35,204,2,10,155,5,24,249,26,160,40,77,96,95,34,224,38,138,64,152,217,13,16,
    110,72,20,8,89,194,2,35,208,129,192,96,97,78,48,158,155,20,204,10,139,4,20,201,119,
    193,69,137,21,144,83,97,4,144,194,10,45,160,96,248,36,5,169,193,39,41,144,133,86,
    233,192,164,129,166,1,230,77,116,32,64,51,44,207,0,82,76,168,140,130,130,105,113,
    100,2,147,92,96,44,131,241,28,77,174,22,64,138,168,231,20,9,76,117,131,166,231,64,
    114,147,6,55,202,51,0,112,23,184,3,84,214,2,92,101,12,152,192,102,1,60,57,147,92,
    162,25,84,71,138,73,174,16,0,194,4,105,130,226,106,3,52,195,2,146,51,69,130,85,242,
    51,192,21,91,36,104,143,84,86,0,172,130,165,1,170,75,177,22,16,230,44,146,78,64,202,
    96,65,22,0,101,178,129,22,16,196,164,50,12,10,158,45,82,38,82,128,44,129,60,199,50,
    72,142,22,105,194,40,192,133,86,38,12,163,0,40,31,45,131,22,2,102,160,105,154,84,38,
    72,13,178,210,138,163,19,128,224,50,112,181,137,34,193,164,50,185,3,102,110,226,49,
    240,132,42,131,2,145,78,114,20,136,247,88,9,14,84,183,220,187,14,128,48,65,50,32,57,
    144,38,120,18,4,71,0,41,6,144,194,128,121,18,184,71,1,149,25,20,150,12,40,108,22,96,
    228,107,96,132,89,0,12,115,130,155,40,2,97,102,55,64,184,33,81,32,100,9,11,12,22,
    230,4,45,208,129,128,12,105,22,112,81,98,5,228,84,24,1,97,206,34,41,40,120,20,72,
    193,97,79,4,6,82,131,79,82,192,66,19,36,0,89,104,149,14,152,228,2,99,25,140,231,104,
    114,181,0,247,28,123,35,48,0,18,1,65,76,16,24,3,193,101,48,144,4,36,73,144,28,5,172,
    56,208,2,4,45,96,208,146,3,79,18,48,11,5,147,74,48,107,3,58,65,48,216,4,226,61,6,72,
    26,20,160,48,17,72,180,72,192,210,164,192,21,76,193,131,197,1,89,160,4,52,195,2,108,
    144,19,204,194,12,16,153,150,9,12,123,129,130,228,96,165,0,202,228,40,144,193,157,2,
    228,171,142,128,201,210,40,96,86,88,36,160,21,178,2,76,98,180,72,96,158,108,129,130,
    39,84,25,20,204,39,105,33,224,20,26,40,149,0,133,25,40,149,96,22,26,40,149,96,4,198,
    130,96,5,200,98,139,156,133,0,40,31,44,146,102,80,92,109,69,6,90,64,154,201,77,26,
    220,40,32,205,89,197,96,97,78,48,88,152,179,21,138,30,1,147,6,154,70,43,20,61,2,0,
    167,178,22,192,221,115,5,112,19,216,44,128,23,198,18,156,105,130,189,93,104,101,111,
    176,183,73,172,236,13,184,123,148,167,6,89,105,197,209,66,0,72,6,152,4,200,3,201,1,
    243,36,152,133,2,138,138,3,133,205,2,10,75,6,140,48,11,40,51,12,64,158,43,128,166,
    86,64,193,137,2,42,3,4,197,6,6,10,46,3,92,148,88,1,213,209,196,128,144,37,44,192,
    222,8,12,84,55,11,5,19,37,67,65,96,41,76,48,11,43,131,2,89,104,149,14,20,12,159,164,
    96,190,42,71,1,164,12,22,100,1,52,195,50,11,5,166,186,65,211,115,96,60,71,147,171,5,
    200,18,200,115,44,3,48,8,96,19,200,6,6,4,205,2,42,193,29,0,94,2,70,160,96,22,2,194,
    93,224,36,10,230,68,128,6,9,70,165,160,12,244,128,44,129,0,90,38,5,43,49,6,110,72,
    20,28,89,32,48,201,17,48,43,121,160,133,85,192,168,146,129,249,36,5,168,4,2,104,72,
    12,180,69,146,4,3,181,71,192,64,239,58,128,131,60,19,64,153,28,53,0,80,89,11,48,129,
    205,2,0,149,181,0,87,25,3,38,176,89,0,24,0,1,48,6,64,8,140,10,6,132,96,252,240,3,24,
    24,3,4,33,64,24,131,81,73,0,160,129,214,192,19,106,128,39,212,23,3,60,161,198,15,63,
    128,39,84,25,52,217,50,192,19,170,12,154,108,249,98,0,48,111,50,20,128,243,192,121,
    44,184,3,128,154,64,77,12,154,154,96,168,9,220,35,5,168,96,195,28,50,65,10,0,157,
    128,78,12,26,157,96,208,9,104,134,101,14,153,32,5,0,102,0,115,39,0,230,4,96,166,232,
    57,0,51,69,207,117,2,192,68,64,79,4,214,68,96,76,4,68,152,8,208,49,17,152,168,48,6,
    198,115,243,177,2,198,107,45,56,2,104,145,45,185,192,192,68,133,177,89,230,76,207,1,
    160,230,115,64,205,231,6,80,243,185,110,128,154,207,49,224,136,154,207,1,64,146,49,
    0,6,58,16,168,36,25,3,0,0
};

/* ------------------------------------------------------------------ */
/* Languages                                                           */
/* ------------------------------------------------------------------ */

typedef struct {
    unsigned short names;   /* fence names and file extensions */
    unsigned short kw;      /* keywords */
    unsigned short kw2;     /* more keywords (a shared base list plus these) */
    unsigned short ty;      /* types and builtins */
    unsigned short cn;      /* constants */
    unsigned short flags;
} lang_t;

#define NLANGS ((int)(sizeof(LANGS) / sizeof(LANGS[0])))

static const lang_t LANGS[] = {
    { P_N_0, P_C_KW, 0, P_C_TY, P_C_CN, F_CCMT | F_SQ | F_CHAR | F_PRE },
    { P_N_1, P_C_KW, P_CPP_KW, P_CPP_TY, P_CPP_CN, F_CCMT | F_CHAR | F_PRE | F_CAPS },
    { P_N_2, P_C_KW, P_OBJC_KW, P_C_TY, P_OBJC_CN, F_CCMT | F_CHAR | F_PRE | F_CAPS },
    { P_N_3, P_SWIFT_KW, 0, 0, P_NIL_CN, F_CCMT | F_CAPS | F_TRIPLE | F_NEST },
    { P_N_4, P_GO_KW, 0, P_GO_TY, P_GO_CN, F_CCMT | F_CHAR | F_BQ },
    { P_N_5, P_JS_KW, 0, 0, P_JS_CN, F_CCMT | F_SQ | F_BQ | F_CAPS },
    { P_N_6, P_JS_KW, P_TS_KW, P_TS_TY, P_JS_CN, F_CCMT | F_SQ | F_BQ | F_CAPS },
    { P_N_7, P_PY_KW, 0, P_PY_TY, P_PY_CN, F_HASH | F_SQ | F_TRIPLE | F_CAPS },
    { P_N_8, P_SH_KW, 0, P_SH_TY, P_TF_CN, F_HASH | F_SQ | F_BQ | F_VARS | F_MLSTR },
    { P_N_9, 0, 0, 0, P_TFN_CN, F_CCMT | F_KEYSTR },
    { P_N_10, 0, 0, 0, 0, F_DIFF }
};

/* ------------------------------------------------------------------ */
/* Helpers                                                             */
/* ------------------------------------------------------------------ */

#define NOT_FOUND ((size_t)-1)

#define IS_DIGIT(c) ((c) >= '0' && (c) <= '9')
#define IS_ALPHA(c) (((c) >= 'a' && (c) <= 'z') || ((c) >= 'A' && (c) <= 'Z'))
#define IS_UPPER(c) ((c) >= 'A' && (c) <= 'Z')
#define IS_LOWER(c) ((c) >= 'a' && (c) <= 'z')
#define IS_SPACE(c) ((c) == ' ' || (c) == '\t')

static int ident_start(char c)
{
    return IS_ALPHA(c) || c == '_' || (unsigned char)c >= 0x80;
}

static int ident_char(char c)
{
    return ident_start(c) || IS_DIGIT(c);
}

/* Index after the identifier characters from t[i]. */
static size_t ident_end(const char *t, size_t n, size_t i)
{
    while (i < n && ident_char(t[i])) i++;
    return i;
}

/* Symbol k of PK */
static unsigned sym(unsigned k)
{
    unsigned b = k * 5;

    return ((PK[b >> 3] | PK[(b >> 3) + 1] << 8) >> (b & 7)) & 31;
}

/* Is word[0..len) in the list starting at symbol k of PK? */
static int in_list(unsigned k, const char *word, size_t len)
{
    char w[32];
    size_t n;
    unsigned c;

    for (;;) {
        n = 0;
        while ((c = sym(k++)) != 0) {
            if (c == 28) c = sym(k++) + 'A' - 1;
            else if (c == 29) c = sym(k++) + '0' - 1;
            else if (c == 31) c = sym(k++) == 1 ? '+' : '-';
            else c = c == 27 ? '_' : c == 30 ? '@' : c + 'a' - 1;
            if (n < sizeof(w)) w[n++] = (char)c;
        }
        if (n == 0) return 0;
        if (n == len && memcmp(w, word, len) == 0) return 1;
    }
}

/* 1 if t[i..n) starts with s */
static int starts(const char *t, size_t n, size_t i, const char *s)
{
    size_t k = strlen(s);

    return n - i >= k && memcmp(t + i, s, k) == 0;
}

/* Append t[a..b) in colour (NULL: plain). */
static void put(strbuf_t *o, const char *color, const char *t, size_t a, size_t b)
{
    if (b <= a) return;
    if (color != NULL) strbuf_appends(o, color);
    strbuf_append(o, t + a, b - a);
    if (color != NULL) strbuf_appends(o, C_RESET);
}

/* Index after the quote that closes a string, or NOT_FOUND at the line end. */
static size_t scan_str(const char *t, size_t n, size_t i, char q, int triple, int esc)
{
    while (i < n) {
        if (t[i] == '\\' && esc) {
            i += 2;
            continue;
        }
        if (t[i] == q) {
            if (!triple) return i + 1;
            if (i + 2 < n && t[i + 1] == q && t[i + 2] == q) return i + 3;
        }
        i++;
    }
    return NOT_FOUND;
}

/* Backslashes escape in strings, except `raw` and shell 'single' quotes. */
static int str_escapes(unsigned f, char q)
{
    return q != '`' && !(q == '\'' && (f & F_VARS));
}

/* Whether a string still open at the end of this line goes on. */
static void str_carry(syntax_state_t *s, unsigned f, const char *t, size_t n)
{
    if (!(s->triple || s->quote == '`' || (f & F_MLSTR)
          || (n > 0 && t[n - 1] == '\\'))) {
        s->state = ST_NORMAL;
    }
}

/* Index after a block comment's close (nesting from s->depth), or n. */
static size_t scan_block(syntax_state_t *s, unsigned f, const char *t, size_t n, size_t i)
{
    for (; i + 1 < n; i++) {
        if (t[i] == '*' && t[i + 1] == '/') {
            i++;
            if (--s->depth <= 0) {
                s->depth = 0;
                return i + 1;
            }
        } else if ((f & F_NEST) && t[i] == '/' && t[i + 1] == '*') {
            i++;
            s->depth++;
        }
    }
    return n;
}

/* 'x' or '\n' at t[i]: index after it, else NOT_FOUND (a Rust lifetime, ...). */
static size_t scan_char(const char *t, size_t n, size_t i)
{
    size_t j = i + 1;

    if (j < n && t[j] == '\\') {
        for (j += 2; j < n && j < i + 12 && t[j] != '\''; j++) {
        }
    } else if (j < n && t[j] != '\'') {
        j++;
        while (j < n && ((unsigned char)t[j] & 0xC0) == 0x80) j++;
    } else {
        return NOT_FOUND;
    }
    return j < n && t[j] == '\'' ? j + 1 : NOT_FOUND;
}

/* $var ${var} $(var) $1 $@ at t[i]: index after it, or i if none. */
static size_t scan_var(const char *t, size_t n, size_t i)
{
    char d;
    char close;
    int level = 1;
    size_t j;

    if (i + 1 >= n) return i;
    d = t[i + 1];
    if (d == '{' || d == '(') {
        close = d == '{' ? '}' : ')';
        for (j = i + 2; j < n && level > 0; j++) {
            if (t[j] == d) level++;
            else if (t[j] == close) level--;
        }
        return j;
    }
    if (ident_start(d)) return ident_end(t, n, i + 1);
    if (d != '\0' && strchr("@#?*!$0123456789-", d) != NULL) return i + 2;
    return i;
}

/* A number at t[i]: index after it. */
static size_t scan_number(const char *t, size_t n, size_t i)
{
    int hex = t[i] == '0' && i + 1 < n && (t[i + 1] == 'x' || t[i + 1] == 'X');
    size_t j = i + 1;

    while (j < n) {
        if (ident_char(t[j]) && (unsigned char)t[j] < 0x80) {
            j++;
        } else if (t[j] == '.' && j + 1 < n && IS_DIGIT(t[j + 1])) {
            j++;
        } else if ((t[j] == '+' || t[j] == '-') && !hex
                   && (t[j - 1] == 'e' || t[j - 1] == 'E')) {
            j++;
        } else {
            break;
        }
    }
    return j;
}

/* The colour of the identifier t[0..len), or NULL. */
static const char *word_color(const lang_t *L, const char *t, size_t len)
{
    size_t k;
    int has_lower = 0;
    int has_alpha = 0;

    if (in_list(L->kw, t, len) || in_list(L->kw2, t, len)) return K_KEYWORD;
    if (in_list(L->ty, t, len)) return K_TYPE;
    if (in_list(L->cn, t, len)) return K_CONSTANT;
    if ((L->flags & F_CAPS) && IS_UPPER(t[0])) {
        for (k = 0; k < len; k++) {
            if (IS_LOWER(t[k])) has_lower = 1;
            if (IS_ALPHA(t[k])) has_alpha = 1;
        }
        if (has_lower) return K_TYPE;
        if (has_alpha && len >= 2) return K_CONSTANT;
    }
    return NULL;
}

/*
 * A string opening at t[i]: *end gets the index after it (n if it stays
 * open); returns its colour.
 */
static const char *lex_string(syntax_state_t *s, unsigned f, const char *t, size_t n,
                              size_t i, size_t *end)
{
    char q = t[i];
    int triple = (f & F_TRIPLE) && q != '`' && i + 2 < n && t[i + 1] == q && t[i + 2] == q;
    size_t j = scan_str(t, n, i + (triple ? 3 : 1), q, triple, str_escapes(f, q));
    size_t k;

    *end = j;
    if (j == NOT_FOUND) {
        s->state = ST_STR;
        s->quote = q;
        s->triple = (char)triple;
        if (!triple) str_carry(s, f, t, n);
        *end = n;
    } else if ((f & F_KEYSTR) && !triple) {
        for (k = j; k < n && IS_SPACE(t[k]); k++) {
        }
        if (k < n && t[k] == ':') return K_KEYWORD;
    }
    return K_STRING;
}

/* ------------------------------------------------------------------ */
/* The lexer                                                           */
/* ------------------------------------------------------------------ */

static void code_line(syntax_state_t *s, const lang_t *L, const char *t, size_t n,
                      strbuf_t *o)
{
    unsigned f = L->flags;
    size_t i = 0;
    size_t j;
    const char *col;
    char c;
    char c1;

    /* What the last line left open */
    if (s->state == ST_BLOCK) {
        i = scan_block(s, f, t, n, 0);
        put(o, K_COMMENT, t, 0, i);
        if (s->depth == 0) s->state = ST_NORMAL;
    } else if (s->state == ST_STR) {
        i = scan_str(t, n, 0, s->quote, s->triple, str_escapes(f, s->quote));
        if (i == NOT_FOUND) {
            i = n;
            str_carry(s, f, t, n);
        } else {
            s->state = ST_NORMAL;
        }
        put(o, K_STRING, t, 0, i);
    } else if (s->state == ST_PRE) {
        put(o, K_PREPROC, t, 0, n);
        if (!(n > 0 && t[n - 1] == '\\')) s->state = ST_NORMAL;
        return;
    }

    while (i < n) {
        c = t[i];
        c1 = i + 1 < n ? t[i + 1] : '\0';
        col = NULL;
        j = i + 1;
        if ((f & F_CCMT) && c == '/' && c1 == '*') {
            s->depth = 1;
            j = scan_block(s, f, t, n, i + 2);
            col = K_COMMENT;
            if (s->depth > 0) s->state = ST_BLOCK;
        } else if (((f & F_CCMT) && c == '/' && c1 == '/')
                   || ((f & F_HASH) && c == '#'
                       && (!(f & F_VARS) || i == 0 || IS_SPACE(t[i - 1])
                           || t[i - 1] == ';' || t[i - 1] == '('))) {
            j = n;
            col = K_COMMENT;
        } else if ((f & F_PRE) && c == '#' && strspn(t, " \t") >= i) {
            j = n;
            col = K_PREPROC;
            if (t[n - 1] == '\\') s->state = ST_PRE;
        } else if (c == '\'' && (f & F_CHAR) && (j = scan_char(t, n, i)) != NOT_FOUND) {
            col = K_STRING;
        } else if (c == '"' || (c == '\'' && (f & F_SQ) && !(f & F_CHAR))
                   || (c == '`' && (f & F_BQ))) {
            col = lex_string(s, f, t, n, i, &j);
        } else if (c == '$' && (f & F_VARS) && (j = scan_var(t, n, i)) > i) {
            col = K_VARIABLE;
        } else if (c == '@' && ident_start(c1)) {
            j = ident_end(t, n, i + 1);
            col = in_list(L->kw2, t + i, j - i) ? K_KEYWORD : K_PREPROC;
        } else if (IS_DIGIT(c) && !(i > 0 && ident_char(t[i - 1]))) {
            j = scan_number(t, n, i);
            col = K_NUMBER;
        } else if (ident_start(c)) {
            j = ident_end(t, n, i + 1);
            col = word_color(L, t + i, j - i);
        } else {
            j = i + 1;
        }
        put(o, col, t, i, j);
        i = j;
    }
}

/* ------------------------------------------------------------------ */
/* Public                                                              */
/* ------------------------------------------------------------------ */

/* The language named name[0..len), or -1. */
static int find_lang(const char *name, size_t len)
{
    int l;

    for (l = 0; l < NLANGS; l++) {
        if (in_list(LANGS[l].names, name, len)) return l;
    }
    return -1;
}

int syntax_begin(syntax_state_t *s, const char *info)
{
    char name[32];
    size_t i = 0;
    size_t n = 0;
    const char *dot;
    char c;

    memset(s, 0, sizeof(*s));
    s->lang = -1;
    if (info == NULL) return 0;
    i = strspn(info, " \t{.");
    while (n < sizeof(name) - 1 && (c = info[i]) != '\0'
           && (IS_ALPHA(c) || IS_DIGIT(c) || strchr("-+#_.", c) != NULL)) {
        name[n++] = (char)(IS_UPPER(c) ? c - 'A' + 'a' : c);
        i++;
    }
    name[n] = '\0';
    if (n == 0) return 0;
    s->lang = find_lang(name, n);
    if (s->lang < 0) {
        /* A file name: "main.c", "Dockerfile.dev" */
        dot = strrchr(name, '.');
        if (dot != NULL && dot[1] != '\0') {
            s->lang = find_lang(dot + 1, strlen(dot + 1));
        }
        if (s->lang < 0 && dot != NULL) {
            s->lang = find_lang(name, (size_t)(dot - name));
        }
    }
    return s->lang >= 0;
}

void syntax_line(syntax_state_t *s, const char *t, size_t n, strbuf_t *out)
{
    const lang_t *L = LANGS + (s->lang < 0 ? 0 : s->lang);
    const char *color = NULL;

    if (s->lang < 0) {
        strbuf_append(out, t, n);
    } else if (!(L->flags & F_DIFF)) {
        code_line(s, L, t, n, out);
    } else {
        if (starts(t, n, 0, "+++") || starts(t, n, 0, "---")
            || starts(t, n, 0, "diff ") || starts(t, n, 0, "index ")) {
            color = C_BOLD;
        } else if (n > 0 && t[0] == '+') {
            color = C_GREEN;
        } else if (n > 0 && t[0] == '-') {
            color = C_RED;
        } else if (starts(t, n, 0, "@@")) {
            color = C_CYAN;
        }
        put(out, color, t, 0, n);
    }
}
