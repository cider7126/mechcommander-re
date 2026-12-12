#pragma once
// abl: the script language the missions and the AI are written in, its compiler half (the original's L:\mcx\abl\
// Ablscan, Abldecl, Ablsymt, Ablrtn, Ablexpr, Ablstmt, Ablenv, Ablerr, Ablexec's crunch functions and Ablstd).
// docs/abl.md. MC1-49.
//
// Memory (FIX (A), docs/abl.md "Memory"): everything the compiler makes lives in its three heaps (AblSymTableHeap,
// AblStackHeap, AblCodeHeap) or, for a module, in systemHeap, linked by 32-bit addresses as in the original, so the
// heaps match the original's byte for byte. An address is turned into memory with ablAt. The one static object a
// heap ever points to, DummyType, keeps its original address.
#include <cstdint>

class File;
class UserHeap;
struct Debugger;

using AblAddr = uint32_t;

// The tokens (the exe's TokenStrings, 0x0078c180). Some have no reserved word: "orders", "of", "endvar", "elsif"
enum TokenCodeType : int32_t {
  TKN_NONE, TKN_IDENTIFIER, TKN_NUMBER, TKN_TYPE, TKN_STRING, TKN_STAR, TKN_LPAREN, TKN_RPAREN, TKN_MINUS,
  TKN_PLUS, TKN_EQUAL, TKN_LBRACKET, TKN_RBRACKET, TKN_COLON, TKN_SEMICOLON, TKN_LT, TKN_GT, TKN_COMMA,
  TKN_PERIOD, TKN_FSLASH, TKN_EQUALEQUAL, TKN_LE, TKN_GE, TKN_NE, TKN_EOF, TKN_ERROR, TKN_CODE, TKN_ORDERS,
  TKN_AND, TKN_SWITCH, TKN_CASE, TKN_CONST, TKN_DIV, TKN_DO, TKN_OF, TKN_ELSE, TKN_END_IF, TKN_END_WHILE,
  TKN_END_FOR, TKN_END_FUNCTION, TKN_END_MODULE, TKN_END_LIBRARY, TKN_END_VAR, TKN_END_CODE, TKN_END_CASE,
  TKN_END_SWITCH, TKN_FOR, TKN_FUNCTION, TKN_IF, TKN_MOD, TKN_NOT, TKN_OR, TKN_REPEAT, TKN_THEN, TKN_TO,
  TKN_UNTIL, TKN_VAR, TKN_REF, TKN_WHILE, TKN_ELSIF, TKN_RETURN, TKN_MODULE, TKN_LIBRARY, TKN_ETERNAL,
  TKN_STATIC, TKN_POUND, TKN_UNEXPECTED_TOKEN, TKN_STATEMENT_MARKER, TKN_ADDRESS_MARKER, NUM_TOKENS
};

