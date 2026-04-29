#include "tel.h"
#include <memory.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

#include <string.h>

/* == ARENAS == */
Allocator arena_make(Allocator *base, u64 size) {
  Allocator result = {0};
  Arena *a = (Arena *)tel_alloc(base, sizeof(Arena));
  if (a == null) {
    return result;
  }

  if (size == 0) {
    size = KiB(4);
  }

  a->data = malloc(size);
  a->end = a->data + size;
  a->cur = a->data;
  result.alloc = arena_alloc;
  result.free = arena_free;
  result.state = a;
  return result;
}

void arena_delete(Arena *a) { free(a->data); }

u8 *arena_alloc(void *state, u64 size) {
  Arena *a = (Arena *)state;
  u8 *result = a->cur;
  a->cur += size;
  if (a->cur > a->end) {
    // TODO: what to do about this
    printf("Failed to allocate %llu bytes, Arena too small", size);
    exit(-1);
  }
  return result;
}

void arena_free(void *a, u8 *ptr) {
  (void)a;
  (void)ptr;
  return;
}

void arena_push_section(Arena *a) {
  ArenaMarker *m = arena_alloc_struct(a, ArenaMarker);
  m->prev = a->last_marker;
  a->last_marker = m;
}

void arena_pop_section(Arena *a) {
  if (a->last_marker == null)
    return;

  a->cur = (u8 *)a->last_marker;
  a->last_marker = a->last_marker->prev;
}

void arena_reset(Arena *a) { a->cur = a->data; }

void arena_free_last(Arena *a, u64 size) {
  a->cur -= size;
  a->cur = (u8 *)max((u64)a->cur, (u64)a->data);
}

/* == Pool Allocator == */
u8 *pa_get(PoolAllocator *pa, u32 i) {
  if (i >= pa->cap)
    return null;

  return pa->data + (pa->element_size * i);
}

u8 *pa_alloc(void *state, u64 size) {
  PoolAllocator *pa = (PoolAllocator *)state;
  (void)size;
  if (pa->first_free == 0)
    return null;
  u8 *result = pa_get(pa, pa->first_free - 1);
  pa->first_free = *(u32 *)result;
  return result;
}

void pa_free(void *state, u8 *ptr) {
  PoolAllocator *pa = (PoolAllocator *)state;
  const u64 diff = (u64)ptr - (u64)pa->data;
  const u64 index = diff / pa->element_size;
  if (index >= pa->cap)
    return;

  if (pa->first_free - 1 > index) {
    u32 *cur = (u32 *)pa_get(pa, index);
    *cur = pa->first_free;
    pa->first_free = index + 1;
    return;
  }

  u32 *last = null;
  u32 cur_i = pa->first_free - 1;
  u32 *cur = (u32 *)pa_get(pa, cur_i);
  while (true) {
    last = cur;
    cur_i = *cur;
    if (cur_i > index) {
      break;
    }
    cur_i--;
    cur = (u32 *)pa_get(pa, cur_i);
  }
  // adjust next pointers
  *last = index + 1;
  cur = (u32 *)pa_get(pa, index);
  *cur = cur_i;
  return;
}

void pa_reset(PoolAllocator *pa) {
  u32 last = 0;
  u8 *p = pa_get(pa, pa->cap - 1);
  for (s64 i = pa->cap - 1; i >= 0; --i) {
    *(u32 *)p = last;
    last = i + 1;
    p -= pa->element_size;
  }
  pa->first_free = 1;
}

Allocator pa_make(Allocator *base, u32 element_size, u32 element_count) {
  Allocator result = {0};

  PoolAllocator *pa = (PoolAllocator *)tel_alloc(base, sizeof(PoolAllocator));
  if (pa == null) {
    return result;
  }
  pa->element_size = max(element_size, sizeof(u32));
  pa->cap = element_count;
  pa->used = 0;
  pa->data = tel_alloc(base, element_size * element_count);
  if (pa->data == null)
    return result;
  pa_reset(pa);
  result.alloc = pa_alloc;
  result.free = pa_free;
  result.state = pa;
  return result;
}

void pa_delete(Allocator *a, PoolAllocator *pa) { tel_free(a, pa->data); }

