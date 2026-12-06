#include "compiler/mwcc_core.h"
#if MWCC_OLD
#ifndef COMPILER_TOKENS_H
#define COMPILER_TOKENS_H

#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

// b69 (2.4.5) has no __vector token: TryIsDeclaration's type-keyword group
// spans 8 custom types (0x113..0x11A, 275..282) and b69's keyword
// tokenizer (0x47A360..0x47B4A0) returns class 274, typeof 283, bool 284,
// wchar_t 285, typename 288, const 289, volatile 290, pascal 291, explicit
// 297, mutable 298, asm 309, case 310, restrict 388; so 284..305 are one
// lower than 2.4.7's and b69 has four tokens (305..308) 2.4.7 lacks.
#define TK_EOF 0
#define TK_EOL -7
#define TK_ILLEGAL -6
#define TK_STRING_WIDE -5
#define TK_STRING -4
#define TK_IDENTIFIER -3
#define TK_FLOATCONST -2
#define TK_INTCONST -1
#define TK_NOT 33
#define TK_BITAND 38
#define TK_BITOR 124
#define TK_COMPL 126
#define TK_AUTO 256
#define TK_REGISTER 257
#define TK_STATIC 258
#define TK_EXTERN 259
#define TK_TYPEDEF 260
#define TK_INLINE 261
#define TK_VOID 262
#define TK_CHAR 263
#define TK_SHORT 264
#define TK_INT 265
#define TK_LONG 266
#define TK_FLOAT 267
#define TK_DOUBLE 268
#define TK_SIGNED 269
#define TK_UNSIGNED 270
#define TK_STRUCT 271
#define TK_UNION 272
#define TK_ENUM 273
#define TK_CLASS 274
#define TK_CUSTOM_TYPE_113 275
#define TK_CUSTOM_TYPE_114 276
#define TK_UU_VEC2X32FLOAT_UU 277 // a custom type slot (0x115) in b69, no keyword
#if MWCC_OLD_LATE
#define TK_UU_FIXED_8X8_UU 277
#endif
#define TK_CUSTOM_TYPE_116 278
#define TK_CUSTOM_TYPE_117 279
#define TK_CUSTOM_TYPE_118 280
#define TK_CUSTOM_TYPE_119 281
#define TK_CUSTOM_TYPE_11A 282
#if MWCC_OLD_LATE
#define TK_UU_VECTOR 0x7FFF // not a token in 3.0.1
#else
#define TK_UU_VECTOR 0x7FF1 // not in b69 (no __vector)
#endif
#define TK_UU_TYPEOF_UU 283
#define TK_BOOL 284
#define TK_WCHAR_T 285
#define TK_U_COMPLEX 286
#define TK_U_IMAGINARY 287
#define TK_TYPENAME 288
#define TK_CONST 289
#define TK_VOLATILE 290
#define TK_PASCAL 291
#define TK_UU_DECLSPEC 292
#define TK_UU_STDCALL 293
#define TK_UU_CDECL 294
#define TK_UU_FASTCALL 295
#if MWCC_OLD_LATE
#define TK_UU_3DCALL 296
#define TK_UU_SSECALL 297
#define TK_UU_SSE2CALL 298
#endif
#define TK_UU_FLOATCALL 295
#if MWCC_OLD_LATE
#define TK_UU_FAR 299
#define TK_EXPLICIT 300
#define TK_MUTABLE 301
#define TK_ONEWAY 302
#define TK_IN 303
#define TK_INOUT 304
#define TK_OUT 305
#define TK_BYCOPY 306
#define TK_BYREF 307
#define TK_ASM 312
#define TK_CASE 313
#define TK_DEFAULT 314
#define TK_IF 315
#define TK_ELSE 316
#define TK_SWITCH 317
#define TK_WHILE 318
#define TK_DO 319
#define TK_FOR 320
#define TK_GOTO 321
#define TK_CONTINUE 322
#define TK_BREAK 323
#define TK_RETURN 324
#define TK_SIZEOF 325
#define TK_CATCH 326
#define TK_DELETE 327
#define TK_FRIEND 328
#define TK_NEW 329
#define TK_OPERATOR 330
#define TK_PRIVATE 331
#define TK_PROTECTED 332
#define TK_PUBLIC 333
#define TK_TEMPLATE 334
#define TK_THIS 335
#define TK_THROW 336
#define TK_TRY 337
#define TK_VIRTUAL 338
#define TK_INHERITED 339
#define TK_CONST_CAST 340
#define TK_DYNAMIC_CAST 341
#define TK_NAMESPACE 342
#define TK_REINTERPRET_CAST 343
#define TK_STATIC_CAST 344
#define TK_USING 345
#define TK_TRUE 346
#define TK_FALSE 347
#define TK_TYPEID 348
#define TK_EXPORT 349
#define TK_MULT_ASSIGN 350
#define TK_DIV_ASSIGN 351
#define TK_MOD_ASSIGN 352
#define TK_ADD_ASSIGN 353
#define TK_SUB_ASSIGN 354
#define TK_SHL_ASSIGN 355
#define TK_SHR_ASSIGN 356
#define TK_AND_ASSIGN 357
#define TK_XOR_ASSIGN 358
#define TK_OR_ASSIGN 359
#define TK_LOGICAL_OR 360
#define TK_LOGICAL_AND 361
#define TK_LOGICAL_EQ 362
#define TK_LOGICAL_NE 363
#define TK_LESS_EQUAL 364
#define TK_GREATER_EQUAL 365
#define TK_SHL 366
#define TK_SHR 367
#define TK_INCREMENT 368
#define TK_DECREMENT 369
#define TK_ARROW 370
#define TK_ELLIPSIS 371
#define TK_DOT_STAR 372
#define TK_ARROW_STAR 373
#define TK_COLON_COLON 374
#define TK_LESS_QUESTION 375 // GCC <? (minimum), gcc_extensions
#define TK_GREATER_QUESTION 376 // GCC >? (maximum), gcc_extensions
#define TK_AT_INTERFACE 377
#define TK_AT_IMPLEMENTATION 378
#define TK_AT_PROTOCOL 379
#define TK_AT_END 380
#define TK_AT_PRIVATE 381
#define TK_AT_PROTECTED 382
#define TK_AT_PUBLIC 383
#define TK_AT_CLASS 384
#define TK_AT_SELECTOR 385
#define TK_AT_ENCODE 386
#define TK_AT_DEFS 387
#define TK_SELF 388
#define TK_SUPER 389
#define TK_NEW_ARRAY 390
#define TK_DELETE_ARRAY 391
#define TK_UU_ALIGNOF_UU 392
#define TK_RESTRICT 393
#define TK_UU_ATTRIBUTE_UU 394
#define TK_UU_UUIDOF 395
#else
#define TK_UU_FAR 296
#define TK_EXPLICIT 297
#define TK_MUTABLE 298
#define TK_ONEWAY 299
#define TK_IN 300
#define TK_INOUT 301
#define TK_OUT 302
#define TK_BYCOPY 303
#define TK_BYREF 304
#define TK_ASM 309
#define TK_CASE 310
#define TK_DEFAULT 311
#define TK_IF 312
#define TK_ELSE 313
#define TK_SWITCH 314
#define TK_WHILE 315
#define TK_DO 316
#define TK_FOR 317
#define TK_GOTO 318
#define TK_CONTINUE 319
#define TK_BREAK 320
#define TK_RETURN 321
#define TK_SIZEOF 322
#define TK_CATCH 323
#define TK_DELETE 324
#define TK_FRIEND 325
#define TK_NEW 326
#define TK_OPERATOR 327
#define TK_PRIVATE 328
#define TK_PROTECTED 329
#define TK_PUBLIC 330
#define TK_TEMPLATE 331
#define TK_THIS 332
#define TK_THROW 333
#define TK_TRY 334
#define TK_VIRTUAL 335
#define TK_INHERITED 336
#define TK_CONST_CAST 337
#define TK_DYNAMIC_CAST 338
#define TK_NAMESPACE 339
#define TK_REINTERPRET_CAST 340
#define TK_STATIC_CAST 341
#define TK_USING 342
#define TK_TRUE 343
#define TK_FALSE 344
#define TK_TYPEID 345
#define TK_EXPORT 346
#define TK_MULT_ASSIGN 347
#define TK_DIV_ASSIGN 348
#define TK_MOD_ASSIGN 349
#define TK_ADD_ASSIGN 350
#define TK_SUB_ASSIGN 351
#define TK_SHL_ASSIGN 352
#define TK_SHR_ASSIGN 353
#define TK_AND_ASSIGN 354
#define TK_XOR_ASSIGN 355
#define TK_OR_ASSIGN 356
#define TK_LOGICAL_OR 357
#define TK_LOGICAL_AND 358
#define TK_LOGICAL_EQ 359
#define TK_LOGICAL_NE 360
#define TK_LESS_EQUAL 361
#define TK_GREATER_EQUAL 362
#define TK_SHL 363
#define TK_SHR 364
#define TK_INCREMENT 365
#define TK_DECREMENT 366
#define TK_ARROW 367
#define TK_ELLIPSIS 368
#define TK_DOT_STAR 369
#define TK_ARROW_STAR 370
#define TK_COLON_COLON 371
#define TK_AT_INTERFACE 372
#define TK_AT_IMPLEMENTATION 373
#define TK_AT_PROTOCOL 374
#define TK_AT_END 375
#define TK_AT_PRIVATE 376
#define TK_AT_PROTECTED 377
#define TK_AT_PUBLIC 378
#define TK_AT_CLASS 379
#define TK_AT_SELECTOR 380
#define TK_AT_ENCODE 381
#define TK_AT_DEFS 382
#define TK_SELF 383
#define TK_SUPER 384
#define TK_NEW_ARRAY 385
#define TK_DELETE_ARRAY 386
#define TK_UU_ALIGNOF_UU 387
#define TK_RESTRICT 388
#define TK_UU_ATTRIBUTE_UU 389
#define TK_UU_UUIDOF 390
#endif

