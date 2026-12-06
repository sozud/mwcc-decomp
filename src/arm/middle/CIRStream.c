#include <stddef.h>
#include "arm/CIRStream.h"
#include "arm/CMiddleLayer.h"
#include "arm/CodeGen.h"
#include "compiler/Exceptions.h"
#include "compiler/CError.h"
#include "compiler/CExpr.h"
#include "compiler/CMachine.h"
#include "compiler/CFunc.h"
#include "compiler/CParser.h"
#include "compiler/CScope.h"
#include "compiler/CompilerTools.h"

// mwccarm 3.0's IR stream, the references (0x4B48E0..0x4B5100). A pointer
// the stream refers to more than once is written as the index of its entry
// in a table: the writer keeps a list of the pointers it has numbered, the
// reader the table the stream was read into. Each entry has a kind; a few
// kinds copy what the pointer points to when it is numbered. -1 is NULL.

// a label the writer numbered
typedef struct CIRStreamLabelRef {
    struct CIRStreamLabelRef* next;
    CLabel* label;
    UInt32 id;
} CIRStreamLabelRef;

// the end of what was read (0x4B48E0 checks the reader stopped there)
typedef struct CIRStreamBlock {
    char* data;
    SInt32 size;
} CIRStreamBlock;

static void CIRStream_BeginWrite(Boolean global);
static CIRStreamTable* CIRStream_EndWrite(void);
static void CIRStream_BeginRead(CIRStreamBlock* block);

static UInt32 CIRStream_NumLabels; // 0x609228: labels numbered (writer) or read (reader)
static CLabel** CIRStream_Labels; // 0x60922C: the reader's labels by number
static CIRStreamLabelRef* CIRStream_LabelRefs; // 0x609230
CIRStreamRef* CIRStream_Refs; // 0x63A890
UInt32 CIRStream_NumRefs; // 0x63BAA4
CIRStreamTable* CIRStream_ReadTable; // 0x63A6E8

// 0x4B48E0: the reader ended where the block does, and every label read has its statement
void CIRStream_CheckRead(CIRStreamBlock* block, char* p) {
    UInt32 i;

    CError_ASSERT(395, p == block->data + block->size);
    for (i = 0; i < CIRStream_NumLabels; i++) {
        CError_ASSERT(402, CIRStream_Labels[i] && CIRStream_Labels[i]->stmt);
    }
}

// 0x4B4950
void CIRStream_WriteLabel(CLabel* label) {
    CIRStreamLabelRef* ref;

    for (ref = CIRStream_LabelRefs;; ref = ref->next) {
        if (!ref) {
            ref = lalloc(sizeof(CIRStreamLabelRef));
            ref->next = CIRStream_LabelRefs;
            ref->label = label;
            ref->id = CIRStream_NumLabels++;
            CIRStream_LabelRefs = ref;
            break;
        }
        if (ref->label == label) {
            break;
        }
    }
    CIRStream_WriteUInt32(ref->id);
}

// 0x4B49B0: a label read first is made then
char* CIRStream_ReadLabel(char* p, CLabel** label) {
    UInt32 id;
    CLabel* lab;

    p = CIRStream_ReadUInt32(p, &id);
    CError_ASSERT(443, id < CIRStream_NumLabels);
    if (!CIRStream_Labels[id]) {
        lab = newlabel();
        lab->next = Labels;
        Labels = lab;
        CIRStream_Labels[id] = lab;
    }
    *label = CIRStream_Labels[id];
    return p;
}

// 0x4B4A40: kind 8, never NULL
void CIRStream_WriteRef8(void* ptr) {
    CIRStreamRef* ref;

    for (ref = CIRStream_Refs;; ref = ref->next) {
        if (!ref) {
            ref = lalloc(sizeof(CIRStreamRef));
            ref->next = CIRStream_Refs;
            ref->id = CIRStream_NumRefs++;
            ref->kind = 8;
            ref->ptr = ptr;
            CIRStream_Refs = ref;
            break;
        }
        if (ref->ptr == ptr && ref->kind == 8) {
            break;
        }
    }
    CIRStream_WriteUInt32(ref->id);
}

// 0x4B4AB0
char* CIRStream_ReadRef8(char* p, void** ptr) {
    UInt32 id;

    p = CIRStream_ReadUInt32(p, &id);
    CError_ASSERT(
        495, id <= CIRStream_ReadTable->numRefs && CIRStream_ReadTable->refs[id].kind == 8
    );
    *ptr = CIRStream_ReadTable->refs[id].ptr;
    return p;
}

// 0x4B4B10: kind 2
void CIRStream_WriteRef2(void* ptr) {
    CIRStreamRef* ref;

    if (!ptr) {
        CIRStream_WriteUInt32(-1);
        return;
    }
    for (ref = CIRStream_Refs;; ref = ref->next) {
        if (!ref) {
            ref = lalloc(sizeof(CIRStreamRef));
            ref->next = CIRStream_Refs;
            ref->id = CIRStream_NumRefs++;
            ref->kind = 2;
            ref->ptr = ptr;
            CIRStream_Refs = ref;
            break;
        }
        if (ref->ptr == ptr && ref->kind == 2) {
            break;
        }
    }
    CIRStream_WriteUInt32(ref->id);
}

// 0x4B4B90
char* CIRStream_ReadRef2(char* p, void** ptr) {
    UInt32 id;

    p = CIRStream_ReadUInt32(p, &id);
    if (id != (UInt32)-1) {
        CError_ASSERT(
            549, id <= CIRStream_ReadTable->numRefs && CIRStream_ReadTable->refs[id].kind == 2
        );
        *ptr = CIRStream_ReadTable->refs[id].ptr;
    } else {
        *ptr = NULL;
    }
    return p;
}

// 0x4B4C00: a kind 2 reference and the 8 bytes after it
void CIRStream_WriteRef2Pair(CIRStreamRefPair* pair, Boolean withRef) {
    if (withRef) {
        CIRStream_WriteRef2(pair->ptr);
    }
    CIRStream_WriteData(&pair->data, 8);
}

// 0x4B4C30
char* CIRStream_ReadRef2Pair(char* p, CIRStreamRefPair* pair, Boolean withRef) {
    if (withRef) {
        p = CIRStream_ReadRef2(p, &pair->ptr);
    }
    return CIRStream_ReadData(p, &pair->data, 8);
}

// 0x4B4C60: kind 4
void CIRStream_WriteRef4(void* ptr) {
    CIRStreamRef* ref;

    if (!ptr) {
        CIRStream_WriteUInt32(-1);
        return;
    }
    for (ref = CIRStream_Refs;; ref = ref->next) {
        if (!ref) {
            ref = lalloc(sizeof(CIRStreamRef));
            ref->next = CIRStream_Refs;
            ref->id = CIRStream_NumRefs++;
            ref->kind = 4;
            ref->ptr = ptr;
            CIRStream_Refs = ref;
            break;
        }
        if (ref->ptr == ptr && ref->kind == 4) {
            break;
        }
    }
    CIRStream_WriteUInt32(ref->id);
}

// 0x4B4CE0
char* CIRStream_ReadRef4(char* p, void** ptr) {
    UInt32 id;

    p = CIRStream_ReadUInt32(p, &id);
    if (id != (UInt32)-1) {
        CError_ASSERT(
            629, id <= CIRStream_ReadTable->numRefs && CIRStream_ReadTable->refs[id].kind == 4
        );
        *ptr = CIRStream_ReadTable->refs[id].ptr;
    } else {
        *ptr = NULL;
    }
    return p;
}

// 0x4B4D50: kind 5, a copy of a name space object list
void CIRStream_WriteRef5(NameSpaceObjectList* list) {
    CIRStreamRef* ref;

    if (!list) {
        CIRStream_WriteUInt32(-1);
        return;
    }
    ref = lalloc(sizeof(CIRStreamRef));
    ref->next = CIRStream_Refs;
    ref->id = CIRStream_NumRefs++;
    ref->kind = 5;
    ref->ptr = CScope_CopyNameSpaceObjectList(list, TRUE);
    CIRStream_Refs = ref;
    CIRStream_WriteUInt32(ref->id);
}

// 0x4B4DB0
char* CIRStream_ReadRef5(char* p, void** ptr) {
    UInt32 id;

    p = CIRStream_ReadUInt32(p, &id);
    if (id != (UInt32)-1) {
        CError_ASSERT(
            672, id <= CIRStream_ReadTable->numRefs && CIRStream_ReadTable->refs[id].kind == 5
        );
        *ptr = CIRStream_ReadTable->refs[id].ptr;
    } else {
        *ptr = NULL;
    }
    return p;
}

// 0x4B4E20: kind 6, a copy made by 0x4BAB30
void CIRStream_WriteRef6(void* ptr) {
    CIRStreamRef* ref;

    if (!ptr) {
        CIRStream_WriteUInt32(-1);
        return;
    }
    ref = lalloc(sizeof(CIRStreamRef));
    ref->next = CIRStream_Refs;
    ref->id = CIRStream_NumRefs++;
    ref->kind = 6;
    ref->ptr = CIRStream_Copy6(ptr);
    CIRStream_Refs = ref;
    CIRStream_WriteUInt32(ref->id);
}

// 0x4B4E80
char* CIRStream_ReadRef6(char* p, void** ptr) {
    UInt32 id;

    p = CIRStream_ReadUInt32(p, &id);
    if (id != (UInt32)-1) {
        CError_ASSERT(
            716, id <= CIRStream_ReadTable->numRefs && CIRStream_ReadTable->refs[id].kind == 6
        );
        *ptr = CIRStream_ReadTable->refs[id].ptr;
    } else {
        *ptr = NULL;
    }
    return p;
}

// 0x4B4EF0: kind 7, a copy made by 0x4B2570
void CIRStream_WriteRef7(void* ptr) {
    CIRStreamRef* ref;

    if (!ptr) {
        CIRStream_WriteUInt32(-1);
        return;
    }
    ref = lalloc(sizeof(CIRStreamRef));
    ref->next = CIRStream_Refs;
    ref->id = CIRStream_NumRefs++;
    ref->kind = 7;
    ref->ptr = CIRStream_Copy7(ptr);
    CIRStream_Refs = ref;
    CIRStream_WriteUInt32(ref->id);
}