enum CharCodeType : int32_t { CHR_LETTER, CHR_DIGIT, CHR_DQUOTE, CHR_SPECIAL, CHR_EOF };
enum LiteralType : int32_t { LIT_INTEGER, LIT_REAL, LIT_STRING };
enum DefinitionType : int32_t {
  DFN_UNDEFINED, DFN_CONST, DFN_TYPE, DFN_VAR, DFN_VALPARAM, DFN_REFPARAM, DFN_MODULE, DFN_PROCEDURE, DFN_FUNCTION
};
enum FormType : int32_t { FRM_NONE, FRM_SCALAR, FRM_ENUM, FRM_ARRAY };
enum VariableType : int32_t { VAR_TYPE_NORMAL, VAR_TYPE_STATIC, VAR_TYPE_ETERNAL };
enum RoutineKey : int32_t { RTN_DECLARED, RTN_FORWARD, RTN_RETURN, RTN_PRINT, RTN_CONCAT, RTN_ASSERT = 0xc };
enum SyntaxErrorType : int32_t {
  ABL_ERR_SYNTAX_SOURCE_FILE_OPEN = 3, ABL_ERR_SYNTAX_UNEXPECTED_EOF = 4, ABL_ERR_SYNTAX_INVALID_NUMBER = 5,
  ABL_ERR_SYNTAX_INVALID_FRACTION = 6, ABL_ERR_SYNTAX_INVALID_EXPONENT = 7, ABL_ERR_SYNTAX_TOO_MANY_DIGITS = 8,
  ABL_ERR_SYNTAX_REAL_OUT_OF_RANGE = 9, ABL_ERR_SYNTAX_INTEGER_OUT_OF_RANGE = 10,
  ABL_ERR_SYNTAX_MISSING_RPAREN = 0xb, ABL_ERR_SYNTAX_INVALID_EXPRESSION = 0xc,
  ABL_ERR_SYNTAX_UNDEFINED_IDENTIFIER = 0xd, ABL_ERR_SYNTAX_REDEFINED_IDENTIFIER = 0xe,
  ABL_ERR_SYNTAX_UNEXPECTED_TOKEN = 0xf, ABL_ERR_SYNTAX_INCOMPATIBLE_TYPES = 0x10,
  ABL_ERR_SYNTAX_NESTING_TOO_DEEP = 0x11, ABL_ERR_SYNTAX_CODE_SEGMENT_OVERFLOW = 0x12,
  ABL_ERR_SYNTAX_MISSING_EQUAL = 0x13, ABL_ERR_SYNTAX_MISSING_SEMICOLON = 0x14,
  ABL_ERR_SYNTAX_INVALID_CONSTANT = 0x15, ABL_ERR_SYNTAX_NOT_A_CONSTANT_IDENTIFIER = 0x16,
  ABL_ERR_SYNTAX_NO_RECORD_TYPES = 0x17, ABL_ERR_SYNTAX_MISSING_COLON = 0x18,
  ABL_ERR_SYNTAX_NOT_A_TYPE_IDENTIFIER = 0x19, ABL_ERR_SYNTAX_INVALID_TYPE = 0x1a,
  ABL_ERR_SYNTAX_INVALID_IDENTIFIER_USAGE = 0x1c, ABL_ERR_SYNTAX_TOO_MANY_SUBSCRIPTS = 0x1d,
  ABL_ERR_SYNTAX_MISSING_RBRACKET = 0x1e, ABL_ERR_SYNTAX_INCOMPATIBLE_ASSIGNMENT = 0x1f,
  ABL_ERR_SYNTAX_MISSING_UNTIL = 0x20, ABL_ERR_SYNTAX_MISSING_THEN = 0x21,
  ABL_ERR_SYNTAX_INVALID_FOR_CONTROL = 0x22, ABL_ERR_SYNTAX_MISSING_IDENTIFIER = 0x23,
  ABL_ERR_SYNTAX_MISSING_TO = 0x24, ABL_ERR_SYNTAX_MISSING_PERIOD = 0x25, ABL_ERR_SYNTAX_MISSING_MODULE = 0x26,
  ABL_ERR_SYNTAX_MISSING_LIBRARY = 0x27, ABL_ERR_SYNTAX_ALREADY_FORWARDED = 0x28,
  ABL_ERR_SYNTAX_INVALID_REF_PARAM = 0x29, ABL_ERR_SYNTAX_WRONG_NUMBER_OF_PARAMS = 0x2a,
  ABL_ERR_SYNTAX_NO_FUNCTION_NESTING = 0x2d, ABL_ERR_SYNTAX_MISSING_CODE = 0x2e,
  ABL_ERR_SYNTAX_MISSING_END_IF = 0x2f, ABL_ERR_SYNTAX_MISSING_END_WHILE = 0x30,
  ABL_ERR_SYNTAX_MISSING_END_FOR = 0x31, ABL_ERR_SYNTAX_MISSING_END_FUNCTION = 0x32,
  ABL_ERR_SYNTAX_MISSING_END_MODULE = 0x33, ABL_ERR_SYNTAX_MISSING_END_LIBRARY = 0x34,
  ABL_ERR_SYNTAX_MISSING_DO = 0x35, ABL_ERR_SYNTAX_INVALID_INDEX_TYPE = 0x36, ABL_ERR_SYNTAX_MISSING_COMMA = 0x37,
  ABL_ERR_SYNTAX_TOO_MANY_STATIC_VARS = 0x38, ABL_ERR_SYNTAX_MISSING_END_CASE = 0x39,
  ABL_ERR_SYNTAX_MISSING_END_SWITCH = 0x3a, ABL_ERR_SYNTAX_MISSING_CONSTANT = 0x3b,
  ABL_ERR_SYNTAX_BAD_LANGUAGE_DIRECTIVE_USAGE = 0x3c, ABL_ERR_SYNTAX_UNKNOWN_LANGUAGE_DIRECTIVE = 0x3d
};
enum UseType : int32_t { USE_EXPR, USE_TARGET, USE_REFPARAM };

// A literal (curLiteral, 0x007c4528): +0 its type, +4 an integer, +8 a real, +0xc a string.
struct Literal {
  int32_t type;
  int32_t integer;
  float real;
  char string[256];
};
static_assert(sizeof(Literal) == 0x10c, "curLiteral");

// A type (0x1c bytes, AblSymTableHeap; createType).
struct Type {
  int32_t numInstances;  // +0x00 the references to it (setType, clearType)
  int32_t form;          // +0x04 FormType
  int32_t size;          // +0x08
  AblAddr typeIdPtr;     // +0x0c the node that names it
  union {
    struct {
      AblAddr constIdPtr;  // +0x10 the first constant
      int32_t max;         // +0x14
    } enumeration;
    struct {
      AblAddr indexTypePtr;    // +0x10
      AblAddr elementTypePtr;  // +0x14
      int32_t elementCount;    // +0x18
    } array;
  } info;
};
static_assert(sizeof(Type) == 0x1c, "Type");