/* === STRING === */
TelString *telstring_make(Allocator *base, u32 cap) {
  TelString *result = (TelString *)tel_alloc(base, sizeof(TelString) + cap + 1);
  result->data[0] = 0;
  result->cap = cap;
  result->len = 0;
  return result;
}

// len is excluding the zero terminator
TelString *telstring_from_cstr(Allocator *alloc, char *str, u32 len) {
  if (len == 0) {
    len = strlen(str);
  }

  TelString *result =
      (TelString *)tel_alloc(alloc, sizeof(TelString) + len + 1);
  memcpy_s(result->data, len + 1, str, len);
  result->cap = len;
  result->len = len;
  result->data[len] = 0;
  return result;
}

/* === HASHMAP === */
Hashmap hm_make(Allocator *alloc, u32 element_size, u32 cap) {
  Hashmap result;
  result.element_size = sizeof(HashmapEntry) + max(element_size, 4);
  result.cap = max(10, cap);
  result.data = (HashmapEntry *)tel_alloc(alloc, result.element_size * cap);
  memset(result.data, 0, result.element_size * cap);
  result.alloc = alloc;
  result.used = 0;
  return result;
}

void hm_destroy(Hashmap *hm) { tel_free(hm->alloc, (u8 *)hm->data); }

// uses linear probing with offset 1
u8 *hm_set(Hashmap *hm, u32 key) {
  if (hm->used == hm->cap) {
    // TODO: resize hashmap
    printf("ERROR: Resizing of Hashmap is not implemented yet!");
    exit(-1);
  }

  u32 index = key % hm->cap;
  HashmapEntry *cur = advance_ptr(hm->data, index * hm->element_size);
  HashmapEntry *end = advance_ptr(hm->data, (hm->cap - 1) * hm->element_size);
  while (cur->key != 0 && cur->key != key) {
    cur = advance_ptr(cur, hm->element_size);
    if (cur >= end)
      cur = hm->data;
  }

  cur->key = key;
  return cur->data;
}

u8 *hm_get(Hashmap *hm, u32 key) {
  u32 index = key % hm->cap;
  HashmapEntry *cur = advance_ptr(hm->data, index * hm->element_size);
  HashmapEntry *end = advance_ptr(hm->data, hm->cap * hm->element_size);
  HashmapEntry *start = cur;
  while (cur->key != key) {
    if (cur->key == 0 || cur == start) {
      return null;
    }
    cur = advance_ptr(cur, hm->element_size);
    if (cur > end)
      cur = hm->data;
  }
  return cur->data;
}

void hm_unset(Hashmap *hm, u32 key) {
  u8 *b = hm_get(hm, key);
  if (b == null)
    return;
  HashmapEntry *e = (HashmapEntry *)advance_ptr(b, -sizeof(HashmapEntry));
  e->key = 0;
}

u32 hm_hash(char *key, u32 len) {
  const u32 magic_prime = 0x01000193;
  u32 hash = 0x811C9DC5;
  char *start = key;
  char *end = key + len;

  for (; start <= end; start++) {
    hash = (hash ^ *start) * magic_prime;
  }
  return hash;
}

u8 *hm_sets(Hashmap *hm, char *key, u32 len) {
  u32 hash = hm_hash(key, len);
  return hm_set(hm, hash);
}

u8 *hm_gets(Hashmap *hm, char *key, u32 len) {
  u32 hash = hm_hash(key, len);
  return hm_get(hm, hash);
}

void hm_unsets(Hashmap *hm, char *key, u32 len) {
  u32 hash = hm_hash(key, len);
  return hm_unset(hm, hash);
}

/* === TEL === */

// CONSTANTS
const char* teltype_strings[] = {
  "TEL_PAIR",
  "TEL_DOUBLE",
  "TEL_STRING",
  "TEL_SYMBOL",
  "TEL_KEYWORD",
  "TEL_MAP",
  "TEL_FUNC", 
  "TEL_CFUNC", 
};

const u32 TRUE_HASH = 877800319;
const u32 FALSE_HASH = 3009635720;
const u32 NIL_HASH = 1696652164;

u8 *tel_alloc(Allocator *a, u64 size) { return a->alloc(a->state, size); }

void tel_free(Allocator *a, u8 *ptr) { return a->free(a->state, ptr); }