// 0x4B4F50
char* CIRStream_ReadRef7(char* p, void** ptr) {
    UInt32 id;

    p = CIRStream_ReadUInt32(p, &id);
    if (id != (UInt32)-1) {
        CError_ASSERT(
            760, id <= CIRStream_ReadTable->numRefs && CIRStream_ReadTable->refs[id].kind == 7
        );
        *ptr = CIRStream_ReadTable->refs[id].ptr;
    } else {
        *ptr = NULL;
    }
    return p;
}

// 0x4B4FC0
void CIRStream_WriteLookup(CIRStreamLookup* lk) {
    CIRStream_WriteRef5(lk->list);
    CIRStream_WriteType(lk->type1);
    CIRStream_WriteType(lk->type2);
    CIRStream_WriteRef6(lk->x0C);
    CIRStream_WriteRef4(lk->x10);
    CIRStream_WriteExpr(lk->x14, &stvoid);
    CIRStream_WriteByte(lk->x18);
    CIRStream_WriteByte(lk->x19);
    CIRStream_WriteByte(lk->bit0);
    CIRStream_WriteByte(lk->bit1);
    CIRStream_WriteByte(lk->bit2);
}

// 0x4B5050
char* CIRStream_ReadLookup(char* p, CIRStreamLookup* lk) {
    p = CIRStream_ReadRef5(p, (void**)&lk->list);
    p = CIRStream_ReadType(p, &lk->type1);
    p = CIRStream_ReadType(p, &lk->type2);
    p = CIRStream_ReadRef6(p, &lk->x0C);
    p = CIRStream_ReadRef4(p, &lk->x10);
    p = CIRStream_ReadExpr(p, &stvoid, &lk->x14);
    lk->x18 = p[0];
    lk->x19 = p[1];
    lk->bit0 = p[2];
    lk->bit1 = p[3];
    lk->bit2 = p[4];
    return p + 5;
}

// the reader's locals by number (0x60921C, 0x609220) and the writer's (0x609224)
typedef struct CIRStreamLocalRef {
    struct CIRStreamLocalRef* next;
    Object* object;
    UInt32 id;
} CIRStreamLocalRef;

static UInt32 CIRStream_NumLocals;
static Object** CIRStream_Locals;
static CIRStreamLocalRef* CIRStream_LocalRefs;

// 0x4B5100: an object: 0 NULL, 1 a reference (kind 1, counted), 2 a local by number
void CIRStream_WriteObject(Object* obj, Boolean use, Boolean mark) {
    CIRStreamRef* ref;
    CIRStreamLocalRef* local;

    if (!obj) {
        CIRStream_WriteByte(0);
        return;
    }
    switch (obj->datatype) {
        case DDATA:
        case DABSOLUTE:
        case DFUNC:
        case DVFUNC:
        case DINLINEFUNC:
            CIRStream_WriteByte(1);
            for (ref = CIRStream_Refs;; ref = ref->next) {
                if (!ref) {
                    ref = lalloc(sizeof(CIRStreamRef));
                    memclrw(ref, sizeof(CIRStreamRef));
                    ref->next = CIRStream_Refs;
                    ref->id = CIRStream_NumRefs++;
                    ref->kind = 1;
                    ref->ptr = obj;
                    CIRStream_Refs = ref;
                    break;
                }
                if (ref->ptr == obj && ref->kind == 1) {
                    break;
                }
            }
            if (use && ref->uses != 0xFFFF) {
                ref->uses++;
            }
            if (mark) {
                ref->flags |= 1;
            }
            CIRStream_WriteUInt32(ref->id);
            break;
        case DLOCAL:
            CIRStream_WriteByte(2);
            for (local = CIRStream_LocalRefs;; local = local->next) {
                CError_ASSERT(865, local);
                if (local->object == obj) {
                    break;
                }
            }
            CIRStream_WriteUInt32(local->id);
            break;
        default:
            CError_FATAL(875);
    }
}

// 0x4B5210
char* CIRStream_ReadObject(char* p, Object** obj) {
    UInt32 id;

    switch (*p++) {
        case 0:
            *obj = NULL;
            break;
        case 1:
            p = CIRStream_ReadUInt32(p, &id);
            CError_ASSERT(
                897, id <= CIRStream_ReadTable->numRefs && CIRStream_ReadTable->refs[id].kind == 1
            );
            *obj = CIRStream_ReadTable->refs[id].ptr;
            break;
        case 2:
            p = CIRStream_ReadUInt32(p, &id);
            CError_ASSERT(903, id < CIRStream_NumLocals && CIRStream_Locals[id]);
            *obj = CIRStream_Locals[id];
            break;
        default:
            CError_FATAL(908);
    }
    return p;
}

// 0x4B52F0: expressions up to CIRSTREAM_END
void CIRStream_WriteExprList(ENodeList* list) {
    for (; list; list = list->next) {
        CIRStream_WriteExpr(list->node, TYPE(&stsignedint));
    }
    CIRStream_WriteByte(CIRSTREAM_END);
}

// 0x4B5320
char* CIRStream_ReadExprList(char* p, ENodeList** list) {
    for (;;) {
        if (*p == CIRSTREAM_END) {
            return p + 1;
        }
        *list = lalloc(sizeof(ENodeList));
        (*list)->next = NULL;
        p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &(*list)->node);
        list = &(*list)->next;
    }
}

// 0x4B5370
void CIRStream_WriteRange(CIRStreamRange* range) {
    if (!range) {
        CIRStream_WriteByte(0);
        return;
    }
    CIRStream_WriteByte(1);
    CIRStream_WriteExpr(range->lo, TYPE(&stsignedint));
    CIRStream_WriteExpr(range->hi, TYPE(&stsignedint));
    CIRStream_WriteRef4(range->x8);
}

// 0x4B53C0
char* CIRStream_ReadRange(char* p, CIRStreamRange** range) {
    CIRStreamRange* r;

    if (*p++ == 0) {
        r = NULL;
    } else {
        r = lalloc(sizeof(CIRStreamRange));
        memclrw(r, sizeof(CIRStreamRange));
        p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &r->lo);
        p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &r->hi);
        p = CIRStream_ReadRef4(p, &r->x8);
    }
    *range = r;
    return p;
}

// 0x4B5430
void CIRStream_WriteInitTree(CIRStreamInitTree* tree) {
    if (!tree) {
        CIRStream_WriteByte(0);
        return;
    }
    CIRStream_WriteByte(1);
    CIRStream_WriteInitTree(tree->left);
    CIRStream_WriteInitTree(tree->right);
    CIRStream_WriteExpr(tree->expr, TYPE(&stsignedint));
    CIRStream_WriteRange(tree->range);
    CIRStream_WriteRef2Pair(&tree->pair, TRUE);
}

// 0x4B5490
char* CIRStream_ReadInitTree(char* p, CIRStreamInitTree** tree) {
    CIRStreamInitTree* t;

    if (*p++ == 0) {
        t = NULL;
    } else {
        t = lalloc(sizeof(CIRStreamInitTree));
        memclrw(t, sizeof(CIRStreamInitTree));
        p = CIRStream_ReadInitTree(p, &t->left);
        p = CIRStream_ReadInitTree(p, &t->right);
        p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &t->expr);
        p = CIRStream_ReadRange(p, &t->range);
        p = CIRStream_ReadRef2Pair(p, &t->pair, TRUE);
    }
    *tree = t;
    return p;
}

// 0x4B5510: -1 NULL, else the kind: 0 an expression, 1 an expression list, 2 a tree
void CIRStream_WriteInit(CIRStreamInit* init) {
    if (!init) {
        CIRStream_WriteByte(-1);
        return;
    }
    CIRStream_WriteByte(init->kind);
    switch (init->kind) {
        case 0:
            CIRStream_WriteExpr(init->u.expr, TYPE(&stsignedint));
            break;
        case 1:
            CIRStream_WriteExprList(init->u.list);
            break;
        case 2:
            CIRStream_WriteInitTree(init->u.tree);
            break;
        default:
            CError_FATAL(1130);
    }
}

// 0x4B5580
char* CIRStream_ReadInit(char* p, CIRStreamInit** init) {
    CIRStreamInit* in;

    switch (*p++) {
        case -1:
            *init = NULL;
            break;
        case 0:
            in = lalloc(sizeof(CIRStreamInit));
            memclrw(in, sizeof(CIRStreamInit));
            *init = in;
            in->kind = 0;
            p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &in->u.expr);
            break;
        case 1:
            in = lalloc(sizeof(CIRStreamInit));
            memclrw(in, sizeof(CIRStreamInit));
            *init = in;
            in->kind = 1;
            p = CIRStream_ReadExprList(p, &in->u.list);
            break;
        case 2:
            in = lalloc(sizeof(CIRStreamInit));
            memclrw(in, sizeof(CIRStreamInit));
            *init = in;
            in->kind = 2;
            p = CIRStream_ReadInitTree(p, &in->u.tree);
            break;
        default:
            CError_FATAL(1172);
    }
    return p;
}

// 0x4B5650: each element's two flags, its value and its type, then -1
void CIRStream_WriteInitList(CIRStreamInitList* list) {
    for (;; list = list->next) {
        if (!list) {
            CIRStream_WriteByte(-1);
            return;
        }
        CIRStream_WriteByte(list->isRef);
        CIRStream_WriteByte(list->isExpr);
        if (list->isExpr) {
            CIRStream_WriteExpr(list->value.expr, TYPE(&stsignedint));
        } else {
            CIRStream_WriteExprList(list->value.list);
        }
        if (list->isRef) {
            CIRStream_WriteRef8(list->type);
        } else {
            CIRStream_WriteType(list->type);
        }
    }
}

// 0x4B56C0
char* CIRStream_ReadInitList(char* p, CIRStreamInitList** list) {
    CIRStreamInitList* elem;

    for (;;) {
        if (*p == (char)0xFF) {
            *list = NULL;
            return p + 1;
        }
        elem = lalloc(sizeof(CIRStreamInitList));
        memclrw(elem, sizeof(CIRStreamInitList));
        elem->isRef = p[0];
        elem->isExpr = p[1];
        if (elem->isExpr) {
            p = CIRStream_ReadExpr(p + 2, TYPE(&stsignedint), &elem->value.expr);
        } else {
            p = CIRStream_ReadExprList(p + 2, &elem->value.list);
        }
        if (elem->isRef) {
            p = CIRStream_ReadRef8(p, (void**)&elem->type);
        } else {
            p = CIRStream_ReadType(p, &elem->type);
        }
        *list = elem;
        list = &elem->next;
    }
}