// A symbol table node (0x4c bytes, AblSymTableHeap; enterSymTable): a binary tree by name, in a scope's table.
struct SymTableNode {
  AblAddr left;    // +0x00
  AblAddr parent;  // +0x04
  AblAddr right;   // +0x08
  AblAddr next;    // +0x0c a list's next (constants, variables, parameters)
  AblAddr name;    // +0x10
  AblAddr info;    // +0x14 a string literal's text
  int32_t defnKey; // +0x18 DefinitionType
  union {
    struct {
      int32_t key;             // +0x1c RoutineKey
      int32_t paramCount;      // +0x20
      int32_t totalParamSize;  // +0x24
      int32_t totalLocalSize;  // +0x28
      AblAddr params;          // +0x2c
      AblAddr locals;          // +0x30
      AblAddr localSymTable;   // +0x34
      AblAddr codeSegment;     // +0x38
    } routine;
    struct {
      int32_t varType;  // +0x1c VariableType
      int32_t offset;   // +0x20
    } data;
    union {
      int32_t integer;
      char character;
      float real;
      AblAddr stringPtr;
    } constant;  // +0x1c
    uint32_t raw[8];
  } defn;
  AblAddr typePtr;     // +0x3c
  AblAddr library;     // +0x40 the ABLModule of the library that declared it, 0 for none
  int32_t level;       // +0x44
  int32_t labelIndex;  // +0x48
};
static_assert(sizeof(SymTableNode) == 0x4c, "SymTableNode");

// A module's registry entry (0x28 bytes, ModuleRegistry in AblStackHeap).
struct ModuleEntry {
  AblAddr fileName;              // +0x00
  AblAddr moduleIdPtr;           // +0x04
  int32_t numSourceFiles;        // +0x08
  AblAddr sourceFiles;           // +0x0c their names
  int32_t numLibrariesUsed;      // +0x10
  AblAddr librariesUsed;         // +0x14
  int32_t numStaticVars;         // +0x18
  AblAddr sizeStaticVars;        // +0x1c
  int32_t totalSizeStaticVars;   // +0x20
  int32_t numInstances;          // +0x24
};
static_assert(sizeof(ModuleEntry) == 0x28, "ModuleEntry");

// A switch's case while it is compiled (0xc bytes, AblStackHeap).
struct CaseItem {
  int32_t labelValue;      // +0
  AblAddr branchLocation;  // +4
  AblAddr next;            // +8
};

// A source file open for reading (openFiles, 0x007c3ee0, 0x10c bytes each in the original).
struct SourceFile {
  char fileName[256];     // +0x000
  uint8_t fileNumber;     // +0x100
  File* filePtr;          // +0x104
  int32_t lastLineNumber; // +0x108
};

// An instance of a compiled module (0x48 bytes, systemHeap; ABLModule::operator new). docs/abl.md, "Modules".
struct ABLModule {
  int32_t id;                 // +0x00 its number (NumModules when made), -1 before init
  char name[28];              // +0x04 setName's (25 characters at most)
  int32_t handle;             // +0x20 its module's registry index
  AblAddr staticData;         // +0x24 its static variables (a word each; an array's points to its memory)
  int32_t returnVal;          // +0x28 (the run side's)
  int32_t initCalled;         // +0x2c
  AblAddr watchManager;       // +0x30 (the debugger's)
  AblAddr breakPointManager;  // +0x34 (the debugger's)
  int32_t trace;              // +0x38
  int32_t step;               // +0x3c
  int32_t traceEntry;         // +0x40
  int32_t traceExit;          // +0x44

  static ABLModule* at(AblAddr module);
  static AblAddr operator_new(uint32_t size);
  static void operator_delete(AblAddr module);
  static AblAddr create();
  int32_t init(int32_t moduleHandle);
  void setName(const char* newName);
  AblAddr getSourceFile(int32_t fileNumber);
  char* getSourceDirectory(int32_t fileNumber, char* directory);
  void getInfo(int32_t& numStaticVars, int32_t& totalSizeStaticVars, int32_t* sizeStaticVars);
  void destroy();
  int32_t execute(AblAddr paramList);
  int32_t execute(AblAddr paramList, AblAddr fnIdPtr, AblAddr fnParamList);
  AblAddr findSymbol(char* symbolName, AblAddr curFunction, int searchLibraries);
  AblAddr findFunction(char* functionName, int searchLibraries);
  int32_t setStaticInteger(char* name, int32_t value);
  int32_t setStaticReal(char* name, float value);
  int32_t setStaticIntegerArray(char* name, int32_t size, const int32_t* values);
  int32_t setStaticRealArray(char* name, int32_t size, const float* values);
};
static_assert(sizeof(ABLModule) == 0x48, "ABLModule");