void _tel_error(TelCtx *ctx, const char *file, u32 line, u32 col,
                TelStatus kind, char *format, ...) {
  ctx->errline = line;
  ctx->errcol = col;
  va_list args;
  va_start(args, format);
  vsnprintf(ctx->err_msg->data, TEL_ERRMSG_LEN, format, args);
  ctx->status = kind;
}

#define cur() (*ctx->cur)

static char peek(TelCtx *ctx) {
  if (cur() != 0) {
    return *(ctx->cur + 1);
  } else
    return 0;
}

static bool advance(TelCtx *ctx) {
  if (*ctx->cur == 0)
    return true;

  ctx->cur++;
  ctx->curcol++;
  return *ctx->cur == '\0';
}

static bool whitespace(char c) {
  return c == ' ' || c == '\f' || c == '\n' || c == '\r' || c == '\t' ||
         c == '\v';
}

static bool whitespace_nn(char c) {
  return c == ' ' || c == '\f' || c == '\t' || c == '\v';
}

static bool valid_ident_start(char c) {
  if (c >= 'A' && c <= 'Z')
    return true;
  if (c >= 'a' && c <= 'z')
    return true;
  if (c > ':' && c <= '?' && c != ';')
    return true;
  if (c >= '!' && c <= '/' && c != '\'' && c != ',' && c != '(' && c != ')' &&
      c != '\"')
    return true;
  return false;
}

static bool valid_ident(char c) {
  if (valid_ident_start(c))
    return true;
  return (c >= '0' && c <= '9') || c == ':';
}

static bool skip_whitespace(TelCtx *ctx) {
  while (true) {
    if (cur() == '\r') {
      bool eof = advance(ctx);
      if (eof)
        return true;
      eof = advance(ctx);
      if (eof)
        return true;
      ctx->curline++;
      ctx->curcol = 1;
    } else if (cur() == '\n') {
      bool eof = advance(ctx);
      if (eof)
        return eof;
      ctx->curline++;
      ctx->curcol = 1;
    }
    if (!whitespace_nn(cur())) {
      return false;
    }
    bool eof = advance(ctx);
    if (eof)
      return true;
  }
}

static TelObj *parse_symbol(TelCtx *ctx, bool allow_keywords) {
  if (!valid_ident_start(cur())) {
    tel_error(ctx, TEL_ERR_UNEXPECTED_CHAR, "Unexpected character");
    return null;
  }

  char *start = ctx->cur;
  advance(ctx);
  while (valid_ident(cur())) {
    advance(ctx);
  }
  char *end = ctx->cur;
  u32 len = (u64)end - (u64)start;
  TelString *ts = telstring_from_cstr(&ctx->arena, start, len);

  u32 hash = hm_hash(ts->data, ts->len);
  if (allow_keywords) {
    if (hash == TRUE_HASH) {
      return ctx->true_obj;
    } else if (hash == FALSE_HASH) {
      return ctx->false_obj;
    } else if (hash == NIL_HASH) {
      return ctx->nil_obj;
    }
  }
  TelObj *result = telobj_make(ctx, TEL_SYMBOL);
  result->val.as.hash = hash;
  TelString **b = (TelString **)hm_set(&ctx->hash_to_string, hash);
  *b = ts;
  return result;
}

char is_valid_int(char c) { return (c >= '0' && c <= '9') || c == '_'; }

bool is_valid_hex_digit(char c) {
  if (is_valid_int(c))
    return true;
  if (c >= 'a' && c <= 'f')
    return true;
  if (c >= 'A' && c <= 'F')
    return true;
  return false;
}

TelObj *parse_hex(TelCtx *ctx) {
  s64 result = 0;
  if (!is_valid_hex_digit(peek(ctx))) {
    advance(ctx);
    tel_error(ctx, TEL_ERR_EMPTY_LIT, "Empty hex literal.");
    return null;
  }
  while (true) {
    advance(ctx);
    if (is_valid_int(cur())) {
      result *= 16;
      result += cur() - '0';
    } else if (cur() >= 'a' && cur() <= 'f') {
      result *= 16;
      result += (cur() - 'a') + 10;
    } else if (cur() >= 'A' && cur() <= 'F') {
      result *= 16;
      result += (cur() - 'A') + 10;
    } else if (cur() != '_')
      break;
  }
  TelObj *r = telobj_make(ctx, TEL_DOUBLE);
  r->val.as.num = result;
  return r;
}

