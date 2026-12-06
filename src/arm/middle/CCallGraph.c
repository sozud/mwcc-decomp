#include "arm/CCallGraph.h"
#include "arm/CMiddleLayer.h"
#include "arm/CIRStream.h"
#include "arm/CodeGen.h"
#include "compiler/CInit.h"
#include "compiler/CParser.h"
#include "compiler/CScope.h"
#include "compiler/scopes.h"
#include "compiler/tokens.h"
#include "compiler/CError.h"
#include "compiler/CompilerTools.h"
#include "compiler/objects.h"

// mwccarm 3.0's call graph: a node per function or data object (the object
// points back to it from +0x18), linked in creation order, with the nodes
// each one refers to.

// the nodes, in creation order (0x63BAB4; CCallGraph_Init clears the three at once)
CCallGraphList ccallgraph;
// the IR dump (#pragma dump_file: 0x553B70 closes it as a file, 0x553CC0 otherwise; 0x60E820)
static void* CCallGraph_Dump;

// 0x4E46B0
void CCallGraph_Init(void) {
    memclrw(&ccallgraph, sizeof(CCallGraphList));
    CCallGraph_Dump = NULL;
}

// 0x4E46D0
void CCallGraph_Term(void) {
    if (CCallGraph_Dump) {
        if (copts.dump_file) {
            b137_func_00553B70(CCallGraph_Dump);
        } else {
            b137_func_00553CC0(CCallGraph_Dump, 0);
        }
        b137_func_005537C0(CCallGraph_Dump);
        CCallGraph_Dump = NULL;
    }
}

// 0x4E4720: the node's object has a body the middle layer keeps
Boolean CCallGraph_HasBody(CCallGraphNode* node) {
    switch (node->kind) {
        case CGK_Function:
            return CMiddleLayer_GetFuncData(node->object) != NULL;
        case CGK_Marked:
            return TRUE;
        case CGK_Data:
            return CMiddleLayer_GetDataInit(node->object) != NULL;
        default:
            CError_FATAL(251);
            return FALSE;
    }
}

// 0x4E4770
void CCallGraph_ClearVisited(void) {
    CCallGraphNode* node;

    for (node = ccallgraph.first; node; node = node->next) {
        node->visited = FALSE;
    }
}

// 0x4E4790
void CCallGraph_ClearMarks(void) {
    CCallGraphNode* node;

    for (node = ccallgraph.first; node; node = node->next) {
        node->visited = FALSE;
        node->x1F = FALSE;
    }
}

// 0x4E47B0
void CCallGraph_Renumber(void) {
    CCallGraphNode* node;
    SInt32 i;

    i = 0;
    for (node = ccallgraph.first; node; node = node->next) {
        node->index = i++;
    }
    ccallgraph.count = i;
}

// 0x4E47E0: visits everything reachable from node
void CCallGraph_Visit(CCallGraphNode* node) {
    CCallGraphEdge* edge;

    node->visited = TRUE;
    for (edge = node->callees; edge; edge = edge->next) {
        if (!edge->node->visited) {
            CCallGraph_Visit(edge->node);
        }
    }
}

// 0x4E4810
CCallGraphNode* CCallGraph_NewNode(Object* obj) {
    CCallGraphNode* node;
    CCallGraphNode* last;
    UInt8 kind;

    if (obj->cgnode) {
        CError_FATAL(364);
    }
    switch (obj->datatype) {
        case DFUNC:
        case DVFUNC:
            if (obj->qual & Q_ARM_800000) {
                kind = CGK_Marked;
            } else {
                kind = CGK_Function;
            }
            break;
        case DINLINEFUNC:
            kind = CGK_Function;
            break;
        case DDATA:
        case DABSOLUTE:
            kind = CGK_Data;
            break;
        default:
            CError_FATAL(384);
    }
    node = CTool_PoolAlloc(sizeof(CCallGraphNode));
    memclrw(node, sizeof(CCallGraphNode));
    if ((last = ccallgraph.last)) {
        last->next = node;
        node->prev = ccallgraph.last;
        ccallgraph.last = node;
    } else {
        ccallgraph.first = ccallgraph.last = node;
    }
    node->object = obj;
    node->index = ccallgraph.count++;
    obj->cgnode = node;
    node->kind = kind;
    return node;
}