// 0x4B5760: objects with two numbers each, then -1
void CIRStream_WriteObjectList(CIRStreamObjectList* list) {
    for (;; list = list->next) {
        if (!list) {
            CIRStream_WriteByte(-1);
            return;
        }
        CIRStream_WriteObject(list->object, FALSE, TRUE);
        CIRStream_WriteSInt32(list->x8);
        CIRStream_WriteSInt32(list->xC);
    }
}

// 0x4B57A0
char* CIRStream_ReadObjectList(char* p, CIRStreamObjectList** list) {
    CIRStreamObjectList* elem;

    for (;;) {
        if (*p == (char)0xFF) {
            *list = NULL;
            return p + 1;
        }
        elem = lalloc(sizeof(CIRStreamObjectList));
        memclrw(elem, sizeof(CIRStreamObjectList));
        p = CIRStream_ReadObject(p, &elem->object);
        p = CIRStream_ReadSInt32(p, &elem->x8);
        p = CIRStream_ReadSInt32(p, &elem->xC);
        *list = elem;
        list = &elem->next;
    }
}

// 0x4B5810: names, each with a flag and an optional reference pair, then -1
void CIRStream_WriteNameList(CIRStreamNameList* list) {
    for (;; list = list->next) {
        if (!list) {
            CIRStream_WriteByte(-1);
            return;
        }
        CIRStream_WriteString(list->name);
        if (list->pair) {
            CIRStream_WriteByte(1);
            CIRStream_WriteRef2Pair(list->pair, TRUE);
        } else {
            CIRStream_WriteByte(0);
        }
    }
}

// 0x4B5860
char* CIRStream_ReadNameList(char* p, CIRStreamNameList** list) {
    CIRStreamNameList* elem;

    for (;;) {
        if (*p == (char)0xFF) {
            *list = NULL;
            return p + 1;
        }
        elem = lalloc(sizeof(CIRStreamNameList));
        memclrw(elem, sizeof(CIRStreamNameList));
        p = CIRStream_ReadString(p, &elem->name, TRUE);
        if (*p++) {
            elem->pair = lalloc(sizeof(CIRStreamRefPair));
            p = CIRStream_ReadRef2Pair(p, elem->pair, TRUE);
        }
        *list = elem;
        list = &elem->next;
    }
}

// 0x4B58E0: asm operands, each with its constraint, expression, object and optional pair, then -1
void CIRStream_WriteAsmOperands(CIRStreamAsmOperand* op) {
    for (;; op = op->next) {
        if (!op) {
            CIRStream_WriteByte(-1);
            return;
        }
        CIRStream_WriteString(op->constraint);
        CIRStream_WriteExpr(op->expr, TYPE(&stsignedint));
        CIRStream_WriteRef4(op->x0C);
        if (op->pair) {
            CIRStream_WriteByte(1);
            CIRStream_WriteRef2Pair(op->pair, TRUE);
        } else {
            CIRStream_WriteByte(0);
        }
    }
}

// 0x4B5940
char* CIRStream_ReadAsmOperands(char* p, CIRStreamAsmOperand** list) {
    CIRStreamAsmOperand* op;

    for (;;) {
        if (*p == (char)0xFF) {
            *list = NULL;
            return p + 1;
        }
        op = lalloc(sizeof(CIRStreamAsmOperand));
        memclrw(op, sizeof(CIRStreamAsmOperand));
        p = CIRStream_ReadString(p, &op->constraint, TRUE);
        p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &op->expr);
        p = CIRStream_ReadRef4(p, &op->x0C);
        if (*p++) {
            op->pair = lalloc(sizeof(CIRStreamRefPair));
            p = CIRStream_ReadRef2Pair(p, op->pair, TRUE);
        }
        *list = op;
        list = &op->next;
    }
}

// 0x4B59E0: an asm statement: its text, outputs, inputs, clobbers, a flag and an optional pair
void CIRStream_WriteAsm(CIRStreamAsm* as) {
    CIRStream_WriteString(as->text);
    CIRStream_WriteAsmOperands(as->outputs);
    CIRStream_WriteAsmOperands(as->inputs);
    CIRStream_WriteNameList(as->clobbers);
    CIRStream_WriteByte(as->x10);
    if (as->pair) {
        CIRStream_WriteByte(1);
        CIRStream_WriteRef2Pair(as->pair, TRUE);
    } else {
        CIRStream_WriteByte(0);
    }
}

// 0x4B5A40
char* CIRStream_ReadAsm(char* p, CIRStreamAsm* as) {
    p = CIRStream_ReadString(p, &as->text, TRUE);
    p = CIRStream_ReadAsmOperands(p, &as->outputs);
    p = CIRStream_ReadAsmOperands(p, &as->inputs);
    p = CIRStream_ReadNameList(p, &as->clobbers);
    as->x10 = *p++;
    if (*p++) {
        as->pair = lalloc(sizeof(CIRStreamRefPair));
        p = CIRStream_ReadRef2Pair(p, as->pair, TRUE);
    }
    return p;
}

// 0x4B5AC0: a template-dependent expression's kind and operands
void CIRStream_WriteTemplDep(ENode* expr) {
    CIRStream_WriteByte(expr->data.templdep.subtype);
    switch (expr->data.templdep.subtype) {
        case 0:
            CIRStream_WriteUInt16(CIRSTREAM_DATA(expr)->templdep.param.index);
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->templdep.param.x2);
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->templdep.param.x3);
            break;
        case 3:
            CIRStream_WriteType(CIRSTREAM_DATA(expr)->templdep.qual.type);
            CIRStream_WriteRef4(CIRSTREAM_DATA(expr)->templdep.qual.name);
            break;
        case 4:
            CIRStream_WriteType(CIRSTREAM_DATA(expr)->templdep.qual.type);
            CIRStream_WriteRef4(CIRSTREAM_DATA(expr)->templdep.qual.name);
            CIRStream_WriteRef6(CIRSTREAM_DATA(expr)->templdep.qual.templargs);
            break;
        case 5:
            CIRStream_WriteLookup(&CIRSTREAM_DATA(expr)->templdep.lookup);
            break;
        case 1:
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->templdep.typeop.kind);
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->templdep.typeop.isexpr);
            if (CIRSTREAM_DATA(expr)->templdep.typeop.isexpr) {
                CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->templdep.typeop.operand, &stvoid);
            } else {
                CIRStream_WriteType(CIRSTREAM_DATA(expr)->templdep.typeop.operand);
                CIRStream_WriteUInt32(CIRSTREAM_DATA(expr)->templdep.typeop.qual);
            }
            break;
        case 2:
            CIRStream_WriteExprList(CIRSTREAM_DATA(expr)->templdep.cast.args);
            CIRStream_WriteType(CIRSTREAM_DATA(expr)->templdep.cast.type);
            CIRStream_WriteUInt32(CIRSTREAM_DATA(expr)->templdep.cast.qual);
            break;
        case 6:
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->templdep.sourceref.expr, &stvoid);
            CIRStream_WriteRef2Pair(&CIRSTREAM_DATA(expr)->templdep.sourceref.token, TRUE);
            break;
        case 9:
        case 10:
        case 11:
        case 21:
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->templdep.monadic, expr->rtype);
            break;
        case 7:
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->templdep.funccall.func, &stvoid);
            CIRStream_WriteExprList(CIRSTREAM_DATA(expr)->templdep.funccall.args);
            break;
        case 12:
            CIRStream_WriteType(CIRSTREAM_DATA(expr)->templdep.x12.type);
            CIRStream_WriteUInt32(CIRSTREAM_DATA(expr)->templdep.x12.qual);
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->templdep.x12.x8, TYPE(&stsignedint));
            CIRStream_WriteExprList(CIRSTREAM_DATA(expr)->templdep.x12.xC);
            CIRStream_WriteExprList(CIRSTREAM_DATA(expr)->templdep.x12.x10);
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->templdep.x12.x14);
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->templdep.x12.x15);
            break;
        case 13:
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->templdep.x13.expr, &stvoid);
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->templdep.x13.x4);
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->templdep.x13.x5);
            break;
        case 14:
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->templdep.diadic.left, TYPE(&stsignedint));
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->templdep.diadic.right, TYPE(&stsignedint));
            break;
        case 15:
        case 16:
        case 17:
        case 18:
        case 19:
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->templdep.typedexpr.expr, TYPE(&stsignedint));
            CIRStream_WriteType(CIRSTREAM_DATA(expr)->templdep.typedexpr.type);
            CIRStream_WriteUInt32(CIRSTREAM_DATA(expr)->templdep.typedexpr.qual);
            break;
        case 20:
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->templdep.x20.expr, TYPE(&stsignedint));
            CIRStream_WriteRef7(CIRSTREAM_DATA(expr)->templdep.x20.x4);
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->templdep.x20.x8);
            break;
        case 8:
        case 25:
            CIRStream_WriteObject(CIRSTREAM_DATA(expr)->templdep.obj, FALSE, TRUE);
            break;
        case 22:
            CIRStream_WriteObject(CIRSTREAM_DATA(expr)->templdep.objs.obj1, FALSE, TRUE);
            CIRStream_WriteObject(CIRSTREAM_DATA(expr)->templdep.objs.obj2, FALSE, TRUE);
            break;
        case 23:
        case 24:
            CIRStream_WriteObject(CIRSTREAM_DATA(expr)->templdep.objinit.obj, FALSE, TRUE);
            CIRStream_WriteInit(CIRSTREAM_DATA(expr)->templdep.objinit.init);
            break;
        case 26:
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->templdep.x26.expr, TYPE(&stsignedint));
            CIRStream_WriteRef4(CIRSTREAM_DATA(expr)->templdep.x26.x4);
            break;
        case 27:
            CIRStream_WriteRef7(CIRSTREAM_DATA(expr)->templdep.x27);
            break;
        default:
            CError_FATAL(1602);
    }
}