TelObj *parse_bin(TelCtx *ctx) {
  u32 start_col = ctx->curcol - 1;
  s64 result = 0;
  if (peek(ctx) != '0' && peek(ctx) != '1') {
    advance(ctx);
    tel_error(ctx, TEL_ERR_EMPTY_LIT, "Empty binary literal.");
    return null;
  }
  while (true) {
    if (cur() == '1') {
      result <<= 1;
      result++;
    } else if (cur() == '0') {
      result <<= 1;
    } else if (cur() != '_')
      break;
  }
  TelObj *r = telobj_make(ctx, TEL_DOUBLE);
  r->val.as.num = result;
  return r;
}

static bool parse_int(TelCtx *ctx, u64 *result) {
  u64 last = 0;
  *result = 0;
  while (true) {
    if (cur() >= '0' && cur() <= '9') {
      *result *= 10;
      *result += cur() - '0';
      if (*result < last) {
        // overflow detected
        tel_error(ctx, TEL_ERR_LITERAL_TOO_BIG,
                  "Integer literal is too big (has to fit in a 32-bit IEE 754 "
                  "float).");
        return 0;
      }
      last = *result;
    } else if (cur() != '_')
      break;
    advance(ctx);
  }
  return true;
}

TelObj *parse_exponent(TelCtx *ctx, double result_d, u32 start_col) {
  advance(ctx);
  if (cur() == '-') {
    advance(ctx);
    if (cur() == '\0') {
      tel_error(
          ctx, TEL_ERR_MISSING_EXPONENT,
          "'e' in float literal has to be followed by an integer exponent.");
      return null;
    }
    u64 exponent;
    bool ok = parse_int(ctx, &exponent);
    if (!ok)
      return null;
    for (int i = 0; i < exponent; i++) {
      result_d /= 10.f;
    }
    TelObj *result = telobj_make(ctx, TEL_DOUBLE);
    result->val.as.num = result_d;
    return result;
  } else if (cur() == '+' || (cur() >= '0' && cur() <= '9')) {
    if (cur() == '+') {
      advance(ctx);
      if (cur() == '\0') {
        tel_error(
            ctx, TEL_ERR_MISSING_EXPONENT,
            "'e' in float literal has to be followed by an integer exponent.");
        return null;
      }
    }
    u64 exponent;
    bool ok = parse_int(ctx, &exponent);
    if (!ok)
      return null;
    for (int i = 0; i < exponent; i++) {
      result_d *= 10.f;
    }
    TelObj *result = telobj_make(ctx, TEL_DOUBLE);
    result->val.as.num = result_d;
    return result;
  }

  tel_error(ctx, TEL_ERR_MISSING_EXPONENT,
            "'e' in float literal has to be followed by an integer exponent.");
  return null;
}

TelObj *parse_dec(TelCtx *ctx) {
  u32 start_col = ctx->curcol;
  u64 result_i;
  bool ok = parse_int(ctx, &result_i);
  if (!ok)
    return null;
  char c = cur();
  if (c == 'e') {
    double result_d = result_i;
    return parse_exponent(ctx, result_d, start_col);
  } else if (c == '.') {
    bool eof = advance(ctx);
    if (eof) {
      tel_error(ctx, TEL_ERR_UNEXPECTED_EOF,
                "Unexpected End of File after decimal");
      return null;
    }
    c = cur();
    double result_d = result_i;
    if (c == 'f') {
      advance(ctx);
    } else if (is_valid_int(c)) {
      u8 len = 1;
      while (true) {
        if (c >= '0' && c <= '9') {
          double digit = c - '0';
          if (c != '0') {
            for (int i = 0; i < len; i++) {
              digit /= 10.f;
            }
            result_d += digit;
          }
          len++;
        } else if (c == 'f') {
          advance(ctx);
          break;
        } else if (c == 'e') {
          return parse_exponent(ctx, result_d, start_col);
        } else if (c != '_')
          break;
        advance(ctx);
        c = cur();
      }
    } else if (c == 'e') {
      return parse_exponent(ctx, result_d, start_col);
    }
    TelObj *result = telobj_make(ctx, TEL_DOUBLE);
    result->val.as.num = result_d;
    return result;
  }
  TelObj *result = telobj_make(ctx, TEL_DOUBLE);
  result->val.as.num = result_i;
  return result;
}