// ----- Memory (FIX (A), docs/abl.md "Memory").
void* ablAt(AblAddr address);
template <class T>
T* ablPtr(AblAddr address) {
  return static_cast<T*>(ablAt(address));
}
inline SymTableNode* sym(AblAddr a) { return ablPtr<SymTableNode>(a); }
// FIX (A): a type of 0 (a call to a function with no type used as a value, a declaration after an error) is read
// at addresses 0..0x1b in the original, which crashes. Here it reads as an empty type (no form, size 0), fresh at
Type* typNone();
inline Type* typ(AblAddr a) { return a ? ablPtr<Type>(a) : typNone(); }
inline char* str(AblAddr a) { return ablPtr<char>(a); }
AblAddr ablAddress(UserHeap* heap, const void* p);
AblAddr ablMalloc(UserHeap* heap, uint32_t size);
int32_t ablFree(UserHeap* heap, AblAddr address);
int32_t& ablWord(AblAddr address);
uint8_t& ablByte(AblAddr address);
// FIX (A): the original's _exit (doType's literal types, enterScope too deep, a full code buffer). Ends the
[[noreturn]] void ablExit(int32_t code);
extern void (*ablExitHook)(int32_t code);

constexpr AblAddr kDummyType = 0x007d6b28;

// ----- Ablscan (0x006254e0..0x00626860).
constexpr int32_t MAXLEN_TOKENSTRING = 0x800;
extern char curChar;                    // 0x007c5934
extern TokenCodeType curToken;          // 0x007d6954
extern Literal curLiteral;              // 0x007c4528
extern int32_t charTable[256];          // 0x007c4d34 CharCodeType for each character
extern char sourceBuffer[0x800 + 2];    // 0x007c5938
extern char tokenString[0x800];         // 0x007c5134
extern char wordString[0x800];          // 0x007d6154
extern char* bufferp;                   // 0x0078c298
extern char* tokenp;                    // 0x0078c29c
extern int32_t lineNumber;              // 0x007d6a68
extern int32_t FileNumber;              // 0x007d6a6c
extern File* sourceFile;                // 0x007d6a70
extern int32_t printFlag;               // 0x0078c294
extern int32_t blockFlag;               // 0x007d6a74
extern int32_t blockType;               // 0x007d6a78
extern int32_t DumbGetCharOn;           // 0x007d6a84
extern int32_t NumOpenFiles;            // 0x007d6a88
extern int32_t NumSourceFiles;          // 0x007d6a8c
extern int32_t bufferOffset;            // 0x007d6a90
extern int32_t digitCount;              // 0x007d6a94
extern int32_t countError;              // 0x007d6a98
extern int32_t pageNumber;              // 0x007d6a9c
extern int32_t lineCount;               // 0x0078c2a0
extern int32_t eofFlag;                 // 0x007d86e0
extern char SourceFiles[256][256];      // 0x007c6138 every source file's name, by FileNumber
extern SourceFile openFiles[7];         // 0x007c3ee0
extern char sourceName[256];            // 0x007d6958
extern char date[28];                   // 0x007d6138
extern const char* const TokenStrings[NUM_TOKENS];  // 0x0078c180

extern const TokenCodeType statementStartList[];    // 0x0078c128
extern const TokenCodeType statementEndList[];      // 0x0078c144
extern const TokenCodeType declarationStartList[];  // 0x0078c170

int isReservedWord();
void initScanner(const char* fileName);
void quitScanner();
void skipLineComment();
void skipBlockComment();
void skipBlanks();
void languageDirective();
void getChar();
void downShiftWord();
void getToken();
void getWord();
void accumulateValue(float* valuePtr, SyntaxErrorType errCode);
void getNumber();
void getString();
void getSpecial();
int tokenIn(const TokenCodeType* tokenList);
void synchronize(const TokenCodeType* tokenList1, const TokenCodeType* tokenList2, const TokenCodeType* tokenList3);
int getSourceLine();
int32_t openSourceFile(const char* sourceFileName);
int32_t closeSourceFile();
void printLine(char* line);
void initPageHeader(const char* fileName);
void printPageHeader();

void ablFillCharTable();
// FIX (A): the listing's printf (stdout in the original), through a hook the tests can set.
void ablPrintf(const char* format, ...);
extern void (*ablPrintHook)(const char* text);
double ablPow10(int32_t n);

// ----- Ablsymt (0x0062ce70..0x0062e4d0).
extern AblAddr SymTableDisplay[3];  // 0x007d6aa4 the scopes' tables: 0 the module's, 1 the literals', 2 a routine's
extern int32_t level;               // 0x007d6a64
extern AblAddr IntegerTypePtr;      // 0x007d6ab0
extern AblAddr CharTypePtr;         // 0x007d6aa0
extern AblAddr RealTypePtr;         // 0x007d6b1c
extern AblAddr BooleanTypePtr;      // 0x007d6b18
extern Type DummyType;              // 0x007d6b28 (kDummyType)
extern AblAddr LibrariesUsed[26];   // 0x007d6ab4
extern int32_t NumLibrariesUsed;    // 0x007d6b20