// 0x4B5D70
char* CIRStream_ReadTemplDep(char* p, ENode* expr) {
    expr->data.templdep.subtype = *p++;
    switch (expr->data.templdep.subtype) {
        case 0:
            p = CIRStream_ReadUInt16(p, &CIRSTREAM_DATA(expr)->templdep.param.index);
            CIRSTREAM_DATA(expr)->templdep.param.x2 = p[0];
            CIRSTREAM_DATA(expr)->templdep.param.x3 = p[1];
            p += 2;
            break;
        case 3:
            p = CIRStream_ReadType(p, &CIRSTREAM_DATA(expr)->templdep.qual.type);
            p = CIRStream_ReadRef4(p, &CIRSTREAM_DATA(expr)->templdep.qual.name);
            break;
        case 4:
            p = CIRStream_ReadType(p, &CIRSTREAM_DATA(expr)->templdep.qual.type);
            p = CIRStream_ReadRef4(p, &CIRSTREAM_DATA(expr)->templdep.qual.name);
            p = CIRStream_ReadRef6(p, &CIRSTREAM_DATA(expr)->templdep.qual.templargs);
            break;
        case 5:
            p = CIRStream_ReadLookup(p, &CIRSTREAM_DATA(expr)->templdep.lookup);
            break;
        case 1:
            CIRSTREAM_DATA(expr)->templdep.typeop.kind = p[0];
            CIRSTREAM_DATA(expr)->templdep.typeop.isexpr = p[1];
            if (CIRSTREAM_DATA(expr)->templdep.typeop.isexpr) {
                p = CIRStream_ReadExpr(
                    p + 2, &stvoid, (ENode**)&CIRSTREAM_DATA(expr)->templdep.typeop.operand
                );
            } else {
                p = CIRStream_ReadType(
                    p + 2, (Type**)&CIRSTREAM_DATA(expr)->templdep.typeop.operand
                );
                p = CIRStream_ReadUInt32(p, &CIRSTREAM_DATA(expr)->templdep.typeop.qual);
            }
            break;
        case 2:
            p = CIRStream_ReadExprList(p, &CIRSTREAM_DATA(expr)->templdep.cast.args);
            p = CIRStream_ReadType(p, &CIRSTREAM_DATA(expr)->templdep.cast.type);
            p = CIRStream_ReadUInt32(p, &CIRSTREAM_DATA(expr)->templdep.cast.qual);
            break;
        case 6:
            p = CIRStream_ReadExpr(p, &stvoid, &CIRSTREAM_DATA(expr)->templdep.sourceref.expr);
            p = CIRStream_ReadRef2Pair(p, &CIRSTREAM_DATA(expr)->templdep.sourceref.token, TRUE);
            break;
        case 9:
        case 10:
        case 11:
        case 21:
            p = CIRStream_ReadExpr(p, expr->rtype, &CIRSTREAM_DATA(expr)->templdep.monadic);
            break;
        case 7:
            p = CIRStream_ReadExpr(p, &stvoid, &CIRSTREAM_DATA(expr)->templdep.funccall.func);
            p = CIRStream_ReadExprList(p, &CIRSTREAM_DATA(expr)->templdep.funccall.args);
            break;
        case 12:
            p = CIRStream_ReadType(p, &CIRSTREAM_DATA(expr)->templdep.x12.type);
            p = CIRStream_ReadUInt32(p, &CIRSTREAM_DATA(expr)->templdep.x12.qual);
            p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &CIRSTREAM_DATA(expr)->templdep.x12.x8);
            p = CIRStream_ReadExprList(p, &CIRSTREAM_DATA(expr)->templdep.x12.xC);
            p = CIRStream_ReadExprList(p, &CIRSTREAM_DATA(expr)->templdep.x12.x10);
            CIRSTREAM_DATA(expr)->templdep.x12.x14 = p[0];
            CIRSTREAM_DATA(expr)->templdep.x12.x15 = p[1];
            p += 2;
            break;
        case 13:
            p = CIRStream_ReadExpr(p, &stvoid, &CIRSTREAM_DATA(expr)->templdep.x13.expr);
            CIRSTREAM_DATA(expr)->templdep.x13.x4 = p[0];
            CIRSTREAM_DATA(expr)->templdep.x13.x5 = p[1];
            p += 2;
            break;
        case 14:
            p = CIRStream_ReadExpr(
                p, TYPE(&stsignedint), &CIRSTREAM_DATA(expr)->templdep.diadic.left
            );
            p = CIRStream_ReadExpr(
                p, TYPE(&stsignedint), &CIRSTREAM_DATA(expr)->templdep.diadic.right
            );
            break;
        case 15:
        case 16:
        case 17:
        case 18:
        case 19:
            p = CIRStream_ReadExpr(
                p, TYPE(&stsignedint), &CIRSTREAM_DATA(expr)->templdep.typedexpr.expr
            );
            p = CIRStream_ReadType(p, &CIRSTREAM_DATA(expr)->templdep.typedexpr.type);
            p = CIRStream_ReadUInt32(p, &CIRSTREAM_DATA(expr)->templdep.typedexpr.qual);
            break;
        case 20:
            p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &CIRSTREAM_DATA(expr)->templdep.x20.expr);
            p = CIRStream_ReadRef7(p, &CIRSTREAM_DATA(expr)->templdep.x20.x4);
            CIRSTREAM_DATA(expr)->templdep.x20.x8 = *p++;
            break;
        case 8:
        case 25:
            p = CIRStream_ReadObject(p, &CIRSTREAM_DATA(expr)->templdep.obj);
            break;
        case 22:
            p = CIRStream_ReadObject(p, &CIRSTREAM_DATA(expr)->templdep.objs.obj1);
            p = CIRStream_ReadObject(p, &CIRSTREAM_DATA(expr)->templdep.objs.obj2);
            break;
        case 23:
        case 24:
            p = CIRStream_ReadObject(p, &CIRSTREAM_DATA(expr)->templdep.objinit.obj);
            p = CIRStream_ReadInit(p, &CIRSTREAM_DATA(expr)->templdep.objinit.init);
            break;
        case 26:
            p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &CIRSTREAM_DATA(expr)->templdep.x26.expr);
            p = CIRStream_ReadRef4(p, &CIRSTREAM_DATA(expr)->templdep.x26.x4);
            break;
        case 27:
            p = CIRStream_ReadRef7(p, &CIRSTREAM_DATA(expr)->templdep.x27);
            break;
        default:
            CError_FATAL(1738);
    }
    return p;
}

static void CIRStream_WriteExprHeader(ENode* expr, Type* type);

// 0x4B60A0: an expression, or CIRSTREAM_END for NULL. type is what the context implies: an
// expression of that type does not repeat it.
void CIRStream_WriteExpr(ENode* expr, Type* type) {
    ENode* inner;

    if (!expr) {
        CIRStream_WriteByte(CIRSTREAM_END);
        return;
    }
    CIRStream_WriteExprHeader(expr, type);
    switch (expr->type) {
        case EINDIRECT:
            inner = expr->data.monadic;
            if (inner->type == EOBJREF) {
                if (inner->data.objref->datatype == DALIAS) {
                    CExpr_AliasTransform(expr);
                }
                CIRStream_WriteExprHeader(inner, expr->rtype);
                CIRStream_WriteObject(inner->data.objref, FALSE, TRUE);
                return;
            }
        case EPOSTINC:
        case EPOSTDEC:
        case EPREINC:
        case EPREDEC:
        case EMONMIN:
        case EBINNOT:
        case ELOGNOT:
        case EFORCELOAD:
        case ETYPCON:
        case EBITFIELD:
            CIRStream_WriteExpr(expr->data.monadic, expr->rtype);
            break;
ENODE_CASE_DIADIC_ALL:
        case EMIN:
        case EMAX:
        case EPOINTERSTAR:
        case EDOTSTAR:
            CIRStream_WriteExpr(expr->data.diadic.left, expr->rtype);
            CIRStream_WriteExpr(expr->data.diadic.right, expr->rtype);
            break;
        case EINTCONST:
            CIRStream_WriteData(&expr->data.intval, 8);
            break;
        case EFLOATCONST:
            CIRStream_WriteData(&expr->data.floatval, 8);
            break;
        case ESTRINGCONST:
            CIRStream_WriteSInt32(CIRSTREAM_DATA(expr)->string.size);
            CIRStream_WriteData(
                CIRSTREAM_DATA(expr)->string.data, CIRSTREAM_DATA(expr)->string.size
            );
            CIRStream_WriteSInt32(CIRSTREAM_DATA(expr)->string.inlineid);
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->string.ispascal);
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->string.x25);
            break;
        case ECOND:
            CIRStream_WriteExpr(expr->data.cond.cond, expr->rtype);
            CIRStream_WriteExpr(expr->data.cond.expr1, expr->rtype);
            CIRStream_WriteExpr(expr->data.cond.expr2, expr->rtype);
            break;
        case EFUNCCALL:
        case EFUNCCALLP:
            inner = expr->data.funccall.funcref;
            if (inner->type == EOBJREF) {
                if (inner->data.objref->datatype == DALIAS) {
                    CExpr_AliasTransform(expr);
                }
                CIRStream_WriteExprHeader(inner, expr->rtype);
                CIRStream_WriteObject(inner->data.objref, TRUE, FALSE);
            } else {
                CIRStream_WriteExpr(inner, expr->rtype);
            }
            CIRStream_WriteExprList(expr->data.funccall.args);
            CIRStream_WriteType(TYPE(expr->data.funccall.functype));
            break;
        case ESCOPEBEGIN:
        case ESCOPEEND:
            CIRStream_WriteObject(expr->data.objref, FALSE, FALSE);
            break;
        case EOBJREF:
            CIRStream_WriteObject(expr->data.objref, FALSE, TRUE);
            break;
        case ENULLCHECK:
            CIRStream_WriteExpr(expr->data.nullcheck.nullcheckexpr, expr->rtype);
            CIRStream_WriteExpr(expr->data.nullcheck.condexpr, expr->rtype);
            CIRStream_WriteSInt32(expr->data.nullcheck.precompid);
            break;
        case EPRECOMP:
            CIRStream_WriteSInt32(expr->data.precompid);
            break;
        case ELABEL:
            CIRStream_WriteLabel(expr->data.label);
            break;
        case EINFO:
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->info.expr, expr->rtype);
            CIRStream_WriteByte(CIRSTREAM_DATA(expr)->info.kind);
            break;
        case EGCCASM:
            CIRStream_WriteAsm(&CIRSTREAM_DATA(expr)->gccasm);
            break;
        case EMFPOINTER:
            CIRStream_WriteExpr(expr->data.mfpointer.accessnode, expr->rtype);
            CIRStream_WriteExpr(expr->data.mfpointer.mfpointer, expr->rtype);
            break;
        case ETEMP:
            CIRStream_WriteType(expr->data.temp.type);
            CIRStream_WriteSInt32(expr->data.temp.uniqueid);
            CIRStream_WriteByte(expr->data.temp.needs_dtor);
            break;
        case ENEWEXCEPTION:
        case ENEWEXCEPTIONARRAY:
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->newexception.initexpr, expr->rtype);
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->newexception.tryexpr, expr->rtype);
            CIRStream_WriteExpr(CIRSTREAM_DATA(expr)->newexception.pointertemp, expr->rtype);
            CIRStream_WriteObject(CIRSTREAM_DATA(expr)->newexception.deletefunc, FALSE, TRUE);
            break;
        case EINITTRYCATCH:
            CIRStream_WriteExpr(expr->data.itc.initexpr, expr->rtype);
            CIRStream_WriteExpr(expr->data.itc.tryexpr, expr->rtype);
            CIRStream_WriteExpr(expr->data.itc.catchexpr, expr->rtype);
            CIRStream_WriteExpr(expr->data.itc.result, expr->rtype);
            break;
        case EOBJACCESS:
            CIRStream_WriteLookup(&CIRSTREAM_DATA(expr)->objaccess);
            break;
        case ETEMPLDEP:
            CIRStream_WriteTemplDep(expr);
            break;
        case ECTORINIT:
            CIRStream_WriteInitList(CIRSTREAM_DATA(expr)->ctorinit);
            break;
        case E80:
            CIRStream_WriteSInt32(CIRSTREAM_DATA(expr)->e80.size);
            CIRStream_WriteData(CIRSTREAM_DATA(expr)->e80.data, CIRSTREAM_DATA(expr)->e80.size);
            CIRStream_WriteObjectList(CIRSTREAM_DATA(expr)->e80.objects);
            break;
        case ELOCOBJ:
        case EARGOBJ:
        case ESETCONST:
        case ESTMT:
            CError_FATAL(1975);
        default:
            CError_FATAL(1978);
    }
}