TelObj *parse_num(TelCtx *ctx) {
  if (cur() == '0') {
    advance(ctx);
    if (cur() == 'x') {
      return parse_hex(ctx);
    } else if (cur() == 'b') {
      return parse_bin(ctx);
    } else if (is_valid_int(cur())) {
      return parse_dec(ctx);
    } else {
      TelObj *result = telobj_make(ctx, TEL_DOUBLE);
      result->val.as.num = 0;
      return result;
    }
  } else {
    return parse_dec(ctx);
  }
}

TelObj *_tel_parse(TelCtx *ctx);

static TelObj *parse_list(TelCtx *ctx) {
  bool eof = skip_whitespace(ctx);
  if (eof) {
    tel_error(ctx, TEL_ERR_UNEXPECTED_EOF, "Unexpected end of file");
    return null;
  }

  if (cur() == ')') {
    return ctx->nil_obj;
  }

  TelObj *cur = _tel_parse(ctx);
  TelObj *last = tel_cons(ctx, cur, ctx->nil_obj);
  TelObj *first = last;
  if (!last)
    return null;

  eof = skip_whitespace(ctx);
  if (eof) {
    tel_error(ctx, TEL_ERR_UNEXPECTED_EOF,
              "Unexpected end of file. Expected )");
    return null;
  }
  if (cur() == ')') {
    return last;
  }

  cur = _tel_parse(ctx);
  tel_setcdr(last, cur);

  while (skip_whitespace(ctx), cur() != ')') {
    if (cur() == 0) {
      tel_error(ctx, TEL_ERR_UNEXPECTED_EOF,
                "Unexpected end of file. Expected )");
      return null;
    }
    cur = _tel_parse(ctx);
    TelObj *n = tel_cons(ctx, tel_cdr(last), cur);
    if (!n)
      return null;

    tel_setcdr(last, n);
    last = n;
  }
  TelObj *n = tel_cons(ctx, tel_cdr(last), ctx->nil_obj);
  tel_setcdr(last, n);
  return first;
}

TelObj *_tel_parse(TelCtx *ctx) {
  bool eof = skip_whitespace(ctx);
  if (eof)
    return null;

  if (cur() == '(') {
    eof = advance(ctx);
    if (eof) {
      tel_error(ctx, TEL_ERR_UNEXPECTED_EOF, "Unexpected End of File");
      return null;
    }
    TelObj *result = parse_list(ctx);

    skip_whitespace(ctx);
    if (cur() != ')') {
      tel_error(ctx, TEL_ERR_EXPECTED_RPAREN, "Expected a closing )");
      return result;
    }
    advance(ctx);
    return result;
  } else if (cur() == ':') {
    bool eof = advance(ctx);
    if (eof)
      return null;
    TelObj *result = parse_symbol(ctx, false);
    tel_settype(result, TEL_KEYWORD);
    return result;
  } else if (valid_ident_start(cur())) {
    return parse_symbol(ctx, true);
  } else if (cur() >= '0' && cur() <= '9') {
    return parse_num(ctx);
  }

  tel_error(ctx, TEL_ERR_UNEXPECTED_CHAR, "Expected Expression");
  return null;
}

TelObj *tel_parse(TelCtx *ctx, TelString *str) {
  ctx->cur = str->data;
  ctx->curcol = 1;
  ctx->curline = 1;
  return _tel_parse(ctx);
}

static void scope_push(TelCtx* ctx) {
  TelScope* s = malloc(sizeof(TelScope));
  s->upper = ctx->cur_env; ctx->cur_env = s;
  s->vars = hm_make(&ctx->arena, sizeof(TelObj*), 20);
}

static void scope_pop(TelCtx* ctx) {
  TelScope* old = ctx->cur_env;
  hm_destroy(&old->vars);
  ctx->cur_env = old->upper;
  free(old);
}

// returns true on redefinition
bool scope_set(TelCtx* ctx, u64 key, TelObj* val) {
  bool result = hm_get(&ctx->cur_env->vars, key) != null;
  
  TelObj** p = (TelObj**)hm_set(&ctx->cur_env->vars, key);
  *p = val;
  return result;
}

