#include "stack_lang.h"
#include <limits.h>
#include <stdlib.h>
#include <string.h>

StackVM *stack_vm_create(Instruction *instructions, int count) {
    StackVM *vm = malloc(sizeof(StackVM));
    if (!vm)
        return NULL;

    vm->code = malloc((size_t)count * sizeof(Instruction));
    if (!vm->code) {
        free(vm);
        return NULL;
    }
    memcpy(vm->code, instructions, (size_t)count * sizeof(Instruction));
    vm->code_len = count;

    vm->stack_cap = 64;
    vm->stack = malloc((size_t)vm->stack_cap * sizeof(int));
    if (!vm->stack) {
        free(vm->code);
        free(vm);
        return NULL;
    }

    vm->stack_top = -1;
    vm->pc = 0;
    vm->halted = 0;

    return vm;
}

void stack_vm_run(StackVM *vm) {
    while (!vm->halted && vm->pc < vm->code_len) {
        Instruction ins = vm->code[vm->pc];
        switch (ins.op) {
        case OP_PUSH:
            vm->stack_top++;
            if (vm->stack_top >= vm->stack_cap) {
                if (vm->stack_cap > INT_MAX / 2) {
                    vm->halted = 1;
                    return;
                }
                vm->stack_cap *= 2;
                int *new_stack = realloc(vm->stack, (size_t)vm->stack_cap * sizeof(int));
                if (!new_stack) {
                    vm->halted = 1;
                    return;
                }
                vm->stack = new_stack;
            }
            vm->stack[vm->stack_top] = ins.operand;
            vm->pc++;
            break;
        case OP_ADD: {
            if (vm->stack_top < 1) {
                vm->halted = 1;
                return;
            }
            int b = vm->stack[vm->stack_top--];
            int a = vm->stack[vm->stack_top--];
            vm->stack_top++;
            if ((b > 0 && a > INT_MAX - b) || (b < 0 && a < INT_MIN - b)) {
                vm->halted = 1;
                return;
            }
            vm->stack[vm->stack_top] = a + b;
            vm->pc++;
            break;
        }
        case OP_HALT:
            vm->halted = 1;
            break;
        }
    }
}

void stack_vm_destroy(StackVM *vm) {
    if (!vm)
        return;
    free(vm->code);
    free(vm->stack);
    free(vm);
}