// 0x4B63D0: the kind, the cost, the flags and the type; the kind's high bit says the type is the
// one the context implies
static void CIRStream_WriteExprHeader(ENode* expr, Type* type) {
    if (expr->type == EOBJREF && expr->data.objref->datatype == DALIAS) {
        CExpr_AliasTransform(expr);
    }
    if (expr->rtype != type) {
        CIRStream_WriteByte(expr->type);
        CIRStream_WriteByte(expr->cost);
        CIRStream_WriteUInt32(ENode_GetFlags(expr));
        CIRStream_WriteType(expr->rtype);
    } else {
        CIRStream_WriteByte(expr->type | 0x80);
        CIRStream_WriteByte(expr->cost);
        CIRStream_WriteUInt32(ENode_GetFlags(expr));
    }
}

// 0x4B6450
char* CIRStream_ReadExpr(char* p, Type* type, ENode** pexpr) {
    ENode* expr;
    UInt8 kind;
    UInt32 flags;

    if (*p == CIRSTREAM_END) {
        *pexpr = NULL;
        return p + 1;
    }
    expr = lalloc(sizeof(ENode));
    memclrw(expr, sizeof(ENode));
    *pexpr = expr;
    expr->type = p[0];
    expr->cost = p[1];
    p = CIRStream_ReadUInt32(p + 2, &flags);
    ENode_AddFlags(expr, flags);
    kind = expr->type;
    if (kind & 0x80) {
        expr->type = kind & 0x7F;
        expr->rtype = type;
    } else {
        p = CIRStream_ReadType(p, &expr->rtype);
    }
    switch (expr->type) {
ENODE_CASE_MONADIC:
        p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.monadic);
        break;
ENODE_CASE_DIADIC_ALL:
    case EMIN:
    case EMAX:
    case EPOINTERSTAR:
    case EDOTSTAR:
        p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.diadic.left);
        p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.diadic.right);
        break;
        case EINTCONST:
            p = CIRStream_ReadData(p, &expr->data.intval, 8);
            break;
        case EFLOATCONST:
            p = CIRStream_ReadData(p, &expr->data.floatval, 8);
            break;
        case ESTRINGCONST:
            p = CIRStream_ReadSInt32(p, &CIRSTREAM_DATA(expr)->string.size);
            CIRSTREAM_DATA(expr)->string.data = galloc(CIRSTREAM_DATA(expr)->string.size);
            p = CIRStream_ReadData(
                p, CIRSTREAM_DATA(expr)->string.data, CIRSTREAM_DATA(expr)->string.size
            );
            p = CIRStream_ReadSInt32(p, &CIRSTREAM_DATA(expr)->string.inlineid);
            CIRSTREAM_DATA(expr)->string.ispascal = p[0];
            CIRSTREAM_DATA(expr)->string.x25 = p[1];
            p += 2;
            break;
        case ECOND:
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.cond.cond);
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.cond.expr1);
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.cond.expr2);
            break;
        case EFUNCCALL:
        case EFUNCCALLP:
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.funccall.funcref);
            p = CIRStream_ReadExprList(p, &expr->data.funccall.args);
            p = CIRStream_ReadType(p, (Type**)&expr->data.funccall.functype);
            break;
        case EOBJREF:
        case ESCOPEBEGIN:
        case ESCOPEEND:
            p = CIRStream_ReadObject(p, &expr->data.objref);
            CError_ASSERT(2073, expr->data.objref);
            break;
        case ENULLCHECK:
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.nullcheck.nullcheckexpr);
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.nullcheck.condexpr);
            p = CIRStream_ReadSInt32(p, &expr->data.nullcheck.precompid);
            break;
        case EPRECOMP:
            p = CIRStream_ReadSInt32(p, &expr->data.precompid);
            break;
        case ELABEL:
            p = CIRStream_ReadLabel(p, &expr->data.label);
            break;
        case EINFO:
            p = CIRStream_ReadExpr(p, expr->rtype, &CIRSTREAM_DATA(expr)->info.expr);
            CIRSTREAM_DATA(expr)->info.kind = *p++;
            break;
        case EGCCASM:
            p = CIRStream_ReadAsm(p, &CIRSTREAM_DATA(expr)->gccasm);
            break;
        case EMFPOINTER:
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.mfpointer.accessnode);
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.mfpointer.mfpointer);
            break;
        case ETEMP:
            p = CIRStream_ReadType(p, &expr->data.temp.type);
            p = CIRStream_ReadSInt32(p, &expr->data.temp.uniqueid);
            expr->data.temp.needs_dtor = *p++;
            break;
        case ENEWEXCEPTION:
        case ENEWEXCEPTIONARRAY:
            p = CIRStream_ReadExpr(p, expr->rtype, &CIRSTREAM_DATA(expr)->newexception.initexpr);
            p = CIRStream_ReadExpr(p, expr->rtype, &CIRSTREAM_DATA(expr)->newexception.tryexpr);
            p = CIRStream_ReadExpr(p, expr->rtype, &CIRSTREAM_DATA(expr)->newexception.pointertemp);
            p = CIRStream_ReadObject(p, &CIRSTREAM_DATA(expr)->newexception.deletefunc);
            break;
        case EINITTRYCATCH:
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.itc.initexpr);
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.itc.tryexpr);
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.itc.catchexpr);
            p = CIRStream_ReadExpr(p, expr->rtype, &expr->data.itc.result);
            break;
        case EOBJACCESS:
            p = CIRStream_ReadLookup(p, &CIRSTREAM_DATA(expr)->objaccess);
            break;
        case ETEMPLDEP:
            p = CIRStream_ReadTemplDep(p, expr);
            break;
        case ECTORINIT:
            p = CIRStream_ReadInitList(p, &CIRSTREAM_DATA(expr)->ctorinit);
            break;
        case E80:
            p = CIRStream_ReadSInt32(p, &CIRSTREAM_DATA(expr)->e80.size);
            CIRSTREAM_DATA(expr)->e80.data = galloc(CIRSTREAM_DATA(expr)->e80.size);
            p = CIRStream_ReadData(
                p, CIRSTREAM_DATA(expr)->e80.data, CIRSTREAM_DATA(expr)->e80.size
            );
            p = CIRStream_ReadObjectList(p, &CIRSTREAM_DATA(expr)->e80.objects);
            break;
        case ELOCOBJ:
        case EARGOBJ:
        case ESETCONST:
        case ESTMT:
            CError_FATAL(2167);
        default:
            CError_FATAL(2170);
    }
    return p;
}

