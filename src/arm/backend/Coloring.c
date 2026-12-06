#include "arm/InterferenceGraph.h"
#include "compiler/CError.h"
#include "compiler/Registers.h"
#include "compiler/CompilerTools.h"
#include "compiler/objects.h"

// mwccarm b137 Coloring.c (0x513650..): 3.0.1's register coloring (src/psp/backend/Coloring.c)
// over b137's interference graph.

extern SInt32 used_virtual_registers[RegClassMax];
extern SInt32 n_real_registers[RegClassMax];
extern SInt32 used_nonvolatile_registers[RegClassMax];
extern UInt8 reg_state[RegClassMax][RegisterMax];
extern int available_registers(RegClass rclass);
extern UInt32 volatile_registers(RegClass rclass);
extern short obtain_nonvolatile_register(RegClass rclass);
extern int b137_func_00527340(Object* obj); // RegisterInfo.c: the variable cannot take a register

// b137 reads a local's VarInfo in place
#define LOCAL_VARINFO(obj) ((obj)->datatype == DLOCAL ? (obj)->u.var.info : NULL)
extern void estimatespillcosts(void); // xSpill.c
extern void* memcpy(void* dst, const void* src, unsigned long n); // called, not inlined

void set_variable_register(Object* obj, short reg);
void set_variable_register_hi(Object* obj, short reg);

typedef struct SpillStats {
    SInt32 s0, s4, s8, sC, s10, s14;
} SpillStats;

extern int coloring;
extern char* register_class_name[RegClassMax];
extern SInt32 spillrounds; // 0x63A190
extern void b137_func_005270A0(RegClass rclass); // empty in b137
extern void b137_func_00553350(int error, char* name); // a back-end error
extern void b137_func_00501610(void); // PCodeInfo.c
extern void insertspillcode(void); // xSpill.c
SpillStats spillstats;
SpillStats spillstatsbyclass[RegClassMax]; // 0x63E268

// 0x4F0F40 (its unit is not known): keep a class's spill statistics
void savespillstats(RegClass rclass, SpillStats* stats) {
    spillstatsbyclass[rclass] = *stats;
}

extern UInt32 b137_data_0063D580; // the statistics report's flags (none: no report)
extern void* b137_data_0063BBA4; // the report's file (a FILE*)
extern char b137_data_00614324[];
extern char b137_data_0063D814[];
extern void b137_func_00558FE0(void* file, void* a, void* b);
extern void b137_func_004F1090(void* file, void* b); // the report
extern int fclose(void* file);

// 0x4F13D0: the statistics report, when asked for, and its file closed
void finishstatistics(void) {
    void* file;

    file = b137_data_0063BBA4;
    if (!b137_data_0063D580) {
        return;
    }
    b137_func_00558FE0(b137_data_0063BBA4, b137_data_00614324, b137_data_0063D814);
    b137_func_004F1090(file, b137_data_0063D814);
    if (file) {
        fclose(file);
    }
    b137_data_0063BBA4 = NULL;
    b137_data_0063D580 &= ~0x80000;
}

// 0x505320
void cleanupstatistics(void) {
    finishstatistics();
}

static UInt8 saved_reg_state[RegisterMax];
static SInt16 saved_nonvolatile;

// keep a class's register state (and its nonvolatile registers in use) to restore it later
void save_register_state(RegClass rclass) {
    saved_nonvolatile = used_nonvolatile_registers[rclass];
    memcpy(saved_reg_state, reg_state[rclass], sizeof(saved_reg_state));
}

void restore_register_state(RegClass rclass) {
    used_nonvolatile_registers[rclass] = saved_nonvolatile;
    memcpy(reg_state[rclass], saved_reg_state, sizeof(saved_reg_state));
}

