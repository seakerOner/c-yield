#include <stdatomic.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>

// x86-64bits assembly implementation

#define STACK_SIZE (64 * 1024)

typedef struct Context_t {
  void *rsp;
  void *stack;
} Context;

typedef struct ContextAnchor_t {
  Context *ctxs;
  size_t count;
  size_t index;
  size_t cap;
} ContextAnchor;

void __attribute__((naked)) yield(void) {
  __asm__ __volatile__(
      "pushq %rdi\n" // save context registers on stack (callee + rdi)
      "pushq %rbp\n"
      "pushq %rbx\n"
      "pushq %r12\n"
      "pushq %r13\n"
      "pushq %r14\n"
      "pushq %r15\n"
      "movq %rsp, %rdi\n" // stack pointer to 1st argument
      "jmp switch_context\n");
}

ContextAnchor *g_ctxs = NULL;

void __attribute__((naked)) remake_ctx(void *rsp) {
  __asm__ __volatile__(
      "movq %rdi, %rsp \n" // set stack pointer from saved context
      "popq %r15\n"
      "popq %r14\n"
      "popq %r13\n"
      "popq %r12\n"
      "popq %rbx\n"
      "popq %rbp\n"
      "popq %rdi\n"
      "ret\n");
}

void finish_run(void) {
  size_t id = g_ctxs->index;
  g_ctxs->count--;
  g_ctxs->ctxs[id] = g_ctxs->ctxs[g_ctxs->count];

  if (g_ctxs->index >= g_ctxs->count)
    g_ctxs->index = 0;

  remake_ctx(g_ctxs->ctxs[g_ctxs->index].rsp);
}

void task_run(void(*func), void *ctx) {
  // set registers and return calls for stack frame
  size_t id = g_ctxs->count;

  void **rsp = g_ctxs->ctxs[id].rsp;

  *(--rsp) = finish_run; // ret after func
  *(--rsp) = func;       // ret
  *(--rsp) = ctx;        // arg1 for func
  *(--rsp) = 0;          // push rbp
  *(--rsp) = 0;          // push rbx
  *(--rsp) = 0;          // push r12
  *(--rsp) = 0;          // push r13
  *(--rsp) = 0;          // push r14
  *(--rsp) = 0;          // push r15

  g_ctxs->ctxs[id].rsp = rsp;
  g_ctxs->count++;
}

void switch_context(void *rsp) {
  g_ctxs->ctxs[g_ctxs->index].rsp = rsp;

  g_ctxs->index++;
  if (g_ctxs->index >= g_ctxs->count)
    g_ctxs->index = 0;

  remake_ctx(g_ctxs->ctxs[g_ctxs->index].rsp);
}

size_t y_anchor_is_alive() { return g_ctxs->count > 1; }

void g_anchor_init() {
  if (g_ctxs) {
    return;
  }
  g_ctxs = malloc(sizeof(ContextAnchor));
  g_ctxs->cap = 1024;
  g_ctxs->count = 1; // 0 is reserved for main context
  g_ctxs->index = 0;
  g_ctxs->ctxs = calloc(g_ctxs->cap, sizeof(Context));

  for (int x = 0; x < g_ctxs->cap; x++) {
    g_ctxs->ctxs[x].stack = malloc(STACK_SIZE);
    uintptr_t top = (uintptr_t)g_ctxs->ctxs[x].stack + STACK_SIZE;
    top &= ~0xF; // align to 16 bytes
    g_ctxs->ctxs[x].rsp = (void *)top;
  }
}

void test(void *ctx) {
  for (int x = 0; x < 10; x++) {
    printf("Hello! %d \n", x);
    yield();
  }
}

int main() {
  printf("Starting... :D\n\n");
  g_anchor_init();
  task_run(test, NULL);
  task_run(test, NULL);
  while (y_anchor_is_alive())
    yield();
  printf("\nEnding... \n");
  return 0;
}
