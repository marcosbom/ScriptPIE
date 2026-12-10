# Filtros com histórico, FPS e DeltaTimer

## Objeto `Filter`

Use `Filter` diretamente para um sinal, ou crie filtros independentes com `As New Filter`. `As Filter` declara uma referência vazia, que pode ser preenchida com `Set Nome = New Filter`; acessar membros de uma referência vazia gera erro `91`. Use `Set Nome = Filter` para referenciar a instância padrão e compartilhar seu histórico. Use `Public` na Inicialização para manter o filtro nomeado disponível no Loop e nas rotinas ao longo da execução.

```vb
// Inicialização
Public EixoX As New Filter
Public EixoY As New Filter
EixoX.Mode = FilterMode.Smooth
EixoX.Factor = 0.20
EixoY.Mode = FilterMode.MovingAverage
EixoY.Window = 8

// Loop Principal
EixoX.Update(Joystick.X)
EixoY.Update(Joystick.Y)
Debug.Print(EixoX.Value)
```

| Membro | Contrato |
|---|---|
| `Mode As Long` | Algoritmo (use uma constante `FilterMode`). |
| `Factor As Double` | Fator de `0` a `1` por amostra, para `Smooth` e `SmoothAngle`. |
| `Window As Long` | Janela de `1` a `4096` amostras, para `MovingAverage` e `Median`. |
| `Threshold As Double` | Limiar não negativo para `RejectSpike`. |
| `MaxStep As Double` | Passo máximo não negativo por atualização, para `RateLimit`. |
| `Value As Double` | Última saída, somente leitura. |
| `LastInput As Double` | Última entrada processada, inclusive um pico rejeitado. Somente leitura. |
| `Count As Long` | Atualizações bem-sucedidas desde a criação ou o reset, incluindo picos rejeitados. Somente leitura. |
| `Ready As Boolean` | `True` após a primeira atualização bem-sucedida. Somente leitura. `Count >= Window` indica janela cheia. |
| `Update(Valor As Double [, DeltaMs As Double]) As Double` | Processa uma amostra e devolve a saída. `Derivative` e `Integrate` exigem `DeltaMs` explícito, finito e não negativo. Nos demais modos, o intervalo é opcional, validado quando fornecido e não afeta a saída. |
| `Reset()` | Limpa o histórico e preserva a configuração. |

Cada `Update` bem-sucedido avança uma amostra, mesmo se houver várias chamadas no mesmo ciclo. Leituras no código ou no Watch não avançam o histórico. Alterar `Mode` ou mudar `Window` enquanto o modo usa janela reinicia o histórico; mudar `Factor`, `Threshold` ou `MaxStep` preserva o estado. Antes da primeira atualização e após um reset, `Ready` é `False` e `Value`, `LastInput` e `Count` valem zero. A configuração inicial é `FilterMode.Smooth`, `Factor = 0.20`, `Window = 8`, `Threshold = 0` e `MaxStep = 0`.

### Modos

| `FilterMode` | Resultado |
|---|---|
| `Delta` | Entrada atual menos a entrada anterior. |
| `Smooth` | Média móvel exponencial: `saídaAnterior + Factor * (entrada - saídaAnterior)`. `0` conserva a saída; `1` acompanha a entrada. |
| `SmoothAngle` | Suavização angular em radianos pelo arco mais curto. Normaliza para `[-PI, PI)`, com empate de meia volta em `-PI`. |
| `MovingAverage` | Média das amostras disponíveis na janela. |
| `Median` | Mediana da janela; com quantidade par, faz a média dos dois valores centrais. |
| `RateLimit` | Aproxima a saída da entrada em até `MaxStep` unidades por atualização. |
| `RejectSpike` | Conserva a saída quando `Abs(entrada - saídaAnterior) > Threshold`. Um salto persistente pode continuar rejeitado até reset ou aumento do limiar. |
| `Derivative` | Diferença das entradas dividida por `DeltaMs / 1000`. Com intervalo zero, retorna zero. |
| `Integrate` | Integral acumulada por trapézios: `saídaAnterior + (entradaAnterior + entrada) / 2 * (DeltaMs / 1000)`. Com intervalo zero, conserva o acumulado. |

A primeira atualização de `Delta`, `Derivative` e `Integrate` retorna zero e grava a referência inicial. Nos demais modos, inicia a partir da própria entrada (normalizada em `SmoothAngle`). Os modos de janela usam só as amostras existentes, sem preencher zeros. Para `Derivative` e `Integrate`, mesmo um intervalo zero registra a entrada como referência para a próxima atualização. Não há compensação automática por tempo.

### Erros e limites

- Erro `5` para valor não finito, parâmetro fora da faixa ou intervalo obrigatório ausente; `6` para resultado fora do `Double` finito; `13` para tipo incompatível.
- Até 16.384 instâncias por runtime, 4.096 amostras por janela e 65.536 amostras armazenadas no total. Excesso de recursos gera erro `1003`.
- Passos cancelados ou com erro não alteram o histórico. Atualizações já concluídas não são desfeitas por falha de uma instrução posterior.

[Filter.spie](../examples/Filter.spie) acompanha os eixos do joystick; **R** reinicia só o eixo X. [Filtros.spie](../examples/Filtros.spie) compara todos os modos com sinais artificiais, sem publicar saídas físicas.

## `System.FPS`

`System.FPS = 100` configura o Loop para um período-alvo de 10 ms. Aceita inteiro de **0 a 1000**; zero seleciona modo máximo. Para atribuir um `Double`, converta explicitamente para um tipo inteiro.

- O combo da IDE define a taxa inicial de cada execução. Depois, a última configuração válida do script ou da IDE prevalece. Se nenhuma nova configuração for enviada, a taxa permanece.
- Uma atribuição válida pode ser lida no mesmo ciclo. O agendador recebe a nova taxa ao fim do ciclo bem-sucedido. Falhas revertem atribuições no mesmo escopo transacional das saídas.
- O período é um alvo. A espera preserva `max(início + período, fim do trabalho + 1 ms)`, sem executar ciclos atrasados em sequência. Parar interrompe a espera.

## `System.DeltaTimer`

`Double` somente leitura, em **milissegundos reais entre inícios de ciclos**. É congelado no snapshot e vale zero no primeiro ciclo; não é apenas `1000 / FPS`. `System.Interval`, `System.Elapsed`, `HeldTime`, `HeldDown` e `Every` usam segundos.

Passe `System.DeltaTimer` a um filtro temporal quando houver exatamente uma atualização sua por ciclo. Para atualizações em outro ritmo, forneça o intervalo entre as próprias amostras.