// take a node out of the graph: lower its neighbours' degrees (a pair counts twice) and push it on
// the coloring stack
#define REMOVE_NODE(node, stack) \
    do { \
        IGEdge* _e; \
        IGNode* _n; \
        for (_e = (node)->edges; _e; _e = ((node)->index < _e->hi) ? _e->next_lo : _e->next_hi) { \
            _n = &interferencegraph[((node)->index < _e->hi) ? _e->hi : _e->lo]; \
            if (((node)->flags & 0x200) || (_n->flags & 0x200)) { \
                _n->degree -= 2; \
            } else { \
                _n->degree -= 1; \
            } \
        } \
        (node)->flags |= 2; \
        (node)->next = (stack); \
        (stack) = (node); \
    } while (0)

// move every node of degree < k onto the stack; collect the others in spill
#define SIMPLIFY(stack, spill, k) \
    do { \
        SInt32 _changed; \
        UInt32 _i; \
        IGNode* _node; \
        do { \
            (spill) = NULL; \
            _changed = 0; \
            for (_i = n_real_registers[coloring_class]; \
                 _i < used_virtual_registers[coloring_class]; \
                 _i++) { \
                _node = &interferencegraph[_i]; \
                if (_node->flags & 6) { \
                    continue; \
                } \
                if (_node->degree < (k)) { \
                    REMOVE_NODE(_node, stack); \
                    _changed = 1; \
                } else { \
                    _node->next = (spill); \
                    (spill) = _node; \
                } \
            } \
        } while (_changed); \
    } while (0)

// Chaitin-style simplify: returns the coloring stack. When only high-degree nodes remain, the one
// with the lowest cost/degree is pushed as a spill candidate.
IGNode* BE_SimplifyGraph(void) {
    SInt32 k;
    IGNode* stack;
    IGNode* spill;
    IGNode* node;
    IGNode* pick;
    float best;
    float cur;

    k = available_registers(coloring_class);
    stack = NULL;
    SIMPLIFY(stack, spill, k);
    if (spill) {
        estimatespillcosts();
    }

    best = 0.0f;
    cur = 0.0f;
    while (spill) {
        pick = spill;
        if (spill->flags & 0x80) {
            cur = 3.4028234663852886e38f;
        } else if (spill->flags & 0x400) {
            cur = 1.7014117331926443e38f;
        } else {
            cur = (float)spill->cost / (float)spill->degree;
        }
        best = cur;
        for (node = spill->next; node; node = node->next) {
            if (node->flags & 0x80) {
                cur = 3.4028234663852886e38f;
            } else if (node->flags & 0x400) {
                cur = 1.7014117331926443e38f;
            } else {
                cur = (float)node->cost / (float)node->degree;
            }
            if (cur < best) {
                best = cur;
                pick = node;
            }
        }
        REMOVE_NODE(pick, stack);
        SIMPLIFY(stack, spill, k);
    }
    return stack;
}

// pop the coloring stack, giving each node a free register; returns 0 if some node could not be
// colored (it is marked for spilling)
int BE_AssignColors(IGNode* node) {
    UInt32 avail;
    IGEdge* e;
    IGNode* nb;
    SInt32 r;
    SInt32 reg;
    int ok;
    UInt32 freeregs;

    ok = 1;
    restore_register_state(coloring_class);
    freeregs = volatile_registers(coloring_class);
    while (node) {
        avail = freeregs;
        for (e = node->edges; e; e = (node->index < e->hi) ? e->next_lo : e->next_hi) {
            nb = &interferencegraph[(node->index < e->hi) ? e->hi : e->lo];
            if (nb->color != -1) {
                if (nb->flags & 0x200) {
                    avail &= ~(3 << nb->color);
                } else {
                    avail &= ~(1 << nb->color);
                }
            }
        }
        if (avail) {
            if (node->flags & 0x200) {
                for (r = 0; r < n_real_registers[coloring_class]; r += 2) {
                    if ((avail & (3 << r)) == (3 << r)) {
                        node->color = r;
                        break;
                    }
                }
            } else {
                for (r = 0; r < n_real_registers[coloring_class]; r++) {
                    if ((1 << r) & avail) {
                        node->color = r;
                        break;
                    }
                }
            }
        }
        if (node->color == -1) {
            reg = obtain_nonvolatile_register(coloring_class);
            if (reg != -1) {
                freeregs |= 1 << reg;
                continue; // try this node again with one more register
            }
        }
        if (b137_func_00527340(node->object)) {
            CError_Internal("Coloring.c", 391);
        }
        if (node->color == -1) {
            node->flags |= 1;
            ok = 0;
        }
        node = node->next;
    }
    return ok;
}

