#include <stdint.h>

__declspec(dllexport) int64_t spx_calcular(int64_t x) {
    return x == INT64_MAX ? x : x + 1;
}

#include <stdlib.h>
static int64_t anotado;
__declspec(dllexport) void spx_anotar(int64_t value) { anotado = value; }
__declspec(dllexport) int64_t spx_ultima_anotacao(void) { return anotado; }
__declspec(dllexport) int64_t spx_criar(void) { return (int64_t)(intptr_t)calloc(1, sizeof(int64_t)); }
__declspec(dllexport) void spx_fechar(int64_t handle) { free((void *)(intptr_t)handle); }
__declspec(dllexport) void spx_somar(int64_t handle, int64_t x) {
    int64_t *value = (void *)(intptr_t)handle;
    if (value && (x >= 0 ? *value <= INT64_MAX - x : *value >= INT64_MIN - x)) *value += x;
}
__declspec(dllexport) int64_t spx_valor(int64_t handle) {
    const int64_t *value = (const void *)(intptr_t)handle;
    return value ? *value : 0;
}