// 0x4E48D0: in whole-program mode the file's static initializer is a function of its own
void CCallGraph_AddInit(CMiddleLayerFuncData* data) {
    Object* func;

    func = CParser_NewFunctionObject(NULL);
    func->nspace = cscope_root;
    func->name = CParser_AppendUniqueName("<init-code>");
    func->type = TYPE(&rt_func);
    func->flags |= OBJECT_LAZY;
    CMiddleLayer_SetFuncData(func, data);
    CCallGraph_NewNode(func)->isInit = TRUE;
}

static void CCallGraph_FreeEdges(CCallGraphEdge* edge);

// 0x4E4920: takes the node out of the graph, with the edges to it
void CCallGraph_RemoveNode(CCallGraphNode* node) {
    CCallGraphEdge* edge;
    CCallGraphEdge** link;
    CCallGraphEdge* found;
    CCallGraphEdge* next;

    if (!node->prev) {
        if ((ccallgraph.first = node->next)) {
            node->next->prev = NULL;
        } else {
            ccallgraph.last = NULL;
        }
    } else if (!node->next) {
        if ((ccallgraph.last = node->prev)) {
            node->prev->next = NULL;
        } else {
            ccallgraph.first = NULL;
        }
    } else {
        node->prev->next = node->next;
        node->next->prev = node->prev;
    }
    for (edge = node->callers; edge; edge = edge->next) {
        for (link = &edge->node->callees;; link = &(*link)->next) {
            CError_ASSERT(469, *link);
            if ((*link)->node == node) {
                break;
            }
        }
        found = *link;
        next = found->next;
        CTool_PoolFree(found, sizeof(CCallGraphEdge));
        *link = next;
    }
    for (edge = node->callees; edge; edge = edge->next) {
        for (link = &edge->node->callers;; link = &(*link)->next) {
            CError_ASSERT(483, *link);
            if ((*link)->node == node) {
                break;
            }
        }
        found = *link;
        next = found->next;
        CTool_PoolFree(found, sizeof(CCallGraphEdge));
        *link = next;
    }
    CCallGraph_FreeEdges(node->callees);
    CCallGraph_FreeEdges(node->callers);
    node->object->cgnode = NULL;
    CTool_PoolFree(node, sizeof(CCallGraphNode));
}

// 0x4E4A50
static void CCallGraph_FreeEdges(CCallGraphEdge* edge) {
    CCallGraphEdge* next;

    while (edge) {
        next = edge->next;
        CTool_PoolFree(edge, sizeof(CCallGraphEdge));
        edge = next;
    }
}

// 0x4E4A80: the node's function, read back from its IR stream
CodeGenFunction CCallGraph_ReadFunc(CCallGraphNode* node) {
    CMiddleLayerFuncData* data;
    CodeGenFunction fd;

    data = CMiddleLayer_GetFuncData(node->object);
    CError_ASSERT(509, data);
    CIRStream_ReadFunc(data->block, &fd, FALSE);
    if (!node->isInit) {
        fd.func = node->object;
    }
    return fd;
}

// 0x4E4B20: the node's function, written back to its IR stream
void CCallGraph_WriteFunc(CCallGraphNode* node, CodeGenFunction* fd) {
    CMiddleLayerFuncData* data;

    data = CMiddleLayer_GetFuncData(node->object);
    CError_ASSERT(528, data);
    CIRStream_FreeBlock(data->block);
    data->block = CIRStream_WriteFunc(fd);
}

static void CCallGraph_AddEdge(
    CCallGraphNode* node, Object* obj, SInt32 weight, Boolean merge, Boolean init
);