// 0x4B6830: an exception action, or EAT_NACTIONS for NULL
void CIRStream_WriteAction(ExceptionAction* act) {
    SInt32 i;

    if (!act) {
        CIRStream_WriteByte(EAT_NACTIONS);
        return;
    }
    CIRStream_WriteByte(act->type);
    switch (act->type) {
        case EAT_DESTROYLOCAL:
            CIRStream_WriteObject(act->data.destroy_local.local, FALSE, FALSE);
            CIRStream_WriteObject(act->data.destroy_local.dtor, FALSE, TRUE);
            break;
        case EAT_DESTROYLOCALCOND:
            CIRStream_WriteObject(act->data.destroy_local_cond.local, FALSE, FALSE);
            CIRStream_WriteObject(act->data.destroy_local_cond.dtor, FALSE, TRUE);
            CIRStream_WriteObject(act->data.destroy_local_cond.cond, FALSE, FALSE);
            break;
        case EAT_DESTROYLOCALOFFSET:
            CIRStream_WriteObject(act->data.destroy_local_offset.local, FALSE, FALSE);
            CIRStream_WriteObject(act->data.destroy_local_offset.dtor, FALSE, TRUE);
            CIRStream_WriteSInt32(act->data.destroy_local_offset.offset);
            break;
        case EAT_DESTROYLOCALPOINTER:
            CIRStream_WriteObject(act->data.destroy_local_pointer.pointer, FALSE, FALSE);
            CIRStream_WriteObject(act->data.destroy_local_pointer.dtor, FALSE, TRUE);
            break;
        case EAT_DESTROYLOCALARRAY:
            CIRStream_WriteObject(act->data.destroy_local_array.localarray, FALSE, FALSE);
            CIRStream_WriteObject(act->data.destroy_local_array.dtor, FALSE, TRUE);
            CIRStream_WriteSInt32(act->data.destroy_local_array.elements);
            CIRStream_WriteSInt32(act->data.destroy_local_array.element_size);
            break;
        case EAT_DESTROYPARTIALARRAY:
            CIRStream_WriteObject(act->data.destroy_partial_array.arraypointer, FALSE, FALSE);
            CIRStream_WriteObject(act->data.destroy_partial_array.arraycounter, FALSE, FALSE);
            CIRStream_WriteObject(act->data.destroy_partial_array.dtor, FALSE, TRUE);
            CIRStream_WriteObject(act->data.destroy_partial_array.element_size, FALSE, FALSE);
            break;
        case EAT_ARM21:
            CIRStream_WriteObject(act->data.arm21.object, FALSE, FALSE);
            CIRStream_WriteObject(act->data.arm21.x4, FALSE, FALSE);
            CIRStream_WriteObject(act->data.arm21.dtor, FALSE, TRUE);
            CIRStream_WriteSInt32(act->data.arm21.xC);
            break;
        case EAT_DESTROYMEMBER:
        case EAT_DESTROYBASE:
            CIRStream_WriteObject(act->data.destroy_member.objectptr, FALSE, FALSE);
            CIRStream_WriteObject(act->data.destroy_member.dtor, FALSE, TRUE);
            CIRStream_WriteSInt32(act->data.destroy_member.offset);
            break;
        case EAT_ARM19:
        case EAT_ARM20:
            CIRStream_WriteObject(act->data.arm19.object, FALSE, FALSE);
            CIRStream_WriteObject(act->data.arm19.dtor, FALSE, TRUE);
            CIRStream_WriteObject(act->data.arm19.dtor2, FALSE, TRUE);
            CIRStream_WriteSInt32(act->data.arm19.x10);
            CIRStream_WriteSInt32(act->data.arm19.x14);
            break;
        case EAT_DESTROYMEMBERCOND:
            CIRStream_WriteObject(act->data.destroy_member_cond.objectptr, FALSE, FALSE);
            CIRStream_WriteObject(act->data.destroy_member_cond.cond, FALSE, FALSE);
            CIRStream_WriteObject(act->data.destroy_member_cond.dtor, FALSE, TRUE);
            CIRStream_WriteSInt32(act->data.destroy_member_cond.offset);
            break;
        case EAT_DESTROYMEMBERARRAY:
            CIRStream_WriteObject(act->data.destroy_member_array.objectptr, FALSE, FALSE);
            CIRStream_WriteObject(act->data.destroy_member_array.dtor, FALSE, TRUE);
            CIRStream_WriteSInt32(act->data.destroy_member_array.offset);
            CIRStream_WriteSInt32(act->data.destroy_member_array.elements);
            CIRStream_WriteSInt32(act->data.destroy_member_array.element_size);
            break;
        case EAT_DELETEPOINTER:
        case EAT_DELETELOCALPOINTER:
            CIRStream_WriteObject(act->data.delete_pointer.pointerobject, FALSE, FALSE);
            CIRStream_WriteObject(act->data.delete_pointer.deletefunc, FALSE, TRUE);
            break;
        case EAT_DELETEPOINTERCOND:
            CIRStream_WriteObject(act->data.delete_pointer_cond.pointerobject, FALSE, FALSE);
            CIRStream_WriteObject(act->data.delete_pointer_cond.deletefunc, FALSE, TRUE);
            CIRStream_WriteObject(act->data.delete_pointer_cond.cond, FALSE, FALSE);
            break;
        case EAT_CATCHBLOCK:
            CIRStream_WriteObject(act->data.catch_block.catch_object, FALSE, FALSE);
            CIRStream_WriteObject(act->data.catch_block.catch_info_object, FALSE, FALSE);
            CIRStream_WriteLabel(act->data.catch_block.catch_label);
            CIRStream_WriteObject(act->data.catch_block.catch_typeid, FALSE, FALSE);
            CIRStream_WriteType(act->data.catch_block.catch_type);
            CIRStream_WriteUInt32(act->data.catch_block.catch_qual);
            break;
        case EAT_ACTIVECATCHBLOCK:
            CIRStream_WriteObject(act->data.active_catch_block.catch_info_object, FALSE, FALSE);
            CIRStream_WriteByte(act->data.active_catch_block.call_dtor);
            break;
        case EAT_SPECIFICATION:
            CIRStream_WriteSInt32(act->data.specification.unexp_ids);
            for (i = 0; i < act->data.specification.unexp_ids; i++) {
                CIRStream_WriteObject(act->data.specification.unexp_id[i], FALSE, FALSE);
            }
            CIRStream_WriteLabel(act->data.specification.unexp_label);
            CIRStream_WriteObject(act->data.specification.unexp_info_object, FALSE, FALSE);
            break;
        case EAT_TERMINATE:
            break;
        case EAT_UNK19:
            CIRStream_WriteObject(act->data.unk19.object, FALSE, FALSE);
            CIRStream_WriteByte(act->data.unk19.x4);
            break;
        case EAT_UNK18:
            CIRStream_WriteObject(act->data.unk18.object, FALSE, FALSE);
            break;
        default:
            CError_FATAL(2325);
    }
}

// 0x4B6BF0
char* CIRStream_ReadAction(char* p, ExceptionAction** pact) {
    ExceptionAction* act;
    SInt32 i;

    if (*p == EAT_NACTIONS) {
        *pact = NULL;
        return p + 1;
    }
    act = lalloc(sizeof(ExceptionAction));
    memclrw(act, sizeof(ExceptionAction));
    *pact = act;
    act->type = *p++;
    switch (act->type) {
        case EAT_DESTROYLOCAL:
            p = CIRStream_ReadObject(p, &act->data.destroy_local.local);
            p = CIRStream_ReadObject(p, &act->data.destroy_local.dtor);
            break;
        case EAT_DESTROYLOCALCOND:
            p = CIRStream_ReadObject(p, &act->data.destroy_local_cond.local);
            p = CIRStream_ReadObject(p, &act->data.destroy_local_cond.dtor);
            p = CIRStream_ReadObject(p, &act->data.destroy_local_cond.cond);
            break;
        case EAT_DESTROYLOCALOFFSET:
            p = CIRStream_ReadObject(p, &act->data.destroy_local_offset.local);
            p = CIRStream_ReadObject(p, &act->data.destroy_local_offset.dtor);
            p = CIRStream_ReadSInt32(p, &act->data.destroy_local_offset.offset);
            break;
        case EAT_DESTROYLOCALPOINTER:
            p = CIRStream_ReadObject(p, &act->data.destroy_local_pointer.pointer);
            p = CIRStream_ReadObject(p, &act->data.destroy_local_pointer.dtor);
            break;
        case EAT_DESTROYLOCALARRAY:
            p = CIRStream_ReadObject(p, &act->data.destroy_local_array.localarray);
            p = CIRStream_ReadObject(p, &act->data.destroy_local_array.dtor);
            p = CIRStream_ReadSInt32(p, &act->data.destroy_local_array.elements);
            p = CIRStream_ReadSInt32(p, &act->data.destroy_local_array.element_size);
            break;
        case EAT_DESTROYPARTIALARRAY:
            p = CIRStream_ReadObject(p, &act->data.destroy_partial_array.arraypointer);
            p = CIRStream_ReadObject(p, &act->data.destroy_partial_array.arraycounter);
            p = CIRStream_ReadObject(p, &act->data.destroy_partial_array.dtor);
            p = CIRStream_ReadObject(p, &act->data.destroy_partial_array.element_size);
            break;
        case EAT_ARM21:
            p = CIRStream_ReadObject(p, &act->data.arm21.object);
            p = CIRStream_ReadObject(p, &act->data.arm21.x4);
            p = CIRStream_ReadObject(p, &act->data.arm21.dtor);
            p = CIRStream_ReadSInt32(p, &act->data.arm21.xC);
            break;
        case EAT_DESTROYMEMBER:
        case EAT_DESTROYBASE:
            p = CIRStream_ReadObject(p, &act->data.destroy_member.objectptr);
            p = CIRStream_ReadObject(p, &act->data.destroy_member.dtor);
            p = CIRStream_ReadSInt32(p, &act->data.destroy_member.offset);
            break;
        case EAT_ARM19:
        case EAT_ARM20:
            p = CIRStream_ReadObject(p, &act->data.arm19.object);
            p = CIRStream_ReadObject(p, &act->data.arm19.dtor);
            p = CIRStream_ReadObject(p, &act->data.arm19.dtor2);
            p = CIRStream_ReadSInt32(p, &act->data.arm19.x10);
            p = CIRStream_ReadSInt32(p, &act->data.arm19.x14);
            break;
        case EAT_DESTROYMEMBERCOND:
            p = CIRStream_ReadObject(p, &act->data.destroy_member_cond.objectptr);
            p = CIRStream_ReadObject(p, &act->data.destroy_member_cond.cond);
            p = CIRStream_ReadObject(p, &act->data.destroy_member_cond.dtor);
            p = CIRStream_ReadSInt32(p, &act->data.destroy_member_cond.offset);
            break;
        case EAT_DESTROYMEMBERARRAY:
            p = CIRStream_ReadObject(p, &act->data.destroy_member_array.objectptr);
            p = CIRStream_ReadObject(p, &act->data.destroy_member_array.dtor);
            p = CIRStream_ReadSInt32(p, &act->data.destroy_member_array.offset);
            p = CIRStream_ReadSInt32(p, &act->data.destroy_member_array.elements);
            p = CIRStream_ReadSInt32(p, &act->data.destroy_member_array.element_size);
            break;
        case EAT_DELETEPOINTER:
        case EAT_DELETELOCALPOINTER:
            p = CIRStream_ReadObject(p, &act->data.delete_pointer.pointerobject);
            p = CIRStream_ReadObject(p, &act->data.delete_pointer.deletefunc);
            break;
        case EAT_DELETEPOINTERCOND:
            p = CIRStream_ReadObject(p, &act->data.delete_pointer_cond.pointerobject);
            p = CIRStream_ReadObject(p, &act->data.delete_pointer_cond.deletefunc);
            p = CIRStream_ReadObject(p, &act->data.delete_pointer_cond.cond);
            break;
        case EAT_CATCHBLOCK:
            p = CIRStream_ReadObject(p, &act->data.catch_block.catch_object);
            p = CIRStream_ReadObject(p, &act->data.catch_block.catch_info_object);
            p = CIRStream_ReadLabel(p, &act->data.catch_block.catch_label);
            p = CIRStream_ReadObject(p, &act->data.catch_block.catch_typeid);
            p = CIRStream_ReadType(p, &act->data.catch_block.catch_type);
            p = CIRStream_ReadUInt32(p, &act->data.catch_block.catch_qual);
            break;
        case EAT_ACTIVECATCHBLOCK:
            p = CIRStream_ReadObject(p, &act->data.active_catch_block.catch_info_object);
            act->data.active_catch_block.call_dtor = *p++;
            break;
        case EAT_SPECIFICATION:
            p = CIRStream_ReadSInt32(p, &act->data.specification.unexp_ids);
            act->data.specification.unexp_id =
                galloc(act->data.specification.unexp_ids * sizeof(Object*));
            for (i = 0; i < act->data.specification.unexp_ids; i++) {
                p = CIRStream_ReadObject(p, &act->data.specification.unexp_id[i]);
            }
            p = CIRStream_ReadLabel(p, &act->data.specification.unexp_label);
            p = CIRStream_ReadObject(p, &act->data.specification.unexp_info_object);
            break;
        case EAT_TERMINATE:
            break;
        case EAT_UNK19:
            p = CIRStream_ReadObject(p, &act->data.unk19.object);
            act->data.unk19.x4 = *p++;
            break;
        case EAT_UNK18:
            p = CIRStream_ReadObject(p, &act->data.unk18.object);
            break;
        default:
            CError_FATAL(2482);
    }
    return p;
}