void searchLocalSymTable(AblAddr& idPtr);
void searchAllSymTables(AblAddr& idPtr);
void enterLocalSymTable(AblAddr& idPtr);
void searchAndFindAllSymTables(AblAddr& idPtr);
void searchAndEnterLocalSymTable(AblAddr& idPtr);
void searchAndEnterThisTable(AblAddr& idPtr, AblAddr root);
AblAddr createType();
AblAddr setType(AblAddr type);
void clearType(AblAddr& type);
void recordLibraryUsed(AblAddr memberNodePtr);
AblAddr searchSymTable(const char* name, AblAddr nodePtr);
AblAddr searchLibrarySymTable(const char* name, AblAddr nodePtr);
AblAddr searchLibrarySymTableDisplay(const char* name);
AblAddr searchSymTableDisplay(char* name);
AblAddr enterSymTable(const char* name, AblAddr* ptrToNodePtr);
AblAddr insertSymTable(AblAddr* tableRoot, AblAddr newNode);
AblAddr extractSymTable(AblAddr* tableRoot, AblAddr nodeKill);
void enterStandardRoutine(const char* name, int32_t routineKey, int32_t defnKey, int32_t paramCount);
void enterScope(AblAddr symTableRoot);
AblAddr exitScope();
void initSymTable();
void freeSymTable(AblAddr symTableRoot);

inline char* ablStrlwr(char* s) {
  for (char* p = s; *p; p++)
    if (*p >= 'A' && *p <= 'Z') *p = static_cast<char>(*p + 0x20);
  return s;
}

extern const TokenCodeType followRoutineList[], followDeclarationList[], followVariablesList[],
    followVarBlockList[], followDimensionList[], indexTypeStartList[], followIndexesList[];
extern const TokenCodeType relationalOperatorList[], addOperatorList[], multiplyOperatorList[];
extern const TokenCodeType followHeaderList[], followModuleIdList[], followFunctionIdList[], followParamsList[],
    followParamList[], followModuleDeclsList[], followRoutineDeclsList[], followDeclsList[];
extern const TokenCodeType FollowSwitchExpressionList[], FollowCaseLabelList[], CaseLabelStartList[];

// ----- Abldecl (0x00621170..0x00621af0).
void ifTokenGet(TokenCodeType tokenCode);
void ifTokenGetElseError(TokenCodeType tokenCode, SyntaxErrorType errCode);
void declarations(AblAddr routineIdPtr, int allowFunctions);
void constDefinitions();
AblAddr makeStringType(int32_t length);
void doConst(AblAddr constantIdPtr);
void typeDefinitions();
AblAddr doType();
AblAddr identifierType(AblAddr idPtr);
AblAddr enumerationType();
AblAddr subrangeType();
void getSubrangeLimit(AblAddr minLimitIdPtr, int32_t* limit, AblAddr* limitTypePtr);
int32_t arraySize(AblAddr typePtr);
void varDeclarations(AblAddr routineIdPtr);
void varOrFieldDeclarations(AblAddr routineIdPtr, AblAddr recordTypePtr, int32_t offset);

// ----- Ablexpr (0x006237b0..0x00623ef0).
AblAddr baseType(AblAddr typePtr);
void checkRelationalOpTypes(AblAddr type1, AblAddr type2);
int isAssignTypeCompatible(AblAddr type1, AblAddr type2);
AblAddr variable(AblAddr variableIdPtr, UseType use);
AblAddr arraySubscriptList(AblAddr typePtr);
AblAddr factor();
AblAddr term();
AblAddr simpleExpression();
AblAddr expression();

// ----- Ablstmt (0x0062c570..0x0062cce0).
void assignmentStatement(AblAddr varIdPtr);
void repeatStatement();
void whileStatement();
void ifStatement();
void forStatement();
AblAddr caseLabel(AblAddr& caseItemHead, AblAddr& caseItemTail, int32_t& caseLabelCount);
void caseBranch(AblAddr& caseItemHead, AblAddr& caseItemTail, int32_t& caseLabelCount, AblAddr exprType);
void switchStatement();
void statement();

// ----- Ablrtn (0x00623f40..0x006253e0), the compiler's part.
void ABLi_init(uint32_t symTableHeapSize, uint32_t stackHeapSize, uint32_t codeHeapSize, uint32_t stackSize,
               uint32_t maxCodeBufferSize, uint32_t maxModules, uint32_t maxStaticVariables,
               void (*debugPrintCallback)(char*), int debugInfo, int debugMode, int profile);