// 0x4E4B70: the edges, from what each function's stream, thunk or data initializer refers to
void CCallGraph_Build(void) {
    CCallGraphEdge* edge;
    CCallGraphEdge* back;
    CMiddleLayerFuncData* data;
    CIRStreamTable* table;
    CCallGraphNode* node;
    CMiddleLayerDataInit* init;
    OLinkList* ref;
    CMiddleLayerThunk* thunk;
    UInt32 i;
    CIRStreamTableEntry* entry;
    UInt32 count;

    CCallGraph_Renumber();
    for (node = ccallgraph.first; node; node = node->next) {
        CCallGraph_FreeEdges(node->callees);
        node->callees = NULL;
        CCallGraph_FreeEdges(node->callers);
        node->callers = NULL;
        switch (node->kind) {
            case CGK_Function:
                if ((data = CMiddleLayer_GetFuncData(node->object))) {
                    CError_ASSERT(628, data->block);
                    table = data->block;
                    count = table->numRefs;
                    for (i = 0, entry = table->refs; i < count; i++, entry++) {
                        if (entry->kind == 1) {
                            CCallGraph_AddEdge(
                                node, entry->ptr, entry->x6, FALSE, (entry->x5 & 1) != 0
                            );
                        }
                    }
                }
                break;
            case CGK_Marked:
                thunk = CMiddleLayer_GetMarkedData(node->object);
                CError_ASSERT(646, thunk);
                CCallGraph_AddEdge(node, thunk->obj, 1, FALSE, FALSE);
                break;
            case CGK_Data:
                if ((init = CMiddleLayer_GetDataInit(node->object))) {
                    for (ref = init->refs; ref; ref = ref->next) {
                        CCallGraph_AddEdge(node, ref->obj, 0, TRUE, TRUE);
                    }
                }
                break;
            default:
                CError_FATAL(661);
        }
    }
    for (node = ccallgraph.first; node; node = node->next) {
        for (edge = node->callees; edge; edge = edge->next) {
            back = CTool_PoolAlloc(sizeof(CCallGraphEdge));
            memclrw(back, sizeof(CCallGraphEdge));
            back->next = edge->node->callers;
            back->node = node;
            back->weight = edge->weight;
            back->flags = edge->flags;
            edge->node->callers = back;
        }
    }
}

// 0x4E4D50: an edge from node to the object's node (made if need be); merged into an existing
// edge to it if asked
static void CCallGraph_AddEdge(
    CCallGraphNode* node, Object* obj, SInt32 weight, Boolean merge, Boolean init
) {
    CCallGraphNode* target;
    CCallGraphEdge* edge;

    switch (obj->datatype) {
        case DDATA:
        case DABSOLUTE:
        case DFUNC:
        case DVFUNC:
        case DINLINEFUNC:
            if (!(target = obj->cgnode)) {
                target = CCallGraph_NewNode(obj);
            } else if (merge) {
                for (edge = node->callees; edge; edge = edge->next) {
                    if (edge->node == target) {
                        edge->weight += weight;
                        if (init) {
                            edge->flags |= 1;
                        }
                        return;
                    }
                }
            }
            edge = CTool_PoolAlloc(sizeof(CCallGraphEdge));
            memclrw(edge, sizeof(CCallGraphEdge));
            edge->next = node->callees;
            edge->node = target;
            edge->weight = weight;
            node->callees = edge;
            if (init) {
                edge->flags |= 1;
            }
            break;
    }
}

// 0x4E4E00: what whole-program mode must keep whether it is called or not
static Boolean CCallGraph_IsRoot(Object* obj) {
    NameSpace* nspace;

    if (!obj) {
        return TRUE;
    }
    if (obj->flags & OBJECT_LAZY) {
        return TRUE;
    }
    if (obj->qual & Q_IMPLICIT_WEAK) {
        if (!copts.unk1BE[0]) {
            return FALSE;
        }
        if (b137_func_00444590(obj)) {
            return TRUE;
        }
        return FALSE;
    }
    if (obj->qual & Q_INLINE) {
        return FALSE;
    }
    if (obj->sclass == TK_STATIC) {
        return FALSE;
    }
    for (nspace = obj->nspace; nspace; nspace = nspace->parent) {
        if (nspace->is_unnamed) {
            return FALSE;
        }
    }
    return TRUE;
}

// 0x4E4E80: the nodes nothing reaches from a root go
void CCallGraph_Prune(void) {
    CCallGraphNode* node;
    CCallGraphNode* next;
    Boolean removed;

    CCallGraph_ClearVisited();
    for (node = ccallgraph.first; node; node = node->next) {
        if (!node->visited && (node->isInit || CCallGraph_IsRoot(node->object))) {
            CCallGraph_Visit(node);
        }
    }
    removed = FALSE;
    for (node = ccallgraph.first; node; node = next) {
        next = node->next;
        if (!node->visited) {
            CCallGraph_RemoveNode(node);
            removed = TRUE;
        }
    }
    if (removed) {
        CCallGraph_Renumber();
    }
}
