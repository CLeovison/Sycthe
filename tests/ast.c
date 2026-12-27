#include "../src/frontend/parser.h"
#include "../src/frontend/semantic.h"
#include <assert.h>

int main(void)
{
    Arena *arena = arena_create(KiB(64), MiB(4));
    assert(arena);
    Program program;
    assert(parse_program(arena, "example/collections.syth", &program));
    Node *main_proc = program.root->declarations->next;
    Node *array = main_proc->body->items;
    Node *slice = array->next->right;
    assert(array->kind == A_BIND && array->right->kind == A_COMPOSITE);
    assert(slice->kind == A_SLICE && slice->left->kind == A_NAME);
    assert(!slice->type && !slice->left->binding);

    assert(analyze_program(&program));
    assert(program.entry == main_proc);
    assert(slice->left->binding == array);
    assert(array->type->kind == TY_ARRAY && array->type->count == 3);
    assert(slice->type->kind == TY_SLICE && slice->type->element == array->type->element);
    arena_release(arena);
}