#pragma pack(push, 2)
// 2.3.3: 0xA bytes, no tokenoffset (CParser_Setup memclrw(&cparser_fileoffset,
// 0xA); CInline_PackIFunctionData copies 0xA and sets is_inline at +8;
// CPrep_GetFileOffsetInfo 0x440C00 tracks and returns the line only)
struct FileOffsetInfo {
    struct CPrepFileInfo* file;
    SInt32 tokenline;
#if !OLD_IS(OLD_233)
    SInt32 tokenoffset;
#endif
    Boolean is_inline;
};

typedef union TData {
    struct HashNameNode* tkidentifier;
    CInt64 tkintconst;
    Float tkfloatconst;
    struct {
        char* data;
        SInt32 size;
    } tkstring;
} TData;
struct TStreamElement {
    SInt16 tokentype;
    SInt16 subtype;
    struct CPrepFileInfo* tokenfile;
    SInt32 tokenoffset;
    SInt32 tokenline;
    TData data;
};
struct TokenStream {
    SInt32 tokens;
    TStreamElement* firsttoken;
};
#pragma pack(pop)

#ifdef __cplusplus
}
#endif

#endif
#else
#ifndef COMPILER_TOKENS_H
#define COMPILER_TOKENS_H

#include "compiler/common.h"