bool scope_sets(TelCtx* ctx, TelString* str, TelObj* val) {
  bool result = hm_gets(&ctx->cur_env->vars, str->data, str->len) != null;
  
  TelObj** p = (TelObj**)hm_sets(&ctx->cur_env->vars, str->data, str->len);
  *p = val;
  return result;
}

bool scope_setcs(TelCtx* ctx, char* str, u32 len, TelObj* val) {
  bool result = hm_gets(&ctx->cur_env->vars, str, len) != null;
  
  TelObj** p = (TelObj**)hm_sets(&ctx->cur_env->vars, str, len);
  *p = val;
  return result;
}

TelObj* scope_get(TelCtx* ctx, u64 key) {
  TelScope* cur = ctx->cur_env;
  do {
    TelObj* result = (TelObj*)hm_get(&ctx->cur_env->vars, key);
    return result;
    
    cur = cur->upper;
  } while (cur);
  return ctx->nil_obj;
}

TelObj* scope_gets(TelCtx* ctx, TelString* key) {
  TelScope* cur = ctx->cur_env;
  do {
    TelObj* result = (TelObj*)hm_gets(&ctx->cur_env->vars, key->data, key->len);
    return result;
    
    cur = cur->upper;
  } while (cur);
  return ctx->nil_obj;
}

static TelObj* eval_args(TelCtx* ctx, TelObj* args, u32* _argc) {
  if (args == ctx->nil_obj) return ctx->nil_obj;
  TelObj* start = tel_eval(ctx, tel_car(args));  
  TelObj* last = start;
  TelObj* cur = tel_cdr(args);
  u32 narg = 1;
  while (cur != ctx->nil_obj) {
    TelObj* v = tel_eval(ctx, tel_car(cur));
    last = tel_cons(ctx, last, v);
    cur = tel_cdr(cur);
    narg++;
  }
  if (_argc) *_argc = narg;
  return start;  
}

TelObj *tel_eval(TelCtx *ctx, TelObj *program) {
  if (!program || program == ctx->nil_obj) return ctx->nil_obj;
  switch (tel_gettype(program)) {
    case TEL_DOUBLE:
    case TEL_STRING:
    case TEL_KEYWORD:
    case TEL_MAP:
    case TEL_FUNC:
    case TEL_CFUNC:
      return program;
      
    case TEL_SYMBOL: 
      return scope_get(ctx, program->val.as.hash);
      
    case TEL_PAIR: {
        // first, evaluate args
        TelObj* fn = tel_car(program);
        u32 argc = 0;
        TelObj* args = eval_args(ctx, tel_cdr(program), &argc);
        
        // evaluate callable
        fn = tel_eval(ctx, fn);
        TelType callable_type = tel_gettype(fn);
        if (callable_type < TEL_FUNC) {
          tel_errorf(ctx, TEL_ERR_NOT_CALLABLE, "Expr of type %s is not callable.\n", teltype_strings[tel_gettype(fn)]);
          return ctx->nil_obj;
        }
        
        if (callable_type == TEL_FUNC) {
          // new stack-frame (or how its called)
          scope_push(ctx);
          TelFunc* f = (TelFunc*)tel_car(fn);
          // push args
          for_to(i, f->argc) {
            if (args == ctx->nil_obj) {
              tel_errorf(ctx, TEL_ERR_NOT_ENOUGH_ARGUMENTS, "Not enough arguments provided. Expected %d, got %d\n", f->argc, i);
              return ctx->nil_obj;
            }
            scope_set(ctx, f->arg_names[i], tel_car(args));
            args = tel_cdr(args);
          }

          // evaluate body
          TelObj* result = tel_eval(ctx, f->body);
          scope_pop(ctx);
          return result;
        }
        else if (callable_type == TEL_CFUNC) {
          printf("CFUC!");
          TelCFunc cfn = (TelCFunc)tel_car(fn);
          return cfn(ctx, args, argc);
        }
    } break;
  }
  return ctx->nil_obj;
}

TelObj *tel_run(TelCtx *ctx, TelString *str) {
  TelObj *program = tel_parse(ctx, str);
  if (program == null)
    return null;
  TelObj *result = tel_eval(ctx, program);
  return result;
}

