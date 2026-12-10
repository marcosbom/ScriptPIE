# Timer — cronômetro e disparos ao fim do ciclo

Use a instância padrão `Timer` ou crie instâncias independentes com `Dim T As New Timer`. Para uma instância durar entre ciclos no Loop, use `Static`; para compartilhá-la com as rotinas, use `Public T As New Timer` na Inicialização.

```vb
// Inicialização
Public LedLigado As Boolean
Timer.Interval = 100
Timer.Execute = AddressOf PiscaLEDs
Timer.Start

// Código do projeto
Function PiscaLEDs(ByVal Y As Long) As Long
    LedLigado = Not LedLigado
    If Timer.Count >= 10 Then Return vbTimerCancel
    Return 1
End Function
```

| Membro | Comportamento |
|---|---|
| `Start` | Zera `Count`, `Elapsed` e `LastReturn` e inicia uma nova contagem. O primeiro disparo espera um intervalo completo. |
| `Reset` | Limpa os contadores e o último retorno e recomeça, mesmo se estava parado. |
| `Stop` | Suspende os disparos e congela os contadores. Preserva `LastReturn`. |
| `Interval As Long` | Intervalo em milissegundos (padrão `0`). Com valor `<= 0`, não há disparos; `Elapsed` continua avançando se o Timer estiver ativo. Alterar o valor reprograma o próximo prazo a partir da amostra atual, sem zerar os contadores. |
| `Execute = AddressOf Rotina` | Define uma `Function Rotina(ByVal Y As Long) As Long`. O parâmetro recebe o `Id` da instância. Só `vbTimerCancel` (`-1`) para o Timer pelo retorno; `0` (inclusive implícito) e os demais valores não o param. `Execute = Nothing` desassocia a função, mas não impede `Count` de avançar nos disparos. |
| `LastReturn As Long` | Último resultado do callback da instância. Começa em `0` e é atualizado depois do Loop, ficando disponível no ciclo seguinte. Se o retorno foi `vbTimerCancel`, o valor fica visível mesmo com o Timer parado. Disparos sem callback não alteram o valor. |
| `Count As Long` | Número de disparos desde o último `Start` ou `Reset`; já inclui o disparo atual quando a função começa. |
| `Elapsed As Double` | Tempo em milissegundos desde o último `Start` ou `Reset`. Antes de iniciar, vale zero. |
| `Id As Long` | ID estável durante a execução: `0` para a instância padrão, positivo para cada `As New`. |
| `Running As Boolean` | Indica se a contagem está ativa, inclusive no modo cronômetro. |

`Start`, `Reset` e `Stop` aceitam parênteses opcionais. `Count`, `Elapsed`, `Id`, `Running` e `LastReturn` são somente leitura, inclusive pelo Watch. Até 64 instâncias vivas por execução.

O relógio monotônico é amostrado junto com o snapshot de cada ciclo. Os disparos vencidos são executados **depois do Loop Principal, antes de publicar as saídas e da espera do próximo ciclo**. Há no máximo um disparo por instância por ciclo e, se várias vencerem, são processadas na ordem em que as instâncias foram criadas. Ciclos atrasados não acumulam uma rajada de chamadas. A função roda no mesmo runtime, orçamento e depurador; um erro não tratado falha o ciclo. `AddressOf` é uma referência BASIC a uma função, não um ponteiro de DLL. O objeto não roda dentro de Workers.

O `Every(segundos)` global conserva seu contrato. Abra `examples/Timer.spie` para observar o Timer padrão com callback e uma instância independente usada como cronômetro.