int32_t ABLi_preProcess(char* sourceFileName, int32_t* numErrors, int32_t* numLinesProcessed,
                        int32_t* numFilesProcessed, int printLines);
int32_t ABLi_deleteModule(AblAddr moduleIdPtr);
void ABLi_close();
int32_t ABLi_loadLibrary(char* sourceFileName, int32_t* numErrors, int32_t* numLinesProcessed,
                         int32_t* numFilesProcessed, int printLines);
AblAddr ABLi_createParamList(int32_t numParameters);
void ABLi_setIntegerParam(AblAddr paramList, int32_t index, int32_t value);
void ABLi_setRealParam(AblAddr paramList, int32_t index, float value);
void ABLi_deleteParamList(AblAddr paramList);
AblAddr ABLi_getModule(int32_t id);
int ABLi_enabled();
extern AblAddr CurModuleIdPtr;   // 0x007d6a7c
extern AblAddr CurRoutineIdPtr;  // 0x007d6a80
AblAddr moduleHeader();
void routine();
AblAddr functionHeader();
AblAddr formalParamList(int32_t* count, int32_t* totalSize);
AblAddr routineCall(AblAddr routineIdPtr, int callFlag);
AblAddr declaredRoutineCall(AblAddr routineIdPtr, int callFlag);
void actualParamList(AblAddr routineIdPtr, int callFlag);

extern UserHeap* AblSymTableHeap;           // 0x007d6a58
extern UserHeap* AblStackHeap;              // 0x007d6a5c
extern UserHeap* AblCodeHeap;               // 0x007d6a60
extern int32_t NumModules;                  // 0x007c3de0
extern AblAddr ModuleRegistry;              // 0x007c3de4 ModuleEntry[MaxModules]
extern AblAddr ModuleInstanceRegistry;      // 0x007c3de8 ABLModule*[MaxModules]
extern int32_t MaxModules;                  // 0x007c3dec
extern int32_t NumModulesRegistered;        // 0x007c3df0
extern int32_t NumModuleInstances;          // 0x007c3df4
extern AblAddr CurModule;                   // 0x007c3df8 an ABLModule
extern AblAddr CurLibrary;                  // 0x007c3dfc the ABLModule of the library being compiled
extern AblAddr LibraryInstanceRegistry;     // 0x007c3e00
extern int32_t MaxLibraries;                // 0x007c3e04
extern int32_t NumProfileLogLines;          // 0x007c3e0c
extern int32_t TotalProfileLogLines;        // 0x007c3e10
extern File* ProfileLog;                    // 0x007c3e14
extern int32_t execLineNumber;              // 0x007c3e20
extern int32_t execStatementCount;          // 0x007c3e40
extern AblAddr stack;                       // 0x007c3e44
extern AblAddr tos;                         // 0x007c3e48
extern AblAddr stackFrameBasePtr;           // 0x007c3e4c
extern AblAddr StaticDataPtr;               // 0x007c3e50
extern AblAddr StaticVariablesSizes;        // 0x007c3e54
extern int32_t eternalOffset;               // 0x007c3e58
extern int32_t MaxStaticVariables;          // 0x007c3e5c
extern int32_t NumStaticVariables;          // 0x007c3e60
extern int32_t CurModuleHandle;             // 0x007c3e64
extern int32_t CallModuleInit;              // 0x007c3e6c
extern int32_t InOrdersBlock;               // 0x007c3e70
extern int32_t AssertEnabled;               // 0x007c3e74
extern int32_t ProfileABL;                  // 0x007c3e78
extern int32_t ABLenabled;                  // 0x007c3ed0
extern int32_t numLibrariesLoaded;          // 0x007c3ed4
extern int32_t PrintEnabled;                // 0x0078bb88
extern int32_t StringFunctionsEnabled;      // 0x0078bb8c
extern int32_t MaxLoopIterations;
extern int32_t MaxWatchesPerModule, MaxBreakPointsPerModule, MaxBreaks, MaxWatches;
extern Debugger* debugger;                  // 0x007bbdd8 the ABL debugger (abldbug.h): made only in debug mode
extern int32_t IsUnitOrder, TacOrderOrigin, CurObjectClass, ExitWithReturn, ExitFromTacOrder, dummyCount;
extern void *CurGroup, *CurObject, *CurWarrior, *CurContact;
extern char ProfileLogBuffer[256][0x80];    // 0x007bbddc
void DumpProfileLog();
void ABL_CloseProfileLog();
void ABL_OpenProfileLog();
void ABL_AddToProfileLog(const char* profileString);
void initModuleRegistry(int32_t maxModules);
void destroyModuleRegistry();
void initLibraryRegistry(int32_t maxLibraries);
void destroyLibraryRegistry();

// ----- Ablstd (0x00626890..0x0062bd00).
AblAddr standardRoutineCall(AblAddr routineIdPtr);