// rewrite register operands of the class to their colors (a pair's second operand follows the
// first), drop copies that became no-ops, and record each used variable's register
void BE_ApplyColoring(void) {
    SInt32 reg;
    PCodeBlock* block;
    PCode* pcode;
    PCodeArg* op;
    SInt32 n;
    UInt32 i;
    IGNode* node;

    for (block = pcbasicblocks; block; block = block->nextBlock) {
        for (pcode = block->firstPCode; pcode; pcode = pcode->nextPCode) {
            for (n = pcode->argCount, op = pcode->args; n--; op++) {
                if (op->kind == 0 && op->arg == coloring_class) {
                    op->data.reg.reg = interferencegraph[op->data.reg.reg].color;
                    if (op->data.reg.effect & 0x20) {
                        reg = op->data.reg.reg;
                        op++;
                        n--;
                        op->data.reg.reg = reg + 1;
                    }
                }
            }
            if ((pcode->flags & fIsMove) &&
                pcode->args[1].arg == coloring_class &&
                pcode->args[1].data.reg.reg == pcode->args[0].data.reg.reg) {
                deletepcode(pcode);
            }
        }
    }

    for (i = n_real_registers[coloring_class]; i < used_virtual_registers[coloring_class]; i++) {
        node = &interferencegraph[i];
        if (node->object && !(node->flags & 1) && node->object->u.var.info->used) {
            if (node->flags & 0x10) {
                set_variable_register_hi(node->object, node->color);
            } else {
                set_variable_register(node->object, node->color);
            }
        }
    }
}

void set_variable_register(Object* obj, short reg) {
    VarInfo* vi = LOCAL_VARINFO(obj);

    if (vi) {
        vi->reg = reg;
        vi->flags |= VarInfoFlag_InReg;
    }
}

void set_variable_register_hi(Object* obj, short reg) {
    VarInfo* vi = LOCAL_VARINFO(obj);

    if (vi) {
        vi->regHi = reg;
        vi->flags |= VarInfoFlag_InReg | VarInfoFlag_RegPair;
    }
}

// color every register class: build, simplify and assign, spilling and retrying until it fits
void BE_ColorRegisters(SInt32 arg) {
    RegClass rclass;
    int failed;

    for (rclass = 0; rclass < RegClassMax; rclass++) {
        coloring_class = rclass;
        b137_func_005270A0(rclass);
        if (used_virtual_registers[rclass] == n_real_registers[rclass]) {
            continue;
        }
        spillstats.s0 = spillstats.sC = spillstats.s4 = spillstats.s10 = spillstats.s8 =
            spillstats.s14 = 0;
        save_register_state(rclass);
        if (!available_registers(rclass)) {
            b137_func_00553350(12, register_class_name[rclass]);
            return;
        }
        spillrounds = 0;
        do {
            if (spillrounds > 10) {
                CError_Internal("Coloring.c", 526);
            }
            ((void (*)(SInt32))build_interference_graph)(arg); // passed along, unused
            failed = BE_AssignColors(BE_SimplifyGraph()) == 0;
            if (failed) {
                insertspillcode();
                spillrounds++;
                b137_func_00501610();
            } else {
                BE_ApplyColoring();
            }
            freeoheap();
        } while (failed);
        used_virtual_registers[rclass] = n_real_registers[rclass];
        savespillstats(rclass, &spillstats);
    }
    coloring = 0;
}

// b137: the functions whose code is kept for later (0x514310) and how many. Their setup follows
// BE_ColorRegisters and their data follows saved_nonvolatile, so they are placed here (tentatively:
// b137 names no file for 0x513F30..0x5143B0).
SInt32 b137_data_00627E00;
void* b137_data_00627E08;

// 0x513F30 (ObjGen_Setup)
void b137_func_00513F30(void) {
    b137_data_00627E08 = NULL;
    b137_data_00627E00 = 0;
}
