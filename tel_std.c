#include "tel.h"
#include <stdio.h>

TelObj* tel_add(TelCtx* ctx, TelObj* args, u32 argc) {
  printf("ADDD!");
  double acc = 0;
  u32 i = 1;
  while (args != ctx->nil_obj) {
    TelObj* v = tel_car(args);
    if (tel_gettype(v) != TEL_DOUBLE) {
      tel_errorf(ctx, TEL_ERR_WRONG_TYPE, "Expected DOUBLE as %d-th argument to '+'\n", i);
      return ctx->nil_obj;
    }
    ++i;


    acc += v->val.as.num;
    
    args = tel_cdr(args);
  }

  TelObj* result = telobj_make(ctx, TEL_DOUBLE);
  result->val.as.num = acc;
  return result;
}

TelObj* tel_sub(TelCtx* ctx, TelObj* args, u32 argc) {
  double acc = 0;
  u32 i = 1;
  while (args != ctx->nil_obj) {
    TelObj* v = tel_car(args);
    if (tel_gettype(v) != TEL_DOUBLE) {
      tel_errorf(ctx, TEL_ERR_WRONG_TYPE, "Expected DOUBLE as %d-th argument to '+'\n", i);
      return ctx->nil_obj;
    }
    ++i;


    acc -= v->val.as.num;
    
    args = tel_cdr(args);
  }

  TelObj* result = telobj_make(ctx, TEL_DOUBLE);
  result->val.as.num = acc;
  return result;
}

TelObj* tel_mul(TelCtx* ctx, TelObj* args, u32 argc) {
  double acc = 1;
  u32 i = 1;
  while (args != ctx->nil_obj) {
    TelObj* v = tel_car(args);
    if (tel_gettype(v) != TEL_DOUBLE) {
      tel_errorf(ctx, TEL_ERR_WRONG_TYPE, "Expected DOUBLE as %d-th argument to '+'\n", i);
      return ctx->nil_obj;
    }
    ++i;


    acc *= v->val.as.num;
    
    args = tel_cdr(args);
  }

  TelObj* result = telobj_make(ctx, TEL_DOUBLE);
  result->val.as.num = acc;
  return result;
}

TelObj* tel_div(TelCtx* ctx, TelObj* args, u32 argc) {
  if (argc != 2) {
    tel_errorf(ctx, TEL_ERR_WRONG_ARITY, "Expected exactly two arguments to '/'\n");
    return ctx->nil_obj;
  }
  double acc = 1;
  u32 i = 1;
  while (args != ctx->nil_obj) {
    TelObj* v = tel_car(args);
    if (tel_gettype(v) != TEL_DOUBLE) {
      tel_errorf(ctx, TEL_ERR_WRONG_TYPE, "Expected DOUBLE as %d-th argument to '+'\n", i);
      return ctx->nil_obj;
    }
    ++i;


    acc *= v->val.as.num;
    
    args = tel_cdr(args);
  }

  TelObj* result = telobj_make(ctx, TEL_DOUBLE);
  result->val.as.num = acc;
  return result;
}
