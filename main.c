#include <stdio.h>
#include <stdlib.h>
#include "tel.h"

u8* malloc_wrapper(void* state, u64 size) {
  (void)state;
  return (u8*)malloc(size);
}

void free_wrapper(void* state, u8* ptr) {
  (void)state;
  return free(ptr);
}

Allocator malloc_make() {
  Allocator result = {0};
  result.alloc = malloc_wrapper;
  result.free  = free_wrapper;
  result.state = null;
  return result;
}

int main(int argc, char** argv) {
  if (argc != 2) {
    printf("Not enough arguments!\n");
    return -1;
  }
  Allocator mallocator = malloc_make();
  TelCtx ctx = tel_init(&mallocator, 1024*16);
  //char ccode[] = "(do (def a (list 1 2 3 4 5)) (+ (splice a)))";
  
  TelString* code = telstring_from_cstr(&mallocator, argv[1], 0);
  TelObj* program = tel_parse(&ctx, code);
  if (ctx.status != TEL_OK || program == null) {
    printf("ERROR (%d): %s at %d:%d\n", ctx.status, ctx.err_msg->data, ctx.errline, ctx.errcol);
    return -1;
  }
  TelString* serialized = tel_serialize(&ctx, program);  
  printf("SERIALIZED INPUT: %s\n", serialized->data);
  TelObj* v = tel_eval(&ctx, program);
  if (ctx.status != TEL_OK || program == null) {
    printf("ERROR (%d): %s at %d:%d\n", ctx.status, ctx.err_msg->data, ctx.errline, ctx.errcol);
    return -1;
  }
  serialized = tel_serialize(&ctx, v);
  printf("EVAL: %s\n", serialized->data);
  return 0;
}
