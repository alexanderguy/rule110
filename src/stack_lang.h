#ifndef STACK_LANG_H
#define STACK_LANG_H

typedef enum { OP_PUSH, OP_ADD, OP_HALT } Opcode;

typedef struct {
    Opcode op;
    int operand;
} Instruction;

typedef struct {
    Instruction *code;
    int code_len;
    int *stack;
    int stack_top;
    int stack_cap;
    int pc;
    int halted;
} StackVM;

StackVM *stack_vm_create(Instruction *instructions, int count);
void stack_vm_run(StackVM *vm);
void stack_vm_destroy(StackVM *vm);

#endif
