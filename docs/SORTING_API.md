# HeapSort e ShellSort — ordenação numérica nativa

## API

```vb
HeapSort(Valores())
ShellSort(Valores())

HeapSort(Valores(), inicio, final)
ShellSort(Valores(), inicio, final)

HeapSort(Valores(), inicio)      // inicio até UBound
ShellSort(Valores(), , final)   // LBound até final
```

São operações sem valor de retorno, no próprio armazenamento do array. Também aceitam a referência ao array sem `()` quando a linguagem já identifica o array inteiro. Os limites do trecho são **inclusivos**.

Existem especializações C++ para **Byte, Short, Integer, Long, Float e Double**. A ordem é crescente. Boolean, String e arrays de Type não fazem parte desta API; campos/elementos de Type que sejam arrays numéricos podem ser ordenados.

## Limites opcionais e validação

- `inicio` omitido usa LBound do array; `final` omitido usa UBound.
- Ambos devem ser inteiros, dentro de LBound..UBound, inclusive com índices negativos ou próximos aos limites de Long.
- Não há clamp, troca automática ou correção silenciosa dos limites.
- Um índice fora do array gera erro **9**; inicio > final gera erro **5**; tipo de argumento incompatível gera erro **13**.
- inicio = final é válido e não altera os dados.
- O array deve estar inicializado; acesso anterior à declaração gera erro **91**.
- Todos os argumentos e o trecho são validados antes de o ordenador modificar o armazenamento. Expressões de limites são avaliadas normalmente, da esquerda para a direita, com as regras usuais de efeitos das chamadas BASIC.

Os padrões LBound/UBound são resolvidos pelo intrínseco a cada chamada, não por parâmetros Optional de uma rotina BASIC. A exigência de valor padrão constante nas rotinas do usuário permanece igual.

## Implementação e tipos

HeapSort usa heap máximo e extração para ordem crescente, com O(n log n) no pior caso. ShellSort usa incrementos de Ciura estendidos. Ambos usam memória auxiliar constante e não garantem estabilidade entre valores iguais.

Arrays numéricos normais usam seus ponteiros C++ tipados originais. Não há conversão dos elementos para Double ou Value nem cópia do array inteiro. Long compara os 64 bits com sinal, preservando precisão acima de 2^53; Byte é sem sinal. Float/Double mantêm as representações físicas da linguagem.

Campos de Type Pack 1 podem estar desalinhados e são acessados por cópias escalares de tamanho fixo (`memcpy`), com os mesmos algoritmos, sem marshaling do array. Campos adjacentes e elementos fora do trecho não são tocados. Arrays passados ByRef alteram o original; ordenar um parâmetro ByVal altera somente a cópia da rotina, conforme a semântica existente.

## Execução nativa, como DLL

Por decisão do autor, o algoritmo roda à velocidade nativa sem consultas de cancelamento, relógio, depurador ou orçamento em cada comparação/movimentação. O tempo da operação nativa é excluído do prazo cooperativo de 15 ms, como nas DLLs. A VM volta a verificar suas condições na fronteira da chamada.

Parar não aborta a ordenação no meio: aguarda o retorno e então segue o cancelamento normal. A ordenação é uma única instrução para o passo do depurador. O restante do BASIC continua com seu orçamento/cancelamento normais. O Engine continua publicando saídas por ciclo e descansando pelo menos 1 ms após todo o trabalho, incluindo a ordenação.

O custo real da ordenação continua aparecendo nas medições de trabalho/Script + DLL; excluí-lo do orçamento do interpretador não o remove do tempo real do ciclo. Não altera Err.LastDllError.

## Exemplo

```vb
Dim dados(-2 To 2) As Long
dados(-2) = 9
dados(-1) = 4
dados(0) = 8
dados(1) = 1
dados(2) = 7

HeapSort(dados())          // 1, 4, 7, 8, 9
ShellSort(dados(), -1, 1)  // somente os índices -1, 0 e 1
```

Projeto demonstrativo sem saídas físicas: `examples/Ordenacao.spie`.

## Verificação

A suíte compara os seis armazenamentos físicos com resultados de referência, incluindo extremos, duplicatas, buffers vazios/unitários na API C++, arrays de até 16384 elementos, Long acima de 2^53 e views desalinhadas. Verifica faixas inclusivas, opcionais omitidos, limites inválidos sem mutação pelo ordenador, tipos rejeitados, índices Long extremos, ByRef/ByVal e campos numéricos de registros/arrays de registros.

Um lote de 1024 chamadas em 16384 Long valida que o trabalho nativo pode ultrapassar 15 ms sem ser contado como orçamento/instruções BASIC. Os algoritmos não recebem callback de progresso ou parada.

Resultado da entrega: 634 verificações próprias e 29 suítes completas aprovadas. Na conferência visual da DELL, o Watch manteve a distinção entre 9007199254740993 e 9007199254740995 após HeapSort, e ShellSort preservou os sentinelas 99/88/77 fora de seu trecho.
