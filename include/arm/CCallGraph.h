#ifndef ARM_CCALLGRAPH_H
#define ARM_CCALLGRAPH_H

// mwccarm 3.0's call graph (CCallGraph.c)
#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef enum CCallGraphKind {
    CGK_Function = 1, // a function; its body is its middle-layer data
    CGK_Marked = 2, // a function marked Q_ARM_800000
    CGK_Data = 3 // a data object
} CCallGraphKind;

#pragma pack(push, 2)
// 0xE bytes
typedef struct CCallGraphEdge {
    struct CCallGraphEdge* next;
    struct CCallGraphNode* node;
    SInt32 weight; // +8: how many references
    UInt16 flags; // +0xC: 1 for a data object's initializer
} CCallGraphEdge;
#pragma pack(pop)

// 0x20 bytes
typedef struct CCallGraphNode {
    struct CCallGraphNode* next;
    struct CCallGraphNode* prev;
    Object* object;
    void* x0C;
    CCallGraphEdge* callees; // +0x10
    CCallGraphEdge* callers; // +0x14
    SInt32 index; // +0x18
    UInt8 kind; // +0x1C: CCallGraphKind
    Boolean isInit; // +0x1D: the file's static initializer (its object is made for it)
    Boolean visited; // +0x1E
    Boolean x1F;
} CCallGraphNode;

extern Boolean CCallGraph_HasBody(CCallGraphNode* node);
extern void CCallGraph_ClearVisited(void);
extern void CCallGraph_ClearMarks(void);
extern void CCallGraph_Renumber(void);
extern void CCallGraph_Visit(CCallGraphNode* node);
extern CCallGraphNode* CCallGraph_NewNode(Object* obj);
struct CMiddleLayerFuncData;
struct CodeGenFunction;
extern void CCallGraph_AddInit(struct CMiddleLayerFuncData* data);
extern void CCallGraph_RemoveNode(CCallGraphNode* node);
extern struct CodeGenFunction CCallGraph_ReadFunc(CCallGraphNode* node);
extern void CCallGraph_WriteFunc(CCallGraphNode* node, struct CodeGenFunction* fd);
extern void CCallGraph_Build(void);
extern void CCallGraph_Prune(void);
typedef struct CCallGraphList {
    CCallGraphNode* first;
    CCallGraphNode* last;
    SInt32 count;
} CCallGraphList;
extern CCallGraphList ccallgraph;
extern void CCallGraph_Init(void);
extern void CCallGraph_Term(void);
// not decompiled yet: the IR dump closed and freed
extern void b137_func_00553B70(void* dump);
extern void b137_func_00553CC0(void* dump, int x);
extern void b137_func_005537C0(void* dump);

#ifdef __cplusplus
}
#endif

#endif
