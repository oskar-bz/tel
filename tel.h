#pragma once
#include <stdbool.h>

typedef char s8;
typedef short s16;
typedef int s32;
typedef long long s64;
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef float f32;
typedef double f64;

#define null NULL

#define KiB(n) (n*1024)
#define MiB(n) (n*1048576)
#define GiB(n) (n*1073741824)

#define reinterpret(type, val) (*(type *)&val)
#define advance_ptr(ptr, by) (__typeof__(ptr))((u8*)ptr + by)
#define for_to(i, to) for (s32 i = 0; i < to; ++i)
#define todo() printf("%s:%d ERROR Not implemented yet!\n", __FILE__, __LINE__)
#define unreachable() printf("%s:%d ERROR Unreachable!\n", __FILE__, __LINE__) 


/* === ARENAS === */
typedef struct Allocator Allocator;
typedef struct Arena Arena;
typedef struct ArenaMarker ArenaMarker;
typedef struct PoolAllocator PoolAllocator;
typedef struct Hashmap Hashmap;
typedef struct HashmapEntry HashmapEntry;

typedef struct TelString TelString;

typedef struct TelObj TelObj;
typedef struct TelCtx TelCtx;
typedef struct TelScope TelScope;
typedef struct TelFunc TelFunc;
typedef TelObj* (*TelCFunc)(TelCtx* ctx, TelObj* args, u32 argc);
typedef struct TelCFuncTable TelCFuncTable;
typedef enum TelStatus TelStatus;
typedef enum TelType TelType;

struct ArenaMarker {
  ArenaMarker* prev;
};

struct Arena {
  u8* data;
  u8* cur;
  u8* end;
  ArenaMarker* last_marker;
};

Allocator arena_make(Allocator* allocator, u64 size);
void arena_delete(Arena* a);

u8* arena_alloc(void* a, u64 size); 
void arena_free(void* a, u8* ptr);
void arena_push_section(Arena* a);
void arena_pop_section(Arena* a);
void arena_reset(Arena* a);
void arena_free_last(Arena* a, u64 size);

#define arena_alloc_struct(a, s) (s*)arena_alloc((a), sizeof(s))
#define arena_free_struct(a, s) arena_free_last((a), sizeof(s))

/* === Pool-Allocator === */
struct PoolAllocator {
  u32 element_size;
  u8* data;  
  
  u32 first_free; // index into array, *1* based so that 0 denotes null
  u32 cap;
  u32 used;
};

Allocator pa_make(Allocator* allocator, u32 element_size, u32 element_count);
void pa_delete(Allocator* a, PoolAllocator* pa);

u8* pa_get(PoolAllocator* pa, u32 i);
u8* pa_alloc(void* pa, u64 size);
void pa_free(void* pa, u8* ptr);
void pa_reset(PoolAllocator* pa);

struct Allocator {
  u8* (*alloc)(void* state, u64 size);
  void (*free)(void* state, u8* ptr);
  void* state;
};

u8* tel_alloc(Allocator* a, u64 size);
void tel_free(Allocator* a, u8* ptr);

/* === HASHMAP === */
struct HashmapEntry {
  u32 key;
  u8 data[];
};

struct Hashmap {
  Allocator* alloc;
  HashmapEntry* data;
  u32 element_size;
  u32 cap, used;
};

Hashmap hm_make(Allocator* alloc, u32 element_size, u32 cap);
void hm_destroy(Hashmap* hm);

u32 hm_hash(char *key, u32 len);

u8* hm_set(Hashmap* hm, u32 key);
u8* hm_get(Hashmap* hm, u32 key);
void hm_unset(Hashmap* hm, u32 key);
u8* hm_sets(Hashmap* hm, char* key, u32 len);
u8* hm_gets(Hashmap* hm, char* key, u32 len);
void hm_unsets(Hashmap* hm, char* key, u32 len);

/* === STRING === */
// Always null-terminated. 
struct TelString {
  u32 cap;
  u32 len;
  char data[]; 
};

TelString* telstring_make(Allocator* alloc, u32 cap);
TelString* telstring_from_cstr(Allocator* alloc, char* str, u32 len);
#define telstring_from_lit(alloc, str) telstring_from_cstr(alloc, str, sizeof(str)-1)

/* === TEL === */
// Constants
#define TEL_ERRMSG_LEN 512
#define TEL_DEFAULT_PA_AMOUNT 1024

enum TelStatus {
  TEL_OK = 0,
  TEL_ERR_OUT_OF_MEM,
  TEL_ERR_UNEXPECTED_CHAR,
  TEL_ERR_UNEXPECTED_EOF,
  TEL_ERR_MISSING_EXPONENT,
  TEL_ERR_LITERAL_TOO_BIG,
  TEL_ERR_EMPTY_LIT,
  TEL_ERR_EXPECTED_RPAREN,
  TEL_ERR_REFCOUNT_OVERFLOW,
  TEL_ERR_NOT_CALLABLE,
  TEL_ERR_NOT_ENOUGH_ARGUMENTS,
  TEL_ERR_WRONG_TYPE,
  TEL_ERR_WRONG_ARITY,
};