TelObj *tel_runfile(TelCtx *ctx, TelString *path) { return null; }

void _tel_serialize(TelCtx *ctx, TelObj *obj);

void tel_serialize_pair(TelCtx *ctx, TelObj *obj, bool parens) {
  if (parens) {
    char *buf = (char *)tel_alloc(&ctx->arena, 1);

    *buf = '(';
  }
  // serialize car
  _tel_serialize(ctx, tel_car(obj));

  // serialize cdr
  TelObj *cdr = tel_cdr(obj);
  TelType cdr_type = tel_gettype(cdr);
  if (cdr != ctx->nil_obj) {
    char *buf = (char *)tel_alloc(&ctx->arena, 1);
    *buf = ' ';

    if (cdr_type != TEL_PAIR) {
      buf = (char *)tel_alloc(&ctx->arena, 2);
      *buf++ = '.';
      *buf = ' ';
      _tel_serialize(ctx, cdr);
    } else {
      tel_serialize_pair(ctx, cdr, false);
    }
  }
  // closing paren
  if (parens) {
    char *buf = (char *)tel_alloc(&ctx->arena, 1);
    *buf = ')';
  }
}

void _tel_serialize(TelCtx *ctx, TelObj *obj) {
  if (obj == ctx->true_obj) {
    char *buf = (char *)tel_alloc(&ctx->arena, 4);
    memcpy_s(buf, 4, "true", 4);
    return;
  }
  if (obj == ctx->false_obj) {
    char *buf = (char *)tel_alloc(&ctx->arena, 5);
    memcpy_s(buf, 5, "false", 5);
    return;
  }
  if (obj == ctx->nil_obj) {
    char *buf = (char *)tel_alloc(&ctx->arena, 3);
    memcpy_s(buf, 4, "nil", 3);
    return;
  }
  
  switch (tel_gettype(obj)) {
  case TEL_PAIR:
    return tel_serialize_pair(ctx, obj, true);

  case TEL_DOUBLE: {
    float val = obj->val.as.num;
    u32 size = snprintf(null, 0, "%e", val);
    char *buf = (char *)tel_alloc(&ctx->arena, size);
    snprintf(buf, size, "%e", val);
    ((Arena *)ctx->arena.state)->cur -= 1;
    return;
  }
  case TEL_STRING: {
    TelString *p = (TelString *)(obj->car >> 8);
    char *buf = (char *)tel_alloc(&ctx->arena, p->len + 2);
    *buf = '\"';
    buf++;
    memcpy_s(buf, p->len, p->data, p->len);
    buf += p->len;
    *buf = '\"';
    return;
  }
  case TEL_SYMBOL: {
    TelString *p =
        *(TelString **)hm_get(&ctx->hash_to_string, obj->val.as.hash);
    if (p == 0) {
      char *buf = (char *)tel_alloc(&ctx->arena, 5);
      *buf = '<';
      buf++;
      memcpy_s(buf, 4, "nil", 3);
      buf += 3;
      *buf = '>';
      return;
    }
    char *buf = (char *)tel_alloc(&ctx->arena, p->len);
    memcpy_s(buf, p->len, p->data, p->len);
    return;
  }
  case TEL_KEYWORD: {
    TelString *p =
        *(TelString **)hm_get(&ctx->hash_to_string, obj->val.as.hash);
    if (p == 0) {
      char *buf = (char *)tel_alloc(&ctx->arena, 5);
      *buf = '<';
      buf++;
      memcpy_s(buf, 4, "nil", 3);
      buf += 3;
      *buf = '>';
      return;
    }
    char *buf = (char *)tel_alloc(&ctx->arena, p->len + 1);
    *buf++ = ':';
    memcpy_s(buf, p->len, p->data, p->len);
    return;
  }
  case TEL_CFUNC: {
    char* buf = (char*)tel_alloc(&ctx->arena, 7);
    memcpy_s(buf, 6, "<cfunc#", 6);  
    u32 size = snprintf(null, 0, "%llx", (u64)tel_car(obj));
    buf = (char*)tel_alloc(&ctx->arena, size);
    snprintf(buf, size, "%llx", (u64)tel_car(obj));
    buf = (char*)tel_alloc(&ctx->arena, 1);
    *buf = '>';
    return;
  }
  case TEL_FUNC: {
    char* buf = (char*)tel_alloc(&ctx->arena, 7);
    memcpy_s(buf, 6, "<cfunc#", 6);  
    u32 size = snprintf(null, 0, "%llx", (u64)tel_car(obj));
    buf = (char*)tel_alloc(&ctx->arena, size);
    snprintf(buf, size, "%llx", (u64)tel_car(obj));
    buf = (char*)tel_alloc(&ctx->arena, 1);
    *buf = '>';
    return;
  }
  case TEL_MAP: {
      char* buf = (char*)tel_alloc(&ctx->arena, 7);
      memcpy_s(buf, 5, "<map>", 5);
      return;
    }
  }
}