static ExceptionAction* CIRStream_Actions; // 0x609218: the writer's last list, the reader's current

// 0x4B6FD0: a statement's actions, when they are not the previous statement's
void CIRStream_WriteActions(ExceptionAction* act) {
    if (act == CIRStream_Actions) {
        return;
    }
    CIRStream_Actions = act;
    CIRStream_WriteByte(CIRSTREAM_ACTIONS);
    for (; act; act = act->prev) {
        CIRStream_WriteAction(act);
    }
    CIRStream_WriteAction(NULL);
}

// 0x4B7010
char* CIRStream_ReadActions(char* p, ExceptionAction** list) {
    ExceptionAction* act;

    p = CIRStream_ReadAction(p, &act);
    *list = act;
    while (act) {
        p = CIRStream_ReadAction(p, &act->prev);
        act = act->prev;
    }
    return p;
}

// 0x4B7050: the cases with their values, the case ranges' expressions, the default and the type
void CIRStream_WriteSwitch(CIRStreamSwitch* sw) {
    CIRStreamSwitchCase* c;
    CIRStreamSwitchExpr* e;
    UInt32 count;

    for (count = 0, c = sw->cases; c; c = c->next) {
        count++;
    }
    CIRStream_WriteUInt32(count);
    for (c = sw->cases; c; c = c->next) {
        CIRStream_WriteLabel(c->label);
        CIRStream_WriteData(&c->value, 8);
    }
    for (count = 0, e = sw->exprs; e; e = e->next) {
        count++;
    }
    CIRStream_WriteUInt32(count);
    for (e = sw->exprs; e; e = e->next) {
        CIRStream_WriteLabel(e->label);
        CIRStream_WriteExpr(e->expr, TYPE(&stsignedint));
    }
    CIRStream_WriteLabel(sw->defaultlabel);
    CIRStream_WriteType(sw->type);
}

// 0x4B70F0
char* CIRStream_ReadSwitch(char* p, CIRStreamSwitch** psw) {
    CIRStreamSwitch* sw;
    CIRStreamSwitchCase* c;
    CIRStreamSwitchCase** clink;
    CIRStreamSwitchExpr* e;
    CIRStreamSwitchExpr** elink;
    UInt32 count;
    UInt32 i;

    sw = galloc(sizeof(CIRStreamSwitch));
    memclrw(sw, sizeof(CIRStreamSwitch));
    *psw = sw;
    p = CIRStream_ReadUInt32(p, &count);
    clink = &sw->cases;
    for (i = 0; i < count; i++) {
        c = lalloc(sizeof(CIRStreamSwitchCase));
        *clink = c;
        p = CIRStream_ReadLabel(p, &c->label);
        p = CIRStream_ReadData(p, &c->value, 8);
        clink = &c->next;
    }
    *clink = NULL;
    p = CIRStream_ReadUInt32(p, &count);
    elink = &sw->exprs;
    for (i = 0; i < count; i++) {
        e = lalloc(sizeof(CIRStreamSwitchExpr));
        *elink = e;
        p = CIRStream_ReadLabel(p, &e->label);
        p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &e->expr);
        elink = &e->next;
    }
    *elink = NULL;
    p = CIRStream_ReadLabel(p, &sw->defaultlabel);
    return CIRStream_ReadType(p, &sw->type);
}

static FileOffsetInfo* CIRStream_WritePos; // 0x609208: the position the writer is at
static FileOffsetInfo CIRStream_ReadPos; // 0x60920C: the position the reader is at

// 0x4B7200: a statement's position, as changes to the last one
void CIRStream_WritePosition(FileOffsetInfo* pos) {
    if (b137_func_00449950(pos)) {
        if (!b137_func_00449950(CIRStream_WritePos) || CIRStream_WritePos->file != pos->file) {
            CIRStream_WriteByte(CIRSTREAM_FILE);
            CIRStream_WriteRef2(pos->file);
        }
        if (!b137_func_00449950(CIRStream_WritePos) ||
            CIRStream_WritePos->tokenline != pos->tokenline) {
            CIRStream_WriteByte(CIRSTREAM_LINE);
            CIRStream_WriteRef2Pair((CIRStreamRefPair*)pos, FALSE);
        }
        CIRStream_WritePos = pos;
    } else {
        if (b137_func_00449950(CIRStream_WritePos)) {
            CIRStream_WriteByte(CIRSTREAM_NOPOS);
        }
        CIRStream_WritePos = NULL;
    }
}

// 0x4B72A0: statements, each after its position and actions, then CIRSTREAM_ENDSTMTS
void CIRStream_WriteStatements(Statement* stmt) {
    CMiddleLayerAsmObjects asmobjs;
    CMiddleLayerAsmRef* ref;

    for (; stmt; stmt = stmt->next) {
        CIRStream_WritePosition((FileOffsetInfo*)&stmt->sourcefilepath);
        CIRStream_WriteActions(stmt->dobjstack);
        CIRStream_WriteByte(stmt->type);
        CIRStream_WriteByte(stmt->flags);
        CIRStream_WriteUInt16(stmt->value);
        switch (stmt->type) {
            case ST_NOP:
                break;
            case ST_EXPRESSION:
            case ST_RETURN:
            case ST_BEGINCATCH:
            case ST_ENDCATCH:
            case ST_ENDCATCHDTOR:
                CIRStream_WriteExpr(stmt->expr, TYPE(&stsignedint));
                break;
            case ST_LABEL:
            case ST_GOTO:
                CIRStream_WriteLabel(stmt->label);
                break;
            case ST_IFGOTO:
            case ST_IFNGOTO:
                CIRStream_WriteExpr(stmt->expr, TYPE(&stsignedint));
                CIRStream_WriteLabel(stmt->label);
                break;
            case ST_SWITCH:
                CIRStream_WriteExpr(stmt->expr, TYPE(&stsignedint));
                CIRStream_WriteSwitch((CIRStreamSwitch*)stmt->label);
                break;
            case ST_ASM:
                InlineAsm_GetObjectRefs(stmt, &asmobjs);
                CIRStream_WriteUInt32(asmobjs.size);
                CIRStream_WriteData(asmobjs.base, asmobjs.size);
                for (ref = asmobjs.refs; ref; ref = ref->next) {
                    CIRStream_WriteByte(ref->isLabel);
                    CIRStream_WriteUInt32(ref->offset);
                    switch (ref->isLabel) {
                        case 0:
                            CIRStream_WriteObject(
                                *(Object**)((char*)asmobjs.base + ref->offset), FALSE, TRUE
                            );
                            break;
                        case 1:
                            CIRStream_WriteLabel(*(CLabel**)((char*)asmobjs.base + ref->offset));
                            break;
                        case 2:
                            CIRStream_WriteType(*(Type**)((char*)asmobjs.base + ref->offset));
                            break;
                        default:
                            CError_FATAL(2722);
                    }
                }
                CIRStream_WriteByte(3);
                break;
            default:
                CError_FATAL(2729);
        }
    }
    CIRStream_WriteByte(CIRSTREAM_ENDSTMTS);
}