struct TelScope {
  Hashmap vars;
  TelScope* upper;
};

struct TelCFuncTable {
  char* key;
  TelCFunc func;
  u64 len;
};

struct TelCtx {
  Allocator arena;
  Allocator pa;
  
  TelString* filename;
  u32 curline, curcol;
  char* cur;
  u32 errline, errcol;
  TelStatus status;
  TelString* err_msg; 
  TelScope* cur_env;
  Hashmap hash_to_string;

  TelObj* true_obj;
  TelObj* false_obj;
  TelObj* nil_obj;
};

enum TelType {
  TEL_PAIR,
  TEL_DOUBLE,
  TEL_STRING,
  TEL_SYMBOL,
  TEL_KEYWORD,
  TEL_MAP,
  TEL_FUNC, // 0b110
  TEL_CFUNC, // 0b111
};

struct TelFunc {
  TelObj* body;
  u32 argc;
  u32 arg_names[]; 
};

  
struct TelObj {
  union {
    struct {
      union {
        float num;
        s32 inum;
        u32 hash;
      } as;
      u32 pad;
    } val;
    u64 car; // 56 bits pointer + 8 bit refcount 
  };
  TelObj* cdr;
};

#define telobj_getval(obj) (obj->car >> 32)

TelCtx tel_init(Allocator* a, u32 pa_amount);
TelObj* tel_parse(TelCtx* ctx, TelString* str);
TelObj* tel_eval(TelCtx* ctx, TelObj* program);
TelObj* tel_run(TelCtx* ctx, TelString* str);

TelString* tel_serialize(TelCtx* ctx, TelObj* obj);

void _tel_error(TelCtx* ctx, const char* file, u32 line, u32 col, TelStatus kind, char* format, ...);
#define tel_error_internalf(ctx, kind, format, ...) _tel_error(ctx, __FILE__, __LINE__, 0, kind, format, __VA_ARGS__)
#define tel_error_internal(ctx, kind, format) _tel_error(ctx, __FILE__, __LINE__, 0, kind, format)
#define tel_errorf(ctx, kind, format, ...) _tel_error(ctx, ctx->filename->data, ctx->curline, ctx->curcol, kind, format, __VA_ARGS__)
#define tel_error(ctx, kind, format) _tel_error(ctx, ctx->filename->data, ctx->curline, ctx->curcol, kind, format)

TelObj* telobj_make(TelCtx* ctx, TelType type);
TelObj* tel_cons(TelCtx* ctx, TelObj* car, TelObj* cdr);

inline TelObj* tel_car(TelObj* obj) {
  return (TelObj*)(obj->car >> 8);
}
inline TelObj* tel_cdr(TelObj* obj) {
  return (TelObj*)((u64)obj->cdr & (~(u64)0b111));
}
inline void tel_setcar(TelObj* obj, TelObj* new_car) {
  obj->car = ((u64)new_car << 8) + (obj->car & 0xFF);
}
inline void tel_setcdr(TelObj* obj, TelObj* new_cdr) {
  // NOTE: Overwriting the type is wanted, since if we set the cdr, the object is always a pair
  obj->cdr = new_cdr;
}
inline void tel_settype(TelObj* obj, TelType type) {
  obj->cdr = (TelObj*)((u64)tel_cdr(obj) | (type&0b111));
}
inline TelType tel_gettype(TelObj* obj) {
  return (TelType)((u64)obj->cdr & 0b111);
}
inline bool tel_retain(TelCtx* ctx, TelObj* obj) {
  u32 refcount = obj->car & 0xFF;
  if (refcount == 0xFF) {
    tel_error(ctx, TEL_ERR_REFCOUNT_OVERFLOW, "Object was referenced by over 255 Objects. This is currently not possible");
    return false;
  }

  refcount += 1;
  obj->car = obj->car | (refcount&0xFF);
  return true;
}

inline void tel_release(TelCtx* ctx, TelObj* obj) {
  u32 refcount = obj->car & 0xFF;
  refcount--;
  if (refcount == 0) {
    tel_free(&ctx->pa, (u8*)obj);
  }
}

// === STD ===
TelObj* tel_add(TelCtx* ctx, TelObj* args, u32 argc);
TelObj* tel_sub(TelCtx* ctx, TelObj* args, u32 argc);
TelObj* tel_mul(TelCtx* ctx, TelObj* args, u32 argc);
TelObj* tel_div(TelCtx* ctx, TelObj* args, u32 argc);