TelString *tel_serialize(TelCtx *ctx, TelObj *obj) {
  arena_push_section((Arena *)ctx->arena.state);
  TelString *ts = (TelString *)tel_alloc(&ctx->arena, sizeof(TelString));
  _tel_serialize(ctx, obj);
  char *buf = (char *)tel_alloc(&ctx->arena, 1);
  *buf = 0;
  ts->len = ts->cap = (u64)buf - (u64)ts->data - 1;
  return ts;
}

TelObj *telobj_make(TelCtx *ctx, TelType type) {
  TelObj *result = (TelObj *)tel_alloc(
      &ctx->pa, 123); // size isn't relevant in a pool allocator
  if (result == null) {
    tel_error_internal(ctx, TEL_ERR_OUT_OF_MEM, "Pool Allocator is full.");
    // TODO: figure out error handling with set/longjmp
    return null;
  }
  tel_settype(result, type);
  return result;
}

TelObj *tel_cons(TelCtx *ctx, TelObj *car, TelObj *cdr) {
  TelObj *result = telobj_make(ctx, TEL_PAIR);
  if (!result) {
    tel_error_internal(ctx, TEL_ERR_OUT_OF_MEM, "Not enough memory for cons");
    return null;
  }
  tel_setcar(result, car);
  tel_setcdr(result, cdr);
  return result;
}

void tel_register_cfunc(TelCtx* ctx, char* key, u32 len, TelCFunc fn) {
  TelObj* f = telobj_make(ctx, TEL_CFUNC);
  tel_setcar(f, (TelObj*)fn);
  scope_setcs(ctx, key, len, f);
}

TelCtx tel_init(Allocator *a, u32 pa_amount) {
  if (pa_amount == 0)
    pa_amount = TEL_DEFAULT_PA_AMOUNT;
  TelCtx result = {0};
  result.curline = 1;
  result.curcol = 1;

  result.arena = arena_make(a, MiB(2));
  if (result.arena.alloc == null) {
    tel_error_internal(&result, TEL_ERR_OUT_OF_MEM,
                       "Failed to allocate arena.");
    return result;
  }

  result.true_obj = (TelObj *)tel_alloc(&result.arena, sizeof(TelObj));
  tel_settype(result.true_obj, TEL_SYMBOL);
  result.false_obj = (TelObj *)tel_alloc(&result.arena, sizeof(TelObj));
  tel_settype(result.false_obj, TEL_SYMBOL);
  result.nil_obj = (TelObj *)tel_alloc(&result.arena, sizeof(TelObj));
  tel_settype(result.nil_obj, TEL_SYMBOL);

  result.pa = pa_make(&result.arena, sizeof(TelObj), pa_amount);
  result.status = TEL_OK;
  result.err_msg = telstring_make(&result.arena, TEL_ERRMSG_LEN);
  result.hash_to_string = hm_make(a, sizeof(TelString *), 100);

  // reserve some standard functions
  scope_push(&result);
  const int CFNS_SIZE = 4;
  TelCFuncTable fns[CFNS_SIZE] = {
    {.func = tel_add, .key = "+", .len=1},
    {.func = tel_sub, .key = "-", .len=1},
    {.func = tel_mul, .key = "*", .len=1},
    {.func = tel_div, .key = "/", .len=1},
  };

  for_to(i, CFNS_SIZE) {
    TelCFuncTable t = fns[i];
    tel_register_cfunc(&result, t.key, t.len, t.func);
  }
  
  return result;
}