// 0x4B7430
char* CIRStream_ReadStatements(char* p, Statement** list) {
    Statement* stmt;
    CMiddleLayerAsmObjects asmobjs;
    UInt32 offset;

    for (;;) {
        switch (*p) {
            case CIRSTREAM_ENDSTMTS:
                *list = NULL;
                return p + 1;
            case CIRSTREAM_FILE:
                p = CIRStream_ReadRef2(p + 1, (void**)&CIRStream_ReadPos.file);
                continue;
            case CIRSTREAM_LINE:
                p = CIRStream_ReadRef2Pair(p + 1, (CIRStreamRefPair*)&CIRStream_ReadPos, FALSE);
                continue;
            case CIRSTREAM_NOPOS:
                memclrw(&CIRStream_ReadPos, sizeof(FileOffsetInfo));
                p++;
                continue;
            case CIRSTREAM_ACTIONS:
                p = CIRStream_ReadActions(p + 1, &CIRStream_Actions);
                continue;
        }
        stmt = lalloc(sizeof(Statement));
        memclrw(stmt, sizeof(Statement));
        *list = stmt;
        stmt->type = p[0];
        stmt->flags = p[1];
        list = &stmt->next;
        p = CIRStream_ReadUInt16(p + 2, &stmt->value);
        *(FileOffsetInfo*)&stmt->sourcefilepath = CIRStream_ReadPos;
        stmt->dobjstack = CIRStream_Actions;
        switch (stmt->type) {
            case ST_NOP:
                break;
            case ST_EXPRESSION:
            case ST_RETURN:
            case ST_BEGINCATCH:
            case ST_ENDCATCH:
            case ST_ENDCATCHDTOR:
                p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &stmt->expr);
                break;
            case ST_LABEL:
                p = CIRStream_ReadLabel(p, &stmt->label);
                stmt->label->stmt = stmt;
                break;
            case ST_GOTO:
                p = CIRStream_ReadLabel(p, &stmt->label);
                break;
            case ST_IFGOTO:
            case ST_IFNGOTO:
                p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &stmt->expr);
                p = CIRStream_ReadLabel(p, &stmt->label);
                break;
            case ST_SWITCH:
                p = CIRStream_ReadExpr(p, TYPE(&stsignedint), &stmt->expr);
                p = CIRStream_ReadSwitch(p, (CIRStreamSwitch**)&stmt->label);
                break;
            case ST_ASM:
                p = CIRStream_ReadUInt32(p, (UInt32*)&asmobjs.size);
                asmobjs.base = lalloc(asmobjs.size);
                p = CIRStream_ReadData(p, asmobjs.base, asmobjs.size);
                asmobjs.refs = NULL;
                while (*p != 3) {
                    switch (*p++) {
                        case 0:
                            p = CIRStream_ReadUInt32(p, &offset);
                            p = CIRStream_ReadObject(p, (Object**)((char*)asmobjs.base + offset));
                            break;
                        case 1:
                            p = CIRStream_ReadUInt32(p, &offset);
                            p = CIRStream_ReadLabel(p, (CLabel**)((char*)asmobjs.base + offset));
                            break;
                        case 2:
                            p = CIRStream_ReadUInt32(p, &offset);
                            p = CIRStream_ReadType(p, (Type**)((char*)asmobjs.base + offset));
                            break;
                        default:
                            CError_FATAL(2850);
                    }
                }
                p++;
                InlineAsm_SetObjectRefs(stmt, &asmobjs);
                break;
            default:
                CError_FATAL(2858);
        }
    }
}

// 0x4B76C0: arguments or locals: their count, then each one's name, type, qualifiers, flags,
// number and position; the writer numbers them for CIRStream_WriteObject
void CIRStream_WriteLocals(ObjectList* list) {
    ObjectList* scan;
    CIRStreamLocalRef* local;
    SInt32 count;

    for (count = 0, scan = list; scan; scan = scan->next) {
        count++;
    }
    CIRStream_WriteSInt32(count);
    for (scan = list; scan; scan = scan->next) {
        local = lalloc(sizeof(CIRStreamLocalRef));
        local->next = CIRStream_LocalRefs;
        local->object = scan->object;
        local->id = CIRStream_NumLocals++;
        CIRStream_LocalRefs = local;
        CIRStream_WriteRef4(scan->object->name);
        CIRStream_WriteType(scan->object->type);
        CIRStream_WriteUInt32(scan->object->qual);
        CIRStream_WriteByte(CInline_GetObjectSFlags(scan->object));
        CIRStream_WriteSInt32(scan->object->u.var.uid);
        CIRStream_WriteRef2Pair((CIRStreamRefPair*)&scan->object->u.var.info->deftoken, TRUE);
    }
}

// 0x4B7780
char* CIRStream_ReadLocals(char* p, ObjectList** list, Boolean global) {
    Object* obj;
    SInt32 count;
    SInt32 i;

    p = CIRStream_ReadSInt32(p, &count);
    for (i = 0; i < count; i++) {
        if (global) {
            obj = galloc(sizeof(Object));
        } else {
            obj = lalloc(sizeof(Object));
        }
        memclrw(obj, sizeof(Object));
        obj->otype = OT_OBJECT;
        obj->access = ACCESSPUBLIC;
        obj->datatype = DLOCAL;
        p = CIRStream_ReadRef4(p, (void**)&obj->name);
        p = CIRStream_ReadType(p, &obj->type);
        p = CIRStream_ReadUInt32(p, &obj->qual);
        CInline_SetObjectSFlags(obj, *p++);
        CFunc_SetupLocalVarInfo(obj);
        p = CIRStream_ReadSInt32(p, &obj->u.var.uid);
        p = CIRStream_ReadRef2Pair(p, (CIRStreamRefPair*)&obj->u.var.info->deftoken, TRUE);
        CIRStream_Locals[CIRStream_NumLocals++] = obj;
        *list = lalloc(sizeof(ObjectList));
        (*list)->object = obj;
        list = &(*list)->next;
    }
    *list = NULL;
    return p;
}

// 0x4B7880: a whole function, into a block of its own
CIRStreamTable* CIRStream_WriteFunc(CodeGenFunction* fd) {
    CIRStream_BeginWrite(FALSE);
    CIRStream_WriteRef2Pair((CIRStreamRefPair*)&fd->info, TRUE);
    CIRStream_WriteRef2Pair((CIRStreamRefPair*)&fd->prologue_info, TRUE);
    CIRStream_WriteRef2Pair((CIRStreamRefPair*)&fd->epilogue_info, TRUE);
    CIRStream_WriteLocals(fd->arguments);
    CIRStream_WriteLocals(fd->locals);
    CIRStream_WriteByte(fd->oldStyleParameters);
    CIRStream_WriteByte(fd->callOnModuleBind);
    CIRStream_WriteStatements(fd->stmts);
    return CIRStream_EndWrite();
}

// 0x4B78F0
void CIRStream_ReadFunc(CIRStreamBlock* block, CodeGenFunction* fd, Boolean global) {
    char* p;

    memclrw(fd, sizeof(CodeGenFunction));
    CIRStream_BeginRead(block);
    p = block->data;
    p = CIRStream_ReadRef2Pair(p, (CIRStreamRefPair*)&fd->info, TRUE);
    p = CIRStream_ReadRef2Pair(p, (CIRStreamRefPair*)&fd->prologue_info, TRUE);
    p = CIRStream_ReadRef2Pair(p, (CIRStreamRefPair*)&fd->epilogue_info, TRUE);
    p = CIRStream_ReadLocals(p, &fd->arguments, global);
    p = CIRStream_ReadLocals(p, &fd->locals, global);
    fd->oldStyleParameters = p[0];
    fd->callOnModuleBind = p[1];
    p = CIRStream_ReadStatements(p + 2, &fd->stmts);
    CIRStream_CheckRead(block, p);
}

extern void* CTool_Alloc(SInt32 size); // CompilerTools.c
extern void CTool_Free(void* ptr);
extern void b137_func_0049C590(void* table, Boolean global); // whole-program mode: the type table

// 0x4B4650: a block written by CIRStream_EndWrite freed
void CIRStream_FreeBlock(void* block) {
    CIRStreamTable* table = block;

    if (table && table->owned) {
        CTool_Free(table->data);
        CTool_Free(table);
    }
}

// 0x4B4680: the writer's and reader's state cleared
static void CIRStream_Reset(void) {
    memclrw(&CIRStream_ReadPos, sizeof(FileOffsetInfo));
    CIRStream_ReadTable = NULL;
    CIRStream_Refs = NULL;
    CIRStream_NumRefs = 0;
    CIRStream_Actions = NULL;
    CIRStream_WritePos = NULL;
    CIRStream_LabelRefs = NULL;
    CIRStream_NumLabels = 0;
    CIRStream_LocalRefs = NULL;
    CIRStream_NumLocals = 0;
    CIRStream_NumTypes = CIRSTREAM_TYPE_FIRST;
    CIRStream_WriteTypeRecords = 0;
    CIRStream_Buffer.size = 0;
    CIRStream_Scopes = NULL;
    CIRStream_NumScopes = 0;
}

// 0x4B4730
static void CIRStream_BeginWrite(Boolean global) {
    CIRStream_Reset();
    CIRStream_WriteTypeRecords = global;
    if (global) {
        b137_func_0049C590(&b137_data_0063D7F2, 0);
    }
}

// 0x4B4760: what was written, with the references it makes, as a block of its own
static CIRStreamTable* CIRStream_EndWrite(void) {
    CIRStreamTable* table;
    CIRStreamRef* ref;

    table = CTool_Alloc(
        offsetof(CIRStreamTable, refs) + CIRStream_NumRefs * sizeof(CIRStreamTableEntry)
    );
    table->data = CTool_Alloc(CIRStream_Buffer.size);
    table->size = CIRStream_Buffer.size;
    table->numLocals = CIRStream_NumLocals;
    table->numLabels = CIRStream_NumLabels;
    table->numRefs = CIRStream_NumRefs;
    table->numTypes = CIRStream_NumTypes - CIRSTREAM_TYPE_FIRST;
    table->owned = 1;
    memcpy(table->data, *CIRStream_Buffer.data, table->size);
    for (ref = CIRStream_Refs; ref; ref = ref->next) {
        table->refs[ref->id].ptr = ref->ptr;
        table->refs[ref->id].kind = ref->kind;
        table->refs[ref->id].x5 = ref->flags;
        table->refs[ref->id].x6 = ref->uses;
    }
    return table;
}

// 0x4B4800: the reader's tables, as large as the block says
static void CIRStream_BeginRead(CIRStreamBlock* block) {
    CIRStreamTable* table = (CIRStreamTable*)block;
    UInt32 i;

    CIRStream_Reset();
    CIRStream_ReadTable = table;
    Labels = NULL;
    CIRStream_NumLabels = table->numLabels;
    CIRStream_Labels = lalloc(table->numLabels * sizeof(CLabel*));
    for (i = 0; i < table->numLabels; i++) {
        CIRStream_Labels[i] = NULL;
    }
    CIRStream_NumLocals = 0;
    CIRStream_Locals = lalloc(table->numLocals * sizeof(Object*));
    for (i = 0; i < table->numLocals; i++) {
        CIRStream_Locals[i] = NULL;
    }
    CIRStream_NumTypes = CIRSTREAM_TYPE_FIRST;
    CIRStream_Types = lalloc(table->numTypes * sizeof(Type*));
    for (i = 0; i < table->numTypes; i++) {
        CIRStream_Types[i] = NULL;
    }
}

// 0x4B4610 (CParser_Init calls it): the buffer the writers append to (b137 also clears 0x609234,
// 0x63BB0C and 0x63BBAC, not placed yet)
void CIRStream_Init(void) {
    InitGList(&CIRStream_Buffer, 50000);
}

// 0x4B4640 (CParser_Cleanup)
void CIRStream_Term(void) {
    FreeGList(&CIRStream_Buffer);
}
