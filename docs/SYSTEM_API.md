# System — ciclo e processo do ScriptPIE

`System` é um objeto integrado, sem instanciação. Os relógios são monotônicos e ficam congelados dentro de cada ciclo.

| Propriedade | Tipo | Acesso | Contrato |
|---|---|---|---|
| `Version` | String | Leitura | Versão atual do ScriptPIE no formato `MAJOR.MINOR.PATCH` (ex.: `"1.0.1"`). Disponível também em `Worker` e no Watch. Ver [Versionamento](VERSIONING.md). |
| `FPS` | Long | Leitura/escrita | Taxa-alvo em ciclos/s, `0..1000`; `0` é o modo Máximo. O motor aguarda pelo menos 1 ms depois de concluir o trabalho do ciclo em todos os modos. |
| `Cycle` | Long | Leitura | Índice do ciclo, começando em zero. |
| `Elapsed` | Double | Leitura | Segundos desde o início do Loop. |
| `Interval` | Double | Leitura | Segundos reais entre o início do ciclo anterior e o atual; zero no primeiro. |
| `DeltaTimer` | Double | Leitura | Mesmo intervalo de `Interval`, em milissegundos. |
| `CycleInstructionLimit` | Long | Leitura/escrita | Número máximo de passos internos do interpretador no ciclo, padrão `50000`, faixa `0..10000000`; `0` desliga essa verificação. |
| `ProcessId` | Long | Leitura | PID do processo do ScriptPIE. |
| `Affinity` | ULong | Leitura/escrita | Máscara de afinidade de CPU do processo inteiro, incluindo a IDE. Consultar [Processos](PROCESSES_API.md). |

## Limites do Loop

A detecção de loop infinito no **Loop** é feita exclusivamente pela contagem de instruções internas (`System.CycleInstructionLimit`), sem timeout de relógio por ciclo. Configure antes do primeiro ciclo, na aba **Inicialização**, caso precise de mais passos por ciclo:

```vb
System.CycleInstructionLimit = 200000
```

Para desativar a contagem de instruções no Loop, use `System.CycleInstructionLimit = 0`. O `F12` (e `Ctrl+Alt+F12`) continua cancelando a execução nos pontos de verificação do interpretador mesmo com o limite desligado. O intervalo entre ciclos e o piso de 1 ms continuam regidos pelo agendador.

Dentro do Loop, uma atribuição fica imediatamente legível e passa a valer no ciclo seguinte, se o ciclo atual concluir. Uma chamada que falhar e for recuperada descarta a alteração de limite daquela chamada, como faz com as saídas pendentes. O valor volta ao padrão (`50000`) ao iniciar uma nova execução, salvo se o script o configurar novamente.

A **Inicialização**, a finalização de objetos (`Terminate`) e as rotinas `Worker` mantêm seus limites próprios. O erro fatal `1001` informa quando o ciclo excede o limite de instruções (ou quando a inicialização/finalização excede seu limite próprio).
