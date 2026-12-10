# FunNovas — protótipo de extensão nativa

Este exemplo é um projeto CMake independente do ScriptPIE. Use um compilador C x64 para Windows e, a partir da raiz do ScriptPIE, execute:

```text
cmake -S examples/spx_minimo -B build/spx-minimo
cmake --build build/spx-minimo --config Release
cmake --install build/spx-minimo --config Release --prefix build/bin
```

O último comando instala `FunNovas.spx` e `FunNovas.dll` em `build/bin/Library`, ao lado da instalação de desenvolvimento. Para outra instalação, use como prefixo a pasta que contém `ScriptPIE.exe`. `Teste_SPX.spie` fica em `build/spx-minimo`.

Abra o **`Teste_SPX.spie` da pasta de saída** no ScriptPIE e pressione F5. O Log mostra `42`. No Watch, `Resultado = 42`, `Resultado64 = 4294967297`, `Primeiro = 42`, `Segundo = 7` e `Total = 49`.

A Inicialização usa `#Library "FunNovas.spx"`. O manifesto `SPX/1` associa uma DLL da mesma pasta a funções com retorno, um procedimento global e um objeto nativo com instâncias independentes. O ciclo testa duas instâncias de `ContadorNativo`, chama `Somar` e `Valor`, e atualiza a anotação global com `Anotar`. Consulte [o contrato](../../docs/PROJECT_CODE.md#bibliotecas-nativas-library).

Neste exemplo, os valores BASIC `Long` são `int64_t` em C. O objeto usa um `int64_t` opaco para transportar o endereço da alocação; `spx_fechar` a libera. O projeto CMake não usa cabeçalhos nem bibliotecas do ScriptPIE.