#ifdef __cplusplus
extern "C" {
#endif

#if MWCC_ARM
// Token numbers in mwccarm b137, from its keyword table (0x5DED8E: name, token, flags): 3.0.1's
// with __decltype__ (284) before bool, restrict (300) and __attribute__ (301) among the
// qualifiers, __irq (311) and __ALIGN1__ .. __PACK__ (315 .. 322) before asm, so asm .. __alignof__
// are 11 higher; __uuidof is 404 and __static_assert 405. The calling-convention and Objective-C
// keywords are not in the table: their numbers are provisional.
#define TK_EOF 0
#define TK_EOL -7
#define TK_ILLEGAL -6
#define TK_STRING_WIDE -5
#define TK_STRING -4
#define TK_IDENTIFIER -3
#define TK_FLOATCONST -2
#define TK_INTCONST -1
#define TK_NOT 33
#define TK_BITAND 38
#define TK_BITOR 124
#define TK_COMPL 126
#define TK_AUTO 256
#define TK_REGISTER 257
#define TK_STATIC 258
#define TK_EXTERN 259
#define TK_TYPEDEF 260
#define TK_INLINE 261
#define TK_VOID 262
#define TK_CHAR 263
#define TK_SHORT 264
#define TK_INT 265
#define TK_LONG 266
#define TK_FLOAT 267
#define TK_DOUBLE 268
#define TK_SIGNED 269
#define TK_UNSIGNED 270
#define TK_STRUCT 271
#define TK_UNION 272
#define TK_ENUM 273
#define TK_CLASS 274
#define TK_CUSTOM_TYPE_113 275
#define TK_CUSTOM_TYPE_114 276
#define TK_UU_VEC2X32FLOAT_UU 277
#define TK_UU_FIXED_8X8_UU 277
#define TK_CUSTOM_TYPE_116 278
#define TK_CUSTOM_TYPE_117 279
#define TK_CUSTOM_TYPE_118 280
#define TK_CUSTOM_TYPE_119 281
#define TK_CUSTOM_TYPE_11A 282
#define TK_UU_VECTOR 0x7FFF // not a token in 3.0.1
#define TK_UU_TYPEOF_UU 283
#define TK_BOOL 285
#define TK_WCHAR_T 286
#define TK_U_COMPLEX 287
#define TK_U_IMAGINARY 288
#define TK_TYPENAME 289
#define TK_CONST 290
#define TK_VOLATILE 291
#define TK_PASCAL 292
#define TK_UU_DECLSPEC 293
#define TK_UU_STDCALL 294
#define TK_UU_CDECL 295
#define TK_UU_FASTCALL 296
#define TK_UU_3DCALL 297
#define TK_UU_SSECALL 298
#define TK_UU_SSE2CALL 299
#define TK_UU_FLOATCALL 296
#define TK_UU_FAR 302
#define TK_EXPLICIT 303
#define TK_MUTABLE 304
#define TK_ONEWAY 305
#define TK_IN 306
#define TK_INOUT 307
#define TK_OUT 308
#define TK_BYCOPY 309
#define TK_BYREF 310
#define TK_ASM 323
#define TK_CASE 324
#define TK_DEFAULT 325
#define TK_IF 326
#define TK_ELSE 327
#define TK_SWITCH 328
#define TK_WHILE 329
#define TK_DO 330
#define TK_FOR 331
#define TK_GOTO 332
#define TK_CONTINUE 333
#define TK_BREAK 334
#define TK_RETURN 335
#define TK_SIZEOF 336
#define TK_CATCH 337
#define TK_DELETE 338
#define TK_FRIEND 339
#define TK_NEW 340
#define TK_OPERATOR 341
#define TK_PRIVATE 342
#define TK_PROTECTED 343
#define TK_PUBLIC 344
#define TK_TEMPLATE 345
#define TK_THIS 346
#define TK_THROW 347
#define TK_TRY 348
#define TK_VIRTUAL 349
#define TK_INHERITED 350
#define TK_CONST_CAST 351
#define TK_DYNAMIC_CAST 352
#define TK_NAMESPACE 353
#define TK_REINTERPRET_CAST 354
#define TK_STATIC_CAST 355
#define TK_USING 356
#define TK_TRUE 357
#define TK_FALSE 358
#define TK_TYPEID 359
#define TK_EXPORT 360
#define TK_MULT_ASSIGN 361
#define TK_DIV_ASSIGN 362
#define TK_MOD_ASSIGN 363
#define TK_ADD_ASSIGN 364
#define TK_SUB_ASSIGN 365
#define TK_SHL_ASSIGN 366
#define TK_SHR_ASSIGN 367
#define TK_AND_ASSIGN 368
#define TK_XOR_ASSIGN 369
#define TK_OR_ASSIGN 370
#define TK_LOGICAL_OR 371
#define TK_LOGICAL_AND 372
#define TK_LOGICAL_EQ 373
#define TK_LOGICAL_NE 374
#define TK_LESS_EQUAL 375
#define TK_GREATER_EQUAL 376
#define TK_SHL 377
#define TK_SHR 378
#define TK_INCREMENT 379
#define TK_DECREMENT 380
#define TK_ARROW 381
#define TK_ELLIPSIS 382
#define TK_DOT_STAR 383
#define TK_ARROW_STAR 384
#define TK_COLON_COLON 385
#define TK_LESS_QUESTION 386 // GCC <? (minimum), gcc_extensions
#define TK_GREATER_QUESTION 387 // GCC >? (maximum), gcc_extensions
#define TK_AT_INTERFACE 388
#define TK_AT_IMPLEMENTATION 389
#define TK_AT_PROTOCOL 390
#define TK_AT_END 391
#define TK_AT_PRIVATE 392
#define TK_AT_PROTECTED 393
#define TK_AT_PUBLIC 394
#define TK_AT_CLASS 395
#define TK_AT_SELECTOR 396
#define TK_AT_ENCODE 397
#define TK_AT_DEFS 398
#define TK_SELF 399
#define TK_SUPER 400
#define TK_NEW_ARRAY 401
#define TK_DELETE_ARRAY 402
#define TK_UU_ALIGNOF_UU 403
#define TK_RESTRICT 300
#define TK_UU_ATTRIBUTE_UU 301
#define TK_UU_UUIDOF 404
#define TK_UU_DECLTYPE_UU 284
#define TK_UU_IRQ 311
#define TK_UU_ALIGN1_UU 315
#define TK_UU_ALIGN2_UU 316
#define TK_UU_ALIGN4_UU 317
#define TK_UU_ALIGN8_UU 318
#define TK_UU_ALIGN16_UU 319
#define TK_UU_PACK1_UU 320
#define TK_UU_PACK2_UU 321
#define TK_UU_PACK_UU 322
#define TK_UU_STATIC_ASSERT 405
#elif MWCCPSP
// Token numbers in mwccpsp 3.0.1, derived from the keyword table and the
// operator scanners in the original (CPrepTokenizer). Relative to mweppc:
// __vector removed, __3dcall/__ssecall/__sse2call added after __fastcall,
// __fixed__8x8 reuses __vec2x32float__'s slot (277),
// and GCC's <? and >? follow TK_COLON_COLON (seen in tless/tgrea).
#define TK_EOF 0
#define TK_EOL -7
#define TK_ILLEGAL -6
#define TK_STRING_WIDE -5
#define TK_STRING -4
#define TK_IDENTIFIER -3
#define TK_FLOATCONST -2
#define TK_INTCONST -1
#define TK_NOT 33
#define TK_BITAND 38
#define TK_BITOR 124
#define TK_COMPL 126
#define TK_AUTO 256
#define TK_REGISTER 257
#define TK_STATIC 258
#define TK_EXTERN 259
#define TK_TYPEDEF 260
#define TK_INLINE 261
#define TK_VOID 262
#define TK_CHAR 263
#define TK_SHORT 264
#define TK_INT 265
#define TK_LONG 266
#define TK_FLOAT 267
#define TK_DOUBLE 268
#define TK_SIGNED 269
#define TK_UNSIGNED 270
#define TK_STRUCT 271
#define TK_UNION 272
#define TK_ENUM 273
#define TK_CLASS 274
#define TK_CUSTOM_TYPE_113 275
#define TK_CUSTOM_TYPE_114 276
#define TK_UU_VEC2X32FLOAT_UU 277
#define TK_UU_FIXED_8X8_UU 277
#define TK_CUSTOM_TYPE_116 278
#define TK_CUSTOM_TYPE_117 279
#define TK_CUSTOM_TYPE_118 280
#define TK_CUSTOM_TYPE_119 281
#define TK_CUSTOM_TYPE_11A 282
#define TK_UU_VECTOR 0x7FFF // not a token in 3.0.1
#define TK_UU_TYPEOF_UU 283
#define TK_BOOL 284
#define TK_WCHAR_T 285
#define TK_U_COMPLEX 286
#define TK_U_IMAGINARY 287
#define TK_TYPENAME 288
#define TK_CONST 289
#define TK_VOLATILE 290
#define TK_PASCAL 291
#define TK_UU_DECLSPEC 292
#define TK_UU_STDCALL 293
#define TK_UU_CDECL 294
#define TK_UU_FASTCALL 295
#define TK_UU_3DCALL 296
#define TK_UU_SSECALL 297
#define TK_UU_SSE2CALL 298
#define TK_UU_FLOATCALL 295
#define TK_UU_FAR 299
#define TK_EXPLICIT 300
#define TK_MUTABLE 301
#define TK_ONEWAY 302
#define TK_IN 303
#define TK_INOUT 304
#define TK_OUT 305
#define TK_BYCOPY 306
#define TK_BYREF 307
#define TK_ASM 312
#define TK_CASE 313
#define TK_DEFAULT 314
#define TK_IF 315
#define TK_ELSE 316
#define TK_SWITCH 317
#define TK_WHILE 318
#define TK_DO 319
#define TK_FOR 320
#define TK_GOTO 321
#define TK_CONTINUE 322
#define TK_BREAK 323
#define TK_RETURN 324
#define TK_SIZEOF 325
#define TK_CATCH 326
#define TK_DELETE 327
#define TK_FRIEND 328
#define TK_NEW 329
#define TK_OPERATOR 330
#define TK_PRIVATE 331
#define TK_PROTECTED 332
#define TK_PUBLIC 333
#define TK_TEMPLATE 334
#define TK_THIS 335
#define TK_THROW 336
#define TK_TRY 337
#define TK_VIRTUAL 338
#define TK_INHERITED 339
#define TK_CONST_CAST 340
#define TK_DYNAMIC_CAST 341
#define TK_NAMESPACE 342
#define TK_REINTERPRET_CAST 343
#define TK_STATIC_CAST 344
#define TK_USING 345
#define TK_TRUE 346
#define TK_FALSE 347
#define TK_TYPEID 348
#define TK_EXPORT 349
#define TK_MULT_ASSIGN 350
#define TK_DIV_ASSIGN 351
#define TK_MOD_ASSIGN 352
#define TK_ADD_ASSIGN 353
#define TK_SUB_ASSIGN 354
#define TK_SHL_ASSIGN 355
#define TK_SHR_ASSIGN 356
#define TK_AND_ASSIGN 357
#define TK_XOR_ASSIGN 358
#define TK_OR_ASSIGN 359
#define TK_LOGICAL_OR 360
#define TK_LOGICAL_AND 361
#define TK_LOGICAL_EQ 362
#define TK_LOGICAL_NE 363
#define TK_LESS_EQUAL 364
#define TK_GREATER_EQUAL 365
#define TK_SHL 366
#define TK_SHR 367
#define TK_INCREMENT 368
#define TK_DECREMENT 369
#define TK_ARROW 370
#define TK_ELLIPSIS 371
#define TK_DOT_STAR 372
#define TK_ARROW_STAR 373
#define TK_COLON_COLON 374
#define TK_LESS_QUESTION 375 // GCC <? (minimum), gcc_extensions
#define TK_GREATER_QUESTION 376 // GCC >? (maximum), gcc_extensions
#define TK_AT_INTERFACE 377
#define TK_AT_IMPLEMENTATION 378
#define TK_AT_PROTOCOL 379
#define TK_AT_END 380
#define TK_AT_PRIVATE 381
#define TK_AT_PROTECTED 382
#define TK_AT_PUBLIC 383
#define TK_AT_CLASS 384
#define TK_AT_SELECTOR 385
#define TK_AT_ENCODE 386
#define TK_AT_DEFS 387
#define TK_SELF 388
#define TK_SUPER 389
#define TK_NEW_ARRAY 390
#define TK_DELETE_ARRAY 391
#define TK_UU_ALIGNOF_UU 392
#define TK_RESTRICT 393
#define TK_UU_ATTRIBUTE_UU 394
#define TK_UU_UUIDOF 395
#else
#define TK_EOF 0
#define TK_EOL -7
#define TK_ILLEGAL -6
#define TK_STRING_WIDE -5
#define TK_STRING -4
#define TK_IDENTIFIER -3
#define TK_FLOATCONST -2
#define TK_INTCONST -1
#define TK_NOT 33
#define TK_BITAND 38
#define TK_BITOR 124
#define TK_COMPL 126
#define TK_AUTO 256
#define TK_REGISTER 257
#define TK_STATIC 258
#define TK_EXTERN 259
#define TK_TYPEDEF 260
#define TK_INLINE 261
#define TK_VOID 262
#define TK_CHAR 263
#define TK_SHORT 264
#define TK_INT 265
#define TK_LONG 266
#define TK_FLOAT 267
#define TK_DOUBLE 268
#define TK_SIGNED 269
#define TK_UNSIGNED 270
#define TK_STRUCT 271
#define TK_UNION 272
#define TK_ENUM 273
#define TK_CLASS 274
#define TK_CUSTOM_TYPE_113 275
#define TK_CUSTOM_TYPE_114 276
#define TK_UU_VEC2X32FLOAT_UU 277
#define TK_CUSTOM_TYPE_116 278
#define TK_CUSTOM_TYPE_117 279
#define TK_CUSTOM_TYPE_118 280
#define TK_CUSTOM_TYPE_119 281
#define TK_CUSTOM_TYPE_11A 282
#define TK_UU_VECTOR 283
#define TK_UU_TYPEOF_UU 284
#define TK_BOOL 285
#define TK_WCHAR_T 286
#define TK_U_COMPLEX 287
#define TK_U_IMAGINARY 288
#define TK_TYPENAME 289
#define TK_CONST 290
#define TK_VOLATILE 291
#define TK_PASCAL 292
#define TK_UU_DECLSPEC 293
#define TK_UU_STDCALL 294
#define TK_UU_CDECL 295
#define TK_UU_FASTCALL 296
#define TK_UU_FLOATCALL 296
#define TK_UU_FAR 297
#define TK_EXPLICIT 298
#define TK_MUTABLE 299
#define TK_ONEWAY 300
#define TK_IN 301
#define TK_INOUT 302
#define TK_OUT 303
#define TK_BYCOPY 304
#define TK_BYREF 305
#define TK_ASM 310
#define TK_CASE 311
#define TK_DEFAULT 312
#define TK_IF 313
#define TK_ELSE 314
#define TK_SWITCH 315
#define TK_WHILE 316
#define TK_DO 317
#define TK_FOR 318
#define TK_GOTO 319
#define TK_CONTINUE 320
#define TK_BREAK 321
#define TK_RETURN 322
#define TK_SIZEOF 323
#define TK_CATCH 324
#define TK_DELETE 325
#define TK_FRIEND 326
#define TK_NEW 327
#define TK_OPERATOR 328
#define TK_PRIVATE 329
#define TK_PROTECTED 330
#define TK_PUBLIC 331
#define TK_TEMPLATE 332
#define TK_THIS 333
#define TK_THROW 334
#define TK_TRY 335
#define TK_VIRTUAL 336
#define TK_INHERITED 337
#define TK_CONST_CAST 338
#define TK_DYNAMIC_CAST 339
#define TK_NAMESPACE 340
#define TK_REINTERPRET_CAST 341
#define TK_STATIC_CAST 342
#define TK_USING 343
#define TK_TRUE 344
#define TK_FALSE 345
#define TK_TYPEID 346
#define TK_EXPORT 347
#define TK_MULT_ASSIGN 348
#define TK_DIV_ASSIGN 349
#define TK_MOD_ASSIGN 350
#define TK_ADD_ASSIGN 351
#define TK_SUB_ASSIGN 352
#define TK_SHL_ASSIGN 353
#define TK_SHR_ASSIGN 354
#define TK_AND_ASSIGN 355
#define TK_XOR_ASSIGN 356
#define TK_OR_ASSIGN 357
#define TK_LOGICAL_OR 358
#define TK_LOGICAL_AND 359
#define TK_LOGICAL_EQ 360
#define TK_LOGICAL_NE 361
#define TK_LESS_EQUAL 362
#define TK_GREATER_EQUAL 363
#define TK_SHL 364
#define TK_SHR 365
#define TK_INCREMENT 366
#define TK_DECREMENT 367
#define TK_ARROW 368
#define TK_ELLIPSIS 369
#define TK_DOT_STAR 370
#define TK_ARROW_STAR 371
#define TK_COLON_COLON 372
#define TK_AT_INTERFACE 373
#define TK_AT_IMPLEMENTATION 374
#define TK_AT_PROTOCOL 375
#define TK_AT_END 376
#define TK_AT_PRIVATE 377
#define TK_AT_PROTECTED 378
#define TK_AT_PUBLIC 379
#define TK_AT_CLASS 380
#define TK_AT_SELECTOR 381
#define TK_AT_ENCODE 382
#define TK_AT_DEFS 383
#define TK_SELF 384
#define TK_SUPER 385
#define TK_NEW_ARRAY 386
#define TK_DELETE_ARRAY 387
#define TK_UU_ALIGNOF_UU 388
#define TK_RESTRICT 389
#define TK_UU_ATTRIBUTE_UU 390
#define TK_UU_UUIDOF 391
#endif

#if !MWCCPSP || MWCC_ARM // 3.0.1: natural alignment (FileOffsetInfo is 16 bytes: CParser_Setup)
#pragma pack(push, 2)
#endif
struct FileOffsetInfo {
    struct CPrepFileInfo* file;
    SInt32 tokenline;
    SInt32 tokenoffset;
#if !MWCC_ARM
    // b137 has no is_inline: its file offsets are 0xC bytes (CI_Action is 0x26 with the kind at
    // +0x24, 0x44DCE0; the IR stream writes them as a pointer and 8 bytes, 0x4B7880)
    Boolean is_inline;
#endif
};

typedef union TData {
    struct HashNameNode* tkidentifier;
    CInt64 tkintconst;
    Float tkfloatconst;
    struct {
        char* data;
        SInt32 size;
    } tkstring;
} TData;
#if MWCC_ARM
// b137: 0x1C bytes (lex copies 7 words): the token data at +4, the string flags at +0xC (bit 0,
// a pascal string), the source position at +0xE, and at +0x1A a flag that lex copies to a parser
// global (0x466DD0). The order of the position fields is provisional, as in VarDefLoc
struct TStreamElement {
    SInt16 tokentype;
    SInt16 subtype;
    TData data;
    UInt8 stringflags;
    struct CPrepFileInfo* tokenfile;
    SInt32 tokenoffset;
    SInt32 tokenline;
    UInt8 spaceskip; // +0x1A: white space before it (lex copies it to spaceskip)
    UInt8 linestart; // +0x1B: the first on its line
};
#else
struct TStreamElement {
    SInt16 tokentype;
    SInt16 subtype;
    struct CPrepFileInfo* tokenfile;
    SInt32 tokenoffset;
    SInt32 tokenline;
    TData data;
};
#endif
struct TokenStream {
    SInt32 tokens;
    TStreamElement* firsttoken;
};
#if MWCC_ARM
// b137 keeps a definition point as the 12-byte position alone (VarInfo, TemplateFunction,
// symdecltoken); TSTREAM_POS_TOKEN reads one as a stream element, whose position fields are the
// same, in the same order (only those fields may be read through it)
typedef struct TStreamPos {
    struct CPrepFileInfo* tokenfile;
    SInt32 tokenoffset;
    SInt32 tokenline;
} TStreamPos;
#define TSTREAM_POS_TOKEN(pos) \
    ((TStreamElement*)((char*)(pos) - (size_t)&((TStreamElement*)0)->tokenfile))
#endif
#if !MWCCPSP || MWCC_ARM
#pragma pack(pop)
#endif

#ifdef __cplusplus
}
#endif

#endif
#endif
