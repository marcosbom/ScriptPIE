# Workers BASIC

## Objeto `Thread`

`Thread` é a instância padrão, disponível diretamente. Cada `Dim W As New Thread` cria outra instância, que controla uma execução de cada vez. Para compartilhar uma instância nomeada entre ciclos, declare `Public W As New Thread` na Inicialização, ou use `Public W As Thread` seguido de `Set W = New Thread`.

```vb
// Inicialização
Public W As New Thread
W.Execute = AddressOf Calcular
W.Value = 35
W.Start

// Código do projeto
Function Calcular(ByVal X As Long) As Long
    Return X + 7
End Function
```

| Membro | Contrato |
|---|---|
| `Execute = AddressOf Rotina` | Configura a função BASIC de módulo `Function Rotina(ByVal X As Long) As Long`. `Nothing` limpa a configuração. Alterações valem no próximo `Start`. |
| `Value As Long` | Argumento inicial, com padrão zero. `Start` copia o valor. |
| `Start` | Inicia sem esperar, com a configuração atual (erro 52 se `Execute` estiver vazio). Enquanto a execução anterior estiver ativa, inclusive pausada ou encerrando, não faz nada. Uma nova execução começa com as filas vazias, `LastReturn = 0` e `Error = ""`. |
| `Pause` / `Resume` | Pede pausa no próximo ponto seguro e continua da mesma posição. Preserva as variáveis e as filas. `Resume` também pode retirar um pedido de pausa ainda não confirmado. |
| `Cancel` | Solicita encerramento cooperativo. Acorda a instância se estiver pausada ou em `Worker.Receive`; a função pode consultar `Worker.Cancelled`, fazer limpeza e chamar `Return`. Se retornar normalmente, o estado será `Completed`. |
| `Stop` | Solicita encerramento no próximo ponto seguro sem passar por `On Error` e sem produzir resultado. Também acorda uma instância pausada. |
| `Post(Texto As String) As Boolean` | Envia uma cópia, inclusive quando a execução está pausada. Retorna `False` se não houver execução que aceite mensagens ou se a fila estiver cheia. |
| `Poll(ByRef Texto As String) As Boolean` | Retira uma resposta sem esperar; `False` preserva `Texto`. Respostas já enfileiradas ainda podem ser lidas depois de a execução terminar, até o próximo `Start`. |
| `Status As String` | Estado atual, somente leitura. |
| `LastReturn As Long` | Resultado quando `Status = "Completed"`; zero nos demais estados. Todo `Long` é válido, inclusive `-1`. |
| `Error As String` | Descrição da falha quando `Status = "Failed"`; vazio nos demais estados. |

`Start`, `Pause`, `Resume`, `Stop` e `Cancel` não retornam valor e aceitam parênteses opcionais. `Status`, `LastReturn` e `Error` também aparecem no Watch.

| `Status` | Significado |
|---|---|
| `Idle` | A instância ainda não iniciou. |
| `Running` | A função está ativa ou aguarda uma mensagem. |
| `Pausing` | A pausa foi solicitada, mas ainda não confirmada. |
| `Paused` | A função está parada num ponto seguro e pode continuar. |
| `Cancelling` | A função recebeu um pedido de encerramento cooperativo. |
| `Stopping` | A parada foi solicitada, mas a função ainda não terminou. |
| `Stopped` | A execução terminou por `Stop`, sem resultado. |
| `Completed` | A função retornou normalmente. |
| `Failed` | A execução falhou. Consulte `Error`. |

Se estiver dentro de uma DLL, a execução só confirma `Pause` ou conclui `Stop` quando a chamada devolve o controle. Há até 16 workers ativos no processo e 64 instâncias `Thread` por runtime. Perder a última referência à instância ou parar o script solicita `Stop` sem esperar pela função. Operações externas já feitas não são desfeitas.

Em `examples/Thread.spie`, **P** pausa, **R** retoma, **E** envia uma mensagem, **C** pede cancelamento cooperativo, **S** para e **I** inicia outra execução. O cancelamento devolve `42`.

## Contexto `Worker`

`Thread` controla a execução a partir do Loop Principal. `Worker` dá à função de entrada acesso à sua própria execução. O nome é integrado ao compilador: não há `As New Worker`, variável nem handle para passar de uma rotina a outra.

```vb
Function Tarefa(ByVal X As Long) As Long
    Dim Mensagem As String
    While Not Worker.Cancelled
        If Worker.Receive(Mensagem, 100) Then
            Worker.Reply("Recebido")
        End If
    Wend
    Return X
End Function
```

| Membro | Contrato |
|---|---|
| `Worker.Cancelled As Boolean` | Propriedade somente leitura. Indica o pedido de cancelamento da execução corrente. |
| `Worker.Receive(ByRef Texto As String [, TimeoutMs As Long = 0]) As Boolean` | Retira a próxima mensagem. `0` consulta sem esperar; até `60000` ms. Cancelamento acorda a espera e retorna `False`. Em `False`, preserva `Texto`. Tempo em pausa não consome o prazo. |
| `Worker.Reply(Texto As String) As Boolean` | Enfileira uma resposta sem esperar. `False` indica que ela não foi enfileirada. |

O compilador aceita `Worker` diretamente no corpo de uma `Function` de módulo com um único parâmetro obrigatório `ByVal As Long` e retorno `Long`, vinculada a `Thread.Execute = AddressOf Tarefa`. `ByVal` é explícito porque o padrão da linguagem é `ByRef`. Uso no Loop, na Inicialização, em auxiliares ou em funções que apenas tenham a mesma assinatura gera erro de compilação. Uma função que usa `Worker` também não pode ser invocada por uma chamada BASIC normal. Cada `Thread` acessa suas próprias filas e seu próprio sinal de cancelamento, mesmo que duas instâncias executem a mesma função.

## Isolamento e mensagens

Cada worker roda numa thread do mesmo processo, com runtime, pilha, variáveis locais, `Static` e tratamento de erros próprios. O compilador rejeita acessos a variáveis externas e dispositivos, inclusive nas rotinas auxiliares chamadas pelo worker. Constantes compiladas continuam disponíveis. Classes do projeto, HTTP, serial e HID não estão disponíveis no worker nesta entrega; chamadas `Declare` usam um serviço nativo independente no Windows.

As filas FIFO são sincronizadas pelo runtime; cada direção comporta até 64 mensagens e 1 MiB de conteúdo. Uma `String` vazia é uma mensagem válida. `AddressOf` identifica uma rotina BASIC para `Thread.Execute` ou [`Timer.Execute`](TIMER_DESIGN.md); não gera ponteiro para callbacks de DLL.

## Migração de scripts antigos

A API por ID foi removida. Use `Thread.Execute`, `Value` e `Start` para iniciar; `Post`, `Poll`, `Cancel` e `Stop` para controlar; `Status`, `LastReturn` e `Error` para acompanhar. Dentro da tarefa, use `Worker`. [Workers.spie](../examples/Workers.spie) demonstra a troca de mensagens, o cancelamento cooperativo e o retorno `42`.