// ----- Ablexec's compile half (0x00622f40..0x006231a0).
extern int32_t Crunch;              // 0x0078bb94
extern int32_t IncludeDebugInfo;    // 0x0078bb90
extern AblAddr codeBuffer;          // 0x007c3e2c
extern AblAddr codeBufferPtr;       // 0x007c3e30
extern AblAddr codeSegmentPtr;      // 0x007c3e34
extern AblAddr codeSegmentLimit;    // 0x007c3e38
extern AblAddr statementStartPtr;   // 0x007c3e3c
extern int32_t MaxCodeBufferSize;   // 0x007c3e68
void crunchToken();
void crunchSymTableNodePtr(AblAddr nodePtr);
void crunchStatementMarker();
void uncrunchStatementMarker();
AblAddr crunchAddressMarker(AblAddr address);
AblAddr fixupAddressMarker(AblAddr address);
void crunchInteger(int32_t value);
void crunchOffset(AblAddr address);
AblAddr createCodeSegment();

// ----- Ablerr (0x00622d50, 0x00622de0).
extern int32_t errorCount;                       // 0x007c3e1c
extern const char* const syntaxErrorMessages[];  // 0x0078b3f0
extern const char* const* const runtimeErrorMessages;  // 0x0078b4e8
void syntaxError(int32_t errCode);
void runtimeError(int32_t errCode);


bool ablIsMemory(AblAddr address, uint32_t size);
bool ablPushParams(AblAddr moduleIdPtr, AblAddr paramList, const char* arrayFailMessage);
int32_t ablGet32(AblAddr address);
void ablPut32(AblAddr address, int32_t value);
float ablGetReal(AblAddr address);
void ablPutReal(AblAddr address, float value);

constexpr AblAddr kExitRoutineCodeSegment = 0x0078d328;
constexpr AblAddr kExitOrderCodeSegment = 0x0078d330;
extern uint8_t ExitCodeSegments[16];
// FIX (A): docs/fixes.md (Scenario::initScript).
constexpr AblAddr kScenarioParams = 0xfffffff0;
extern uint8_t ScenarioParams[0xc];

// ----- Ablexec's run half (0x00623230..0x00623710).
extern int32_t codeToken;       // 0x007c3e28 the token just read (TokenCodeType, a signed byte widened)
extern int32_t NumExecutions;   // 0x007c3ed8
extern int32_t CallStackLevel;  // 0x007c3e08
extern int32_t returnValue;     // 0x007d6b44 the last routine's (a StackItem)
AblAddr getCodeSymTableNodePtr();
int32_t getCodeStatementMarker();
AblAddr getCodeAddressMarker();
int32_t getCodeInteger();
AblAddr getCodeAddress();
void pop();
void getCodeToken();
void pushInteger(int32_t value);
void pushReal(float value);
void pushByte(char value);
void pushAddress(AblAddr address);
void pushStackFrameHeader(int32_t oldLevel, int32_t newLevel);
void allocLocal(AblAddr typePtr);
void freeLocal(AblAddr idPtr);
void routineEntry(AblAddr routineIdPtr);
void routineExit(AblAddr routineIdPtr);
void execute(AblAddr routineIdPtr);
void executeChild(AblAddr routineIdPtr, AblAddr childRoutineIdPtr, AblAddr paramList);

int32_t ABLi_execute(AblAddr moduleIdPtr, AblAddr functionIdPtr, AblAddr paramList, int32_t* returnVal);

// ----- Ablxexpr (0x0062e4e0..0x0062ec80).
AblAddr execField();
AblAddr execSubscripts(AblAddr typePtr);
AblAddr execConstant(AblAddr idPtr);
AblAddr execVariable(AblAddr idPtr, UseType use);
AblAddr execFactor();
AblAddr execTerm();
AblAddr execSimpleExpression();
AblAddr execExpression();

// ----- Ablxstmt (0x006374c0..0x00637f00).
extern int32_t ProfileLogFunctionTimeLimit;  // 0x0078b1a8 (5 ms): a slower call is written to the profile log
void execStatement();
void execAssignmentStatement(AblAddr idPtr);
AblAddr execRoutineCall(AblAddr routineIdPtr);
AblAddr execDeclaredRoutineCall(AblAddr routineIdPtr);
void setOpenArray(AblAddr typePtr, int32_t size);
void execActualParams(AblAddr routineIdPtr);
void execSwitchStatement();
void execForStatement();
void execIfStatement();
void execRepeatStatement();
void execWhileStatement();

