#include "../src/stack_lang.h"
#include "tap.h"

int main(void) {
    tap_plan(6);

    // push 2, push 3, add, halt -> stack = [5]
    {
        Instruction code[] = {
            {OP_PUSH, 2},
            {OP_PUSH, 3},
            {OP_ADD, 0},
            {OP_HALT, 0},
        };
        StackVM *vm = stack_vm_create(code, 4);
        tap_ok(vm != NULL, "vm created");
        stack_vm_run(vm);
        tap_ok(vm->stack_top == 0 && vm->stack[0] == 5, "push 2 + push 3 + add = 5");
        stack_vm_destroy(vm);
    }

    // push 0, push 3, add, halt -> stack = [3]
    {
        Instruction code[] = {
            {OP_PUSH, 0},
            {OP_PUSH, 3},
            {OP_ADD, 0},
            {OP_HALT, 0},
        };
        StackVM *vm = stack_vm_create(code, 4);
        stack_vm_run(vm);
        tap_ok(vm->stack_top == 0 && vm->stack[0] == 3, "push 0 + push 3 + add = 3");
        stack_vm_destroy(vm);
    }

    // push 1, halt -> stack = [1]
    {
        Instruction code[] = {
            {OP_PUSH, 1},
            {OP_HALT, 0},
        };
        StackVM *vm = stack_vm_create(code, 2);
        stack_vm_run(vm);
        tap_ok(vm->stack_top == 0 && vm->stack[0] == 1, "push 1 = 1");
        stack_vm_destroy(vm);
    }

    // push 0, halt -> stack = [0]
    {
        Instruction code[] = {
            {OP_PUSH, 0},
            {OP_HALT, 0},
        };
        StackVM *vm = stack_vm_create(code, 2);
        stack_vm_run(vm);
        tap_ok(vm->stack_top == 0 && vm->stack[0] == 0, "push 0 = 0");
        stack_vm_destroy(vm);
    }

    // push 10, push 20, add, push 5, add, halt -> stack = [35]
    {
        Instruction code[] = {
            {OP_PUSH, 10}, {OP_PUSH, 20}, {OP_ADD, 0},
            {OP_PUSH, 5},  {OP_ADD, 0},   {OP_HALT, 0},
        };
        StackVM *vm = stack_vm_create(code, 6);
        stack_vm_run(vm);
        tap_ok(vm->stack_top == 0 && vm->stack[0] == 35, "10 + 20 + 5 = 35");
        stack_vm_destroy(vm);
    }

    return tap_finish();
}