// ----- Ablxstd (0x0062ef30..0x00636900): the built-ins. Those that need nothing of the game's objects are here;
// those that reach the game's objects are in ablxgame.cpp (MC1-54, then MC1-66 and MC1-67), through ablGameRoutines.
extern int32_t globalMissionValues[50];    // 0x00808bc4 GetGlobalValue/SetGlobalValue's (reals, kept as words)
extern int32_t CurMultiplayCode;           // 0x007d86d8
extern int32_t CurMultiplayParam;          // 0x007d86dc
extern int32_t NumMissionScriptMessages;   // 0x007d86ec
extern int16_t MissionScriptMessageLog[1000][3];  // 0x007d6b48 each SendMessage: its line, code and parameter
extern char ChunkDebugMsg[0x1408];         // 0x007dd100 DebugMissionScriptMessages' text
void execOrderReturn(AblAddr routineIdPtr, int32_t returnVal);
void execStdReturn(AblAddr routineIdPtr);
void execStdPrint(AblAddr routineIdPtr);
AblAddr execStdConcat(AblAddr routineIdPtr);
AblAddr execStdAbs(AblAddr routineIdPtr);
AblAddr execStdRound(AblAddr routineIdPtr);
AblAddr execStdSqrt(AblAddr routineIdPtr);
AblAddr execStdTrunc(AblAddr routineIdPtr);
AblAddr execStdRandom(AblAddr routineIdPtr);
AblAddr execStdGetModHandle(AblAddr routineIdPtr);
AblAddr execStdGetModName(AblAddr routineIdPtr);
void execStdSetModName(AblAddr routineIdPtr);
AblAddr execStdSetMaxLoops(AblAddr routineIdPtr);
AblAddr execStdFatal(AblAddr routineIdPtr);
AblAddr execStdAssert(AblAddr routineIdPtr);
AblAddr execHbGetTime(AblAddr routineIdPtr);
AblAddr execHbGetTimeLeft(AblAddr routineIdPtr);
AblAddr execHbSelectUnit(AblAddr routineIdPtr);
AblAddr execHbGetWarriorStatus(AblAddr routineIdPtr);
AblAddr execHbSetOrderMode(AblAddr routineIdPtr);
AblAddr execHbOrderTest(AblAddr routineIdPtr);
AblAddr execHbPlaySmacker(AblAddr routineIdPtr);
AblAddr execHbChkTimer(AblAddr routineIdPtr);
AblAddr execHbTerrainObjectId(AblAddr routineIdPtr);
AblAddr execHbVehicleId(AblAddr routineIdPtr);
AblAddr execHbGetGlobalValue(AblAddr routineIdPtr);
void execHbSetGlobalValue(AblAddr routineIdPtr);
void execHbPlayWave(AblAddr routineIdPtr);
void execHbRelPosPoint(AblAddr routineIdPtr);
void execHbSendMessage(AblAddr routineIdPtr);
AblAddr execHbGetMessage(AblAddr routineIdPtr);
AblAddr execHbIsServer(AblAddr routineIdPtr);
void DebugMissionScriptMessages();
AblAddr execStandardRoutineCall(AblAddr routineIdPtr);

// MCX.EXE 2.99.7.2601 @ 0x00620cff (Debugger::debugMode's MPlayer->processReceiveList)
void ablProcessReceiveList();
void networkAddMissionScriptMessageChunk(int32_t code, int32_t param);
struct AblGameState {
  float (*actualTime)();                    // actualTime (0x008093f8), the mission's clock in seconds
  int32_t (*timeLimit)();                   // scenario +0x290, seconds (below 0: none)
  uint32_t (*numWarriors)();                // scenario +0x214
  int32_t (*warrior)(uint32_t id);          // scenario +0x218's warrior id is there (not 0)
  int32_t (*warriorStatus)(uint32_t id);    // its +0x34
  int (*getTimer)(int16_t id, uint32_t* startTime, uint32_t* duration);
  uint32_t (*tickCount)();
  // test seam: MPlayer's (0x007a9e2c) addMissionScriptMessageChunk (0x00605c10) (MC1-278)
  void (*addMissionScriptMessageChunk)(int32_t code, int32_t param) = networkAddMissionScriptMessageChunk;
  // relativePositionToPoint (0x006b8fb0, ai\Move): the point at angle and distance from point.
  void (*relativePositionToPoint)(float result[3], const float point[3], float angle, float distance,
                                  uint32_t flags);
  void (*writeDebugFile)(const char* fileName, const char* text);
  uint32_t (*timeGetTime)();
  // print's text without the debugger: the tactical map's chat window (Terrain::terrainTacticalMap +0x7bc), its
  void (*chatPrint)(char* text);
  void (*processReceiveList)() = ablProcessReceiveList;  // test seam: 0x00620cff (MC1-282)
};
extern AblGameState ablGameState;

// The game's built-ins (ablxgame.cpp; by the dispatcher's key; the names are the original's exec functions). Each takes
using AblGameRoutine = AblAddr (*)(AblAddr routineIdPtr);
extern AblGameRoutine ablGameRoutines[0xc9];
extern const char* const ablGameRoutineNames[0xc9];
